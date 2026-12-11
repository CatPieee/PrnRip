// 连续 CMYK 验收：4096 个预期来自合入前 ColorControl 的独立单点程序。
#include "prnrip/ColorSeparation.h"
#include "prnrip/color/ProfileReader.h"
#include "SimulatedRip.h"
#include "VirtualPrinter.h"
#include <cmath>
#include "colorcontrol/IccTransform.h"
#include <opencv2/core.hpp>
#include <fstream>
#include <array>
#include <algorithm>
#include <sstream>
#include <functional>
#include <iostream>
#include <limits>

namespace {
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void rejects(const std::function<void()>& f){bool bad=false;try{f();}catch(const std::exception&){bad=true;}require(bad,"expected rejection");}
}
int main(int argc,char**argv){
 if(argc!=3)return 2;
 try{
  // 参数分别指向共享 ICC 资源目录与测试参考目录，测试不再要求两者混放。
  const std::filesystem::path profiles(argv[1]), data(argv[2]);
  prnrip::ColorSettings settings;settings.sourceOverride=prnrip::readIccProfileFile(profiles/"srgb.icc");
  settings.printerProfile=prnrip::readIccProfileFile(profiles/"cmyk.icc");
  // 外部 ROI 的行跨度大于有效行；RGB 三分量不能误按 BGR 读取。
  cv::Mat storage(256,19,CV_8UC3,cv::Scalar(99,99,99));
  auto rgb=storage(cv::Rect(1,0,16,256));
  std::vector<std::array<unsigned,7>> rows;
  std::ifstream input(data/"reference.csv");std::string line;
  while(std::getline(input,line)){
   std::replace(line.begin(),line.end(),',',' ');std::istringstream row(line);
   std::array<unsigned,7> values{};for(auto& v:values)require(bool(row>>v),"invalid reference");
   const auto n=rows.size();rgb.at<cv::Vec3b>(int(n/16),int(n%16))={uchar(values[0]),uchar(values[1]),uchar(values[2])};rows.push_back(values);
  }
  require(rows.size()==4096,"reference missing");
  prnrip::SourceImage source{rgb,prnrip::ColorModel::rgb,{}};
  const auto full=prnrip::separateRgbToCmyk(source,settings);
  require(full.fullSize==rgb.size() && full.origin==cv::Point(0,0) && full.planes.size()==4,"output geometry");
  const char* names[]={"C","M","Y","K"};
  for(int c=0;c<4;++c){
   require(full.planes[c].id==names[c] && full.planes[c].samples.type()==CV_32FC1,"output channel contract");
   for(std::size_t i=0;i<rows.size();++i)
    require(full.planes[c].samples.at<float>(int(i/16),int(i%16))==float(rows[i][c+3])/65535.f,"original ColorControl reference differs");
  }
  prnrip::ColorSeparator separator(source.metadata,settings);
  auto temporary=settings;
  prnrip::ColorSeparator ownsProfiles(source.metadata,temporary);
  temporary.sourceOverride->bytes.clear();temporary.printerProfile.bytes.clear();
  auto moved=std::move(ownsProfiles);
  rejects([&]{ownsProfiles.convertBand(rgb,{0,0},rgb.size());});
  require(cv::norm(moved.convertBand(rgb,{0,0},rgb.size()).planes[0].samples,
                   full.planes[0].samples,cv::NORM_INF)==0,"profile lifetime or move differs");
  for(int height:{1,3,7,64,257})for(int y=0;y<rgb.rows;y+=height){
   const int end=std::min(y+height,rgb.rows);
   const auto band=separator.convertBand(rgb.rowRange(y,end),{0,y},rgb.size());
   require(band.origin==cv::Point(0,y),"band origin lost");
   for(int c=0;c<4;++c)require(cv::norm(band.planes[c].samples,full.planes[c].samples.rowRange(y,end),cv::NORM_INF)==0,"band differs");
  }
  require(storage.at<cv::Vec3b>(0,0)==cv::Vec3b(99,99,99),"source overwritten");
  // profile 优先级：override 高于内嵌；损坏的内嵌不能触发缺失回退。
  prnrip::SourceMetadata tagged;tagged.iccProfile={1,2,3};
  prnrip::ColorSeparator overrideWins(tagged,settings);
  require(overrideWins.sourceProfileOrigin()==prnrip::SourceProfileOrigin::overrideProfile,"override priority");
  auto embedded=settings;embedded.sourceOverride.reset();tagged.iccProfile=settings.sourceOverride->bytes;
  prnrip::ColorSeparator embeddedWins(tagged,embedded);
  require(embeddedWins.sourceProfileOrigin()==prnrip::SourceProfileOrigin::embedded,"embedded policy");
  rejects([&]{prnrip::ColorSeparator missing({},embedded);});
  embedded.missingSource=prnrip::MissingSourceProfile::assumeSrgb;
  prnrip::ColorSeparator fallback({},embedded);
  require(fallback.sourceProfileOrigin()==prnrip::SourceProfileOrigin::assumedSrgb,"fallback policy");
  tagged.iccProfile={1,2,3};rejects([&]{prnrip::ColorSeparator bad(tagged,embedded);});
  auto wrong=settings;wrong.printerProfile=*settings.sourceOverride;
  rejects([&]{prnrip::ColorSeparator bad({},wrong);});
  wrong=settings;wrong.sourceOverride=prnrip::IccProfileData{};rejects([&]{prnrip::ColorSeparator bad({},wrong);});
  wrong=settings;wrong.sourceOverride=settings.printerProfile;rejects([&]{prnrip::ColorSeparator bad({},wrong);});
  wrong=settings;wrong.intent=static_cast<prnrip::RenderingIntent>(99);rejects([&]{prnrip::ColorSeparator bad({},wrong);});
  rejects([&]{separator.convertBand(rgb,{-1,0},rgb.size());});
  rejects([&]{separator.convertBand(rgb,{1,0},rgb.size());});
  rejects([&]{separator.convertBand(cv::Mat(),{0,0},rgb.size());});
  rejects([&]{separator.convertBand(cv::Mat(1,1,CV_32FC3),{0,0},{1,1});});
  source.colorModel=prnrip::ColorModel::gray;rejects([&]{prnrip::separateRgbToCmyk(source,settings);});
  // 旧单点接口保留，全部意图/BPC 下，整图入口与逐带入口同义。
  SimulatedRip old({(profiles/"srgb.icc").string(),(profiles/"cmyk.icc").string(),::RenderingIntent::RelativeColorimetric});
  const auto point=old.transformPoint({std::uint16_t(rows[100][0]*257),std::uint16_t(rows[100][1]*257),std::uint16_t(rows[100][2]*257)});
  require(point.c==rows[100][3] && point.k==rows[100][6],"legacy interface changed");
  VirtualPrinter printer({(profiles/"cmyk.icc").string(),::RenderingIntent::RelativeColorimetric});
  const auto lab=printer.transformPoint(point);
  require(std::isfinite(lab.L) && std::isfinite(lab.a) && std::isfinite(lab.b),"imported virtual printer failed");
  for(auto intent:{prnrip::RenderingIntent::perceptual,prnrip::RenderingIntent::relativeColorimetric,
                   prnrip::RenderingIntent::saturation,prnrip::RenderingIntent::absoluteColorimetric}){
   auto config=settings;config.intent=intent;config.blackPointCompensation=true;
   prnrip::ColorSeparator context({},config);const auto result=context.convertBand(rgb.row(0),{0,0},rgb.size());
   for(auto& plane:result.planes)require(cv::checkRange(plane.samples,true,nullptr,0,1.00001),"invalid continuous range");
  }
  colorcontrol::IccTransform kernel(settings.sourceOverride->bytes,settings.printerProfile.bytes,::RenderingIntent::RelativeColorimetric,false);
  kernel.transformRgb16(nullptr,nullptr,0);
  rejects([&]{kernel.transformRgb16(nullptr,nullptr,1);});
  std::uint16_t dummy=0;rejects([&]{kernel.transformRgb16(&dummy,&dummy,std::numeric_limits<std::size_t>::max());});
  std::cout<<"4096 original reference points, ROI/bands, profile policy, legacy API and validation passed\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
