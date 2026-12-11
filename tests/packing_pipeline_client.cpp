#include "prnrip/Rip.h"
#include "prnrip/CmykRip.h"
#include "prnrip/mode/CmykMode.h"
#include "prnrip/tone/GrayTone.h"
#include "prnrip/tone/Halftone.h"
#include "halftone/GrayQuantizer.h"
#include "output/PublishPrn.h"
#include <opencv2/core.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace fs=std::filesystem;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void equal(const fs::path& a,const fs::path& b){
    require(fs::file_size(a)==fs::file_size(b),"File sizes differ");
    std::ifstream x(a,std::ios::binary),y(b,std::ios::binary);
    char xb[65536],yb[65536];
    while(x){x.read(xb,sizeof(xb));y.read(yb,sizeof(yb));require(x.gcount()==y.gcount()&&std::equal(xb,xb+x.gcount(),yb),"File bytes differ");}
}

int main(int argc,char** argv)try{
    require(argc==2,"Expected temporary directory");
    const fs::path dir=argv[1];fs::create_directories(dir);
    // 独立递归 Bayer + 标量 float 参考，覆盖 SIMD 阈值两侧及逻辑 1/2/3/4/8 位。
    int ranks[8][8]{};
    const int quadrant[2][2]={{0,3},{2,1}};
    for(int size:{2,4,8}){
        int next[8][8]{};const int half=size/2;
        for(int y=0;y<size;++y)for(int x=0;x<size;++x)
            next[y][x]=4*ranks[y%half][x%half]+quadrant[y/half][x/half];
        for(int y=0;y<8;++y)std::copy(next[y],next[y]+8,ranks[y]);
    }
    for(unsigned bits:{1u,2u,3u,4u,8u})for(int width:{15,16,17,63,64,65,4097}){
        cv::Mat samples(65,width+9,CV_32FC1);
        cv::RNG(719+bits+width).fill(samples,cv::RNG::UNIFORM,0.f,1.f);
        auto tone=samples(cv::Rect(3,0,width,65));
        const cv::Point origin{std::numeric_limits<int>::max()-2,37};
        const unsigned maximum=(1u<<bits)-1;
        for(int y=0;y<tone.rows;++y)for(int x=0;x<tone.cols;++x)if(x%5!=0){
            const float threshold=(ranks[(origin.y%8+y%8)%8][(origin.x%8+x%8)%8]+.5f)/64;
            const float value=(float((x+y)%maximum)+threshold)/maximum;
            tone.ptr<float>(y)[x]=x%5==1?value:x%5==2?std::nextafter(value,0.f):x%5==3?std::nextafter(value,1.f):float(y%2);
        }
        for(int threads:{1,4}){
            cv::setNumThreads(threads);
            const auto codes=prnrip::orderedGray(tone,{bits},prnrip::uniformDeviceLevels({bits}),origin);
            for(int y=0;y<tone.rows;++y)for(int x=0;x<tone.cols;++x){
                const float scaled=tone.ptr<float>(y)[x]*float(maximum);
                const auto low=static_cast<unsigned>(std::floor(scaled));
                const float threshold=(ranks[(origin.y%8+y%8)%8][(origin.x%8+x%8)%8]+.5f)/64;
                require(codes.ptr<unsigned char>(y)[x]==low+unsigned(scaled-low>threshold),"SIMD ordered selection differs from scalar float reference");
            }
        }
    }
    cv::Mat storage(515,4108,CV_8UC1);
    cv::RNG(12345).fill(storage,cv::RNG::UNIFORM,0,256);
    const auto gray=storage(cv::Rect(3,1,4097,513));
    const auto reference=dir/"reference.prn",result=dir/"result.prn";
    for(unsigned bits:{1u,2u})for(bool ordered:{false,true})for(bool sparse:{false,true}){
        prnrip::RipJob job;job.dpiX=600;job.dpiY=1800;job.polarity=prnrip::Polarity::reverse;
        job.mode=bits==1?prnrip::PrintMode::gray1:prnrip::PrintMode::s01Gray2;
        if(ordered){job.tone.halftone=prnrip::HalftoneMethod::ordered8x8;job.tone.curve={{0,0},{.37f,.21f},{1,1}};}
        if(sparse)job.levels=prnrip::DeviceLevels{{(1u<<bits)-1,0},{0,1}};
        const auto levels=job.levels?*job.levels:prnrip::uniformDeviceLevels({bits});
        cv::setNumThreads(1);
        cv::Mat codes;
        if(ordered)codes=prnrip::orderedGray(prnrip::applyToneCurve(prnrip::grayToTone(gray,job.polarity),job.tone.curve),{bits},levels);
        else if(bits==2&&!job.levels)codes=prnrip::quantizeGray2(gray,job.polarity);
        else codes=prnrip::quantizeNearest(prnrip::grayToTone(gray,job.polarity),{bits},levels);
        fs::remove(reference);prnrip::publishGray(reference,codes,{bits},600,1800);
        for(int threads:{1,4}){
            cv::setNumThreads(threads);fs::remove(result);
            prnrip::writePrn({gray,prnrip::ColorModel::gray},job,result);equal(reference,result);
        }
    }
    prnrip::ContinuousInkImage ink{gray.size(),{0,0},{}};
    for(int c=0;c<4;++c){cv::Mat p;gray.convertTo(p,CV_32FC1,1./255);ink.planes.push_back({prnrip::cmykChannelIds[c],p});}
    prnrip::CmykRipJob job;job.dpiX=600;job.dpiY=1800;job.rasterMode=prnrip::cmyk2ReferenceMode();
    std::rotate(job.rasterMode->outputChannels.begin(),job.rasterMode->outputChannels.begin()+1,job.rasterMode->outputChannels.end());
    for(unsigned c=0;c<4;++c)job.rasterMode->outputChannels[c].slot=c;
    job.channels[0].curve={{0,0},{.5f,.31f},{1,1}};
    job.rasterMode->inks[1].levels={{3,0},{0,1}};
    const prnrip::PreparedCmykMode prepared(job);
    cv::setNumThreads(1);const auto raw=prnrip::rasterizeCmykWithMode(ink,prepared);
    fs::remove(reference);prnrip::writeCmykPrn(raw,prepared,600,1800,reference);
    for(int threads:{1,4}){
        cv::setNumThreads(threads);fs::remove(result);
        prnrip::writeCmykPrn(ink,job,result);equal(reference,result);
    }
    // 已消费首带后遇到非法码或生产器异常，目标及临时目录仍不得残留。
    fs::remove(result);
    for(bool invalidCode:{false,true}){
        bool failed=false;
        try{prnrip::publishRasterBands(result,{4097,513},1,{2},600,600,[&](int y,int rows){
            if(y>0&&!invalidCode)throw std::runtime_error("Injected producer failure");
            return std::vector<cv::Mat>{cv::Mat(rows,4097,CV_8UC1,cv::Scalar(y>0?4:0))};
        });}catch(const std::exception&){failed=true;}
        require(failed&&!fs::exists(result),"Failed job was published");
        for(const auto& entry:fs::directory_iterator(dir))require(entry.path().filename().string().rfind(".prnrip-",0)!=0,"Staging directory leaked");
    }
    fs::remove(reference);fs::remove(result);
    std::cout<<"Banded gray/CMYK, sparse codes, ROI, threads and failure cleanup verified\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
