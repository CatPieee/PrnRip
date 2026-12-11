// 四通道数值入口验收：黄金字节手写，Reader 只作为第二条验证途径。
#include "prnrip/CmykRip.h"
#include "prnrip/geometry/InkGeometry.h"
#include "prnrip/geometry/DeviceGrid.h"
#include "prn_core/PrnReader.h"
#include <opencv2/core.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>

namespace fs = std::filesystem;
namespace {
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
void rejects(const std::function<void()>& f) {
    bool failed=false; try { f(); } catch (const std::exception&) { failed=true; }
    require(failed,"Expected rejection");
}
std::vector<unsigned char> bytes(const fs::path& path) {
    std::ifstream f(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
}
int main(int argc,char** argv) {
 if(argc!=2)return 2;
 try {
    const fs::path folder(argv[1]);
    const unsigned char raw[4][10]={{0,1,2,3,1,3,2,1,0,3},{3,0,2,1,2,0,3,1,2,0},
                                  {1,1,0,0,2,2,2,3,3,1},{2,3,1,0,0,1,0,2,3,3}};
    prnrip::ContinuousInkImage source{{5,2},{0,0},{}};
    for(int c=0;c<4;++c) {
        cv::Mat storage(2,7,CV_32FC1,cv::Scalar(0));auto roi=storage(cv::Rect(1,0,5,2));
        for(int i=0;i<10;++i)roi.at<float>(i/5,i%5)=float(raw[c][i])/3.f;
        source.planes.push_back({prnrip::cmykChannelIds[c],roi});
    }
    prnrip::CmykRipJob job;job.dpiX=600;job.dpiY=1800;
    auto raster=prnrip::rasterizeCmyk(source,job.channels);
    for(int c=0;c<4;++c)for(int i=0;i<10;++i)
        require(raster.planes[c].at<unsigned char>(i/5,i%5)==raw[c][i],"Plane order or raw code changed");
    const auto output=folder/"gold.prn";
    prnrip::writeCmykPrn(source,job,output);
    std::vector<unsigned char> golden;
    for(unsigned value:{0x5555u,600u,1800u,4u,2u,5u,0u,4u,2u,0u,0u,0u})
        for(unsigned b=0;b<4;++b)golden.push_back((value>>(8*b))&255u);
    const unsigned char payload[]={0x1b,0x40,0,0,0xc9,0x80,0,0,0x50,0x80,0,0,0xb4,0,0,0,
                                   0xe4,0xc0,0,0,0x36,0,0,0,0xaf,0x40,0,0,0x4b,0xc0,0,0};
    golden.insert(golden.end(),std::begin(payload),std::end(payload));
    require(bytes(output)==golden,"Four-channel golden header/payload differs");
    prn::PrnReader reader;prn::PrnStatus status;std::vector<cv::Mat> decoded;
    require(reader.open(output.string(),2,status),"Reader open failed");
    require(reader.header().colors==4 && reader.readBand(0,2,decoded,status),"Reader four-channel read failed");
    for(int c=0;c<4;++c)require(cv::norm(decoded[c],raster.planes[c],cv::NORM_INF)==0,"Reader codes differ");
    rejects([&]{prnrip::writeCmykPrn(source,job,output);});
    require(bytes(output)==golden,"Existing PRN modified");
    // 逻辑标识决定 C/M/Y/K 映射，不能把 vector 的存放顺序误当作墨路顺序。
    auto shuffled=source;std::reverse(shuffled.planes.begin(),shuffled.planes.end());
    auto mapped=prnrip::rasterizeCmyk(shuffled);
    for(int c=0;c<4;++c)require(cv::norm(mapped.planes[c],raster.planes[c],cv::NORM_INF)==0,"Logical channel mapping differs");
    // 连续请求 0.5 对应 1.5 码：一个完整 Bayer 单元应各有 32 个 1 和 2。
    prnrip::ContinuousInkImage flat{{19,17},{0,0},{}};
    for(const auto* id:prnrip::cmykChannelIds)flat.planes.push_back({id,cv::Mat(17,19,CV_32FC1,cv::Scalar(0.5))});
    auto full=prnrip::rasterizeCmyk(flat);
    unsigned ones=0,twos=0;
    for(int y=0;y<8;++y)for(int x=0;x<8;++x){auto v=full.planes[0].at<unsigned char>(y,x);ones+=v==1;twos+=v==2;}
    require(ones==32 && twos==32,"Half-tone occupancy differs");
    // 错位 ROI 和任意带高保持全局相位；输出拥有自己的码图内存。
    for(int height:{1,3,7,20})for(int y=0;y<17;y+=height) {
        const int count=std::min(height,17-y);
        auto band=flat;band.origin={3,y};
        for(auto& p:band.planes)p.samples=p.samples(cv::Rect(3,y,13,count));
        auto codes=prnrip::rasterizeCmyk(band);
        for(int c=0;c<4;++c)require(cv::norm(codes.planes[c],full.planes[c](cv::Rect(3,y,13,count)),cv::NORM_INF)==0,"Band phase differs");
    }
    std::array<prnrip::CmykChannelSettings,4> channels{};
    channels[0].curve={{0,0},{1,0}};
    channels[1].levels=prnrip::DeviceLevels{{3,0},{0,1}};
    auto calibrated=prnrip::rasterizeCmyk(flat,channels);
    require(cv::countNonZero(calibrated.planes[0])==0,"C curve not applied");
    require(cv::norm(calibrated.planes[2],full.planes[2],cv::NORM_INF)==0,"C curve leaked into Y");
    for(int y=0;y<17;++y)for(int x=0;x<19;++x)
        require(calibrated.planes[1].at<unsigned char>(y,x)==(full.planes[1].at<unsigned char>(y,x)==2?0:3),"Effective response table ignored");
    // 非法配置/区域不能发布文件；裁下的一条带也不能冒充整图写出。
    auto invalid=source;invalid.planes[0].id="K";rejects([&]{prnrip::rasterizeCmyk(invalid);});
    invalid=source;invalid.planes.pop_back();rejects([&]{prnrip::rasterizeCmyk(invalid);});
    invalid=source;invalid.origin={1,0};rejects([&]{prnrip::rasterizeCmyk(invalid);});
    invalid=source;invalid.planes[0].samples=cv::Mat(2,5,CV_8UC1);rejects([&]{prnrip::rasterizeCmyk(invalid);});
    for(float value:{-0.1f,1.1f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
        invalid=source;invalid.planes[0].samples=source.planes[0].samples.clone();invalid.planes[0].samples.at<float>(0,0)=value;
        rejects([&]{prnrip::rasterizeCmyk(invalid);});
    }
    channels[0].curve={{0,1},{1,0}};rejects([&]{prnrip::rasterizeCmyk(source,channels);});
    auto badJob=job;badJob.dpiX=0;const auto bad=folder/"bad.prn";
    rejects([&]{prnrip::writeCmykPrn(source,badJob,bad);});require(!fs::exists(bad),"Invalid job created output");
    auto partial=raster;partial.fullSize={6,2};rejects([&]{prnrip::writeCmykPrn(partial,600,600,bad);});
    auto badRaw=raster;badRaw.planes[3]=raster.planes[3].clone();badRaw.planes[3].at<unsigned char>(0,0)=4;
    rejects([&]{prnrip::writeCmykPrn(badRaw,600,600,bad);});require(!fs::exists(bad),"Invalid raster created output");
    for(int c=0;c<4;++c)for(int i=0;i<10;++i)
        require(source.planes[c].samples.at<float>(i/5,i%5)==float(raw[c][i])/3.f,"Source modified");
    // 连续墨路几何：带行跨度的完整 ROI，先缩小横轴再放大纵轴，保留小数和名称。
    prnrip::ContinuousInkImage inks{{2,2},{0,0},{}};
    for(const auto* id:prnrip::cmykChannelIds){
        cv::Mat buffer(2,4,CV_32FC1,cv::Scalar(std::numeric_limits<float>::quiet_NaN()));
        auto roi=buffer(cv::Rect(1,0,2,2));roi.col(0).setTo(0);roi.col(1).setTo(1);
        inks.planes.push_back({id,roi});
    }
    const auto mixed=prnrip::resampleContinuousInk(inks,{1,3});
    require(mixed.fullSize==cv::Size(1,3) && mixed.origin==cv::Point(0,0),"ink target geometry");
    for(int c=0;c<4;++c){
        require(mixed.planes[c].id==inks.planes[c].id,"ink names changed");
        require(cv::norm(mixed.planes[c].samples,cv::Mat(3,1,CV_32FC1,cv::Scalar(0.5)),cv::NORM_INF)<1e-6,"mixed-axis ink filter");
    }
    auto owned=prnrip::resampleContinuousInk(inks,inks.fullSize);
    owned.planes[0].samples.setTo(0.4);
    require(inks.planes[0].samples.at<float>(0,0)==0,"identity geometry borrowed source pixels");
    auto extra=inks;extra.planes.push_back({"Orange",inks.planes[0].samples});
    require(prnrip::resampleContinuousInk(extra,{1,1}).planes.size()==5,"geometry assumed four inks");
    rejects([&]{prnrip::resampleContinuousInk(inks,{0,1});});
    auto invalidInk=inks;invalidInk.origin={0,1};rejects([&]{prnrip::resampleContinuousInk(invalidInk,{1,1});});
    invalidInk=inks;invalidInk.planes[0].id="K";rejects([&]{prnrip::resampleContinuousInk(invalidInk,{1,1});});
    for(float v:{-0.1f,1.1f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}){
        invalidInk=inks;invalidInk.planes[0].samples=inks.planes[0].samples.clone();invalidInk.planes[0].samples.at<float>(0,0)=v;
        rejects([&]{prnrip::resampleContinuousInk(invalidInk,{1,1});});
    }
    // 便利入口必须先几何后曲线：平均 0/1 得 0.5，曲线把它变成 0.25，Bayer(0,0) 应选 raw1。
    prnrip::ContinuousInkImage line{{2,1},{0,0},{}};
    for(const auto* id:prnrip::cmykChannelIds){
        cv::Mat m(1,2,CV_32FC1,cv::Scalar(0));if(std::string(id)=="C")m.at<float>(0,1)=1;
        line.planes.push_back({id,m});
    }
    auto sizedJob=job;sizedJob.physicalSize=prnrip::PhysicalSize{25.4/600,25.4/1800};
    sizedJob.channels[0].curve={{0,0},{0.5,0.25},{1,1}};
    const auto sizedFile=folder/"sized.prn";prnrip::writeCmykPrn(line,sizedJob,sizedFile);
    prn::PrnReader sizedReader;require(sizedReader.open(sizedFile.string(),2,status),"sized Reader open");
    require(sizedReader.header().width==1 && sizedReader.header().height==1,"memory job ignored physical size");
    require(sizedReader.readBand(0,1,decoded,status) && decoded[0].at<unsigned char>(0,0)==1,"geometry/curve order differs");
    std::cout<<"CMYK golden bytes, logical mapping, curves, levels, band phase and rejection verified\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
