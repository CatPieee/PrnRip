// B 阶段验收：真实四路输出、按墨色校准、能力拒绝；预期载荷直接手写。
#include "prnrip/mode/CmykMode.h"
#include "prn_core/PrnReader.h"
#include <algorithm>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace prnrip;
namespace fs=std::filesystem;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void rejects(const std::function<void()>& f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}require(bad,"Expected invalid_argument");}
std::vector<unsigned char> bytes(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
CmykRipJob job(){
    CmykRipJob j;j.dpiX=600;j.dpiY=1800;j.rasterMode=cmyk2ReferenceMode();
    j.rasterMode->id="test-kcmy";j.rasterMode->revision=7;
    j.rasterMode->outputChannels={{2,"M"},{0,"K"},{3,"Y"},{1,"C"}};
    std::reverse(j.rasterMode->inks.begin(),j.rasterMode->inks.end());return j;
}
ContinuousInkImage flat(){
    ContinuousInkImage s{{8,8},{0,0},{}};
    for(const auto* id:cmykChannelIds)s.planes.push_back({id,cv::Mat(8,8,CV_32FC1,cv::Scalar(0.5))});
    return s;
}
void golden(const fs::path& folder){
    const unsigned char raw[4][10]={{0,1,2,3,1,3,2,1,0,3},{3,0,2,1,2,0,3,1,2,0},
                                  {1,1,0,0,2,2,2,3,3,1},{2,3,1,0,0,1,0,2,3,3}};
    ContinuousInkImage source{{5,2},{0,0},{}};
    for(int c=0;c<4;++c){
        cv::Mat buffer(2,7,CV_32FC1,cv::Scalar(0));auto roi=buffer(cv::Rect(1,0,5,2));
        for(int i=0;i<10;++i)roi.at<float>(i/5,i%5)=float(raw[c][i])/3.f;
        source.planes.push_back({cmykChannelIds[c],roi});
    }
    std::rotate(source.planes.begin(),source.planes.begin()+2,source.planes.end());
    auto j=job();const PreparedCmykMode prepared(j);
    require(prepared.mode().id=="test-kcmy" && prepared.mode().revision==7,"Mode identity lost");
    require(prepared.outputInkOrder()==std::array<std::string,4>{"K","C","M","Y"},"Output order differs");
    require(prepared.sourceIndexByOutputSlot()==std::array<std::size_t,4>{3,0,1,2},"Prepared slot indices differ");
    const auto raster=rasterizeCmykWithMode(source,prepared);
    const auto ordered=cmykOutputPlanes(raster,prepared);
    for(int slot=0;slot<4;++slot){
        const auto c=prepared.sourceIndexByOutputSlot()[slot];
        require(ordered[slot].data==raster.planes[c].data,"Mapping copied pixel storage");
        for(int i=0;i<10;++i)require(ordered[slot].at<unsigned char>(i/5,i%5)==raw[c][i],"Mapping changed a code");
    }
    std::vector<unsigned char> expected;
    for(unsigned v:{0x5555u,600u,1800u,4u,2u,5u,0u,4u,2u,0u,0u,0u})
        for(unsigned b=0;b<4;++b)expected.push_back((v>>(8*b))&255);
    const unsigned char payload[]={0xb4,0,0,0,0x1b,0x40,0,0,0xc9,0x80,0,0,0x50,0x80,0,0,
                                   0x4b,0xc0,0,0,0xe4,0xc0,0,0,0x36,0,0,0,0xaf,0x40,0,0};
    expected.insert(expected.end(),std::begin(payload),std::end(payload));
    writeCmykPrn(raster,prepared,600,1800,folder/"raw.prn");
    writeCmykPrn(source,j,folder/"job.prn");
    require(bytes(folder/"raw.prn")==expected && bytes(folder/"job.prn")==expected,"KCMY golden bytes differ");
    prn::PrnReader reader;prn::PrnStatus status;std::vector<cv::Mat> decoded;
    require(reader.open((folder/"job.prn").string(),2,status) && reader.readBand(0,2,decoded,status),"Reader failed");
    for(int c=0;c<4;++c)require(cv::norm(decoded[c],ordered[c],cv::NORM_INF)==0,"Reader slot plane differs");
    auto defaultJob=j;defaultJob.rasterMode.reset();
    writeCmykPrn(source,defaultJob,folder/"implicit.prn");
    defaultJob.rasterMode=cmyk2ReferenceMode();writeCmykPrn(source,defaultJob,folder/"explicit.prn");
    require(bytes(folder/"implicit.prn")==bytes(folder/"explicit.prn"),"Default mode changed bytes");
    j.rasterMode->id="later-change";j.channels[0].curve={{0,1},{1,1}};
    require(prepared.mode().id=="test-kcmy" && prepared.logicalChannels()[0].curve.empty(),"Prepared snapshot borrowed configuration");
}
void calibration(const fs::path& folder){
    auto j=job();j.channels[0].curve={{0,0},{1,0}};j.channels[3].curve={{0,1},{1,1}};
    for(auto& ink:j.rasterMode->inks){
        if(ink.id=="M")ink.levels={{3,0},{0,1}};
        if(ink.id=="Y")ink.levels={{0,0},{2,1}};
    }
    const PreparedCmykMode prepared(j);const auto source=flat();
    const auto raster=rasterizeCmykWithMode(source,prepared);const auto ordered=cmykOutputPlanes(raster,prepared);
    unsigned highM=0,highY=0;
    for(int y=0;y<8;++y)for(int x=0;x<8;++x){
        require(ordered[0].at<unsigned char>(y,x)==3,"K curve attached to a slot instead of ink");
        require(ordered[1].at<unsigned char>(y,x)==0,"C curve attached to a slot instead of ink");
        const auto m=ordered[2].at<unsigned char>(y,x),v=ordered[3].at<unsigned char>(y,x);
        require((m==0 || m==3) && (v==0 || v==2),"Ink-specific effective codes lost");
        require((m==0)==(v==2),"Effective responses or shared global phase differ");
        highM+=m==0;highY+=v==2;
    }
    require(highM==32 && highY==32,"Effective response occupancy differs");
    writeCmykPrn(raster,prepared,600,1800,folder/"levels.prn");
    // 原 API 的 levels 覆盖仍可使用，并解析进同一份有效模式。
    CmykRipJob legacy;legacy.channels[1].levels=DeviceLevels{{3,0},{0,1}};
    const PreparedCmykMode effective(legacy);
    const auto m=std::find_if(effective.mode().inks.begin(),effective.mode().inks.end(),[](const auto& i){return i.id=="M";});
    require(m!=effective.mode().inks.end() && m->levels[0].code==3,"Legacy override missing from effective mode");
    require(cv::norm(rasterizeCmyk(source,legacy.channels).planes[1],rasterizeCmykWithMode(source,effective).planes[1],cv::NORM_INF)==0,
            "Legacy levels changed semantics");
    auto same=j;same.channels[1].levels=DeviceLevels{{3,0},{0,1}};PreparedCmykMode equal(same);
    // 换到局部条带仍保持设备原点，排列不会重置网屏相位。
    auto band=source;band.origin={1,3};for(auto& p:band.planes)p.samples=p.samples(cv::Rect(1,3,5,2));
    const auto part=rasterizeCmykWithMode(band,prepared);const auto mapped=cmykOutputPlanes(part,prepared);
    for(int c=0;c<4;++c)require(cv::norm(mapped[c],ordered[c](cv::Rect(1,3,5,2)),cv::NORM_INF)==0,"Mapped band phase differs");
}
void reject(const fs::path& folder){
    const auto source=flat();const auto file=folder/"must-not-exist.prn";
    for(unsigned bits:{1u,3u,4u,8u}){
        auto j=job();j.rasterMode->encoding={bits};for(auto& i:j.rasterMode->inks)i.levels=uniformDeviceLevels({bits});
        rejects([&]{PreparedCmykMode p(j);});rejects([&]{writeCmykPrn(source,j,file);});
    }
    auto j=job();j.rasterMode->inks[0].id="Orange";
    rejects([&]{PreparedCmykMode p(j);});
    j=job();j.rasterMode->outputChannels[0].slot=std::numeric_limits<std::uint32_t>::max();
    rejects([&]{writeCmykPrn(source,j,file);});
    j=job();j.channels[0].curve={{0,1},{1,0}};rejects([&]{PreparedCmykMode p(j);});
    j=job();j.channels[1].levels=DeviceLevels{{3,0},{0,1}};
    rejects([&]{PreparedCmykMode p(j);}); // 显式模式与旧覆盖冲突必须拒绝。
    j=job();for(auto& i:j.rasterMode->inks)if(i.id=="M")i.levels={{3,0},{0,1}};
    const PreparedCmykMode prepared(j);auto raster=rasterizeCmykWithMode(source,prepared);
    raster.planes[1].setTo(1); // 1 在编码容量内，但不是 M 路的有效码。
    rejects([&]{cmykOutputPlanes(raster,prepared);});
    rejects([&]{writeCmykPrn(raster,prepared,600,1800,file);});
    raster=rasterizeCmykWithMode(source,prepared);raster.origin={1,0};
    rejects([&]{writeCmykPrn(raster,prepared,600,1800,file);});
    raster=rasterizeCmykWithMode(source,prepared);raster.planes[0]=cv::Mat(8,8,CV_32FC1);
    rejects([&]{cmykOutputPlanes(raster,prepared);});
    raster=rasterizeCmykWithMode(source,prepared);const int shape[]={2,2,2};raster.planes[0]=cv::Mat(3,shape,CV_8UC1);
    rejects([&]{cmykOutputPlanes(raster,prepared);});
    rejects([&]{writeCmykPrn(raster,prepared,600,1800,file);});
    raster=rasterizeCmykWithMode(source,prepared);raster.planes[0].setTo(4);
    rejects([&]{writeCmykPrn(raster,prepared,600,1800,file);});
    raster=rasterizeCmykWithMode(source,prepared);
    rejects([&]{writeCmykPrn(raster,prepared,0,1800,file);});
    require(!fs::exists(file),"Invalid mode created output");
}
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    try{
        const std::string which=argv[2];const fs::path folder(argv[1]);
        if(which=="golden")golden(folder);else if(which=="calibration")calibration(folder);else if(which=="reject")reject(folder);else return 2;
        std::cout<<"CMYK mode "<<which<<" passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
