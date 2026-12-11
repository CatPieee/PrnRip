// Manual Release benchmark. Input preparation, removal and hashing are outside the timer.
#include "prn_core/PrnWriter.h"
#include "prnrip/Rip.h"
#include "prnrip/CmykRip.h"
#include "output/PublishPrn.h"
#include <opencv2/core.hpp>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) try {
    if(argc!=9)throw std::runtime_error("width height bpp channels repeats threads scenario output-directory");
    const int w=std::stoi(argv[1]),h=std::stoi(argv[2]),bits=std::stoi(argv[3]);
    const int channels=std::stoi(argv[4]),repeats=std::stoi(argv[5]),threads=std::stoi(argv[6]);
    const std::string scenario=argv[7];
    if(w<=0||h<=0||repeats<1||channels<1||(bits!=1&&bits!=2&&bits!=4&&bits!=8))
        throw std::runtime_error("Invalid benchmark parameters");
    cv::setNumThreads(threads);
    const auto path=std::filesystem::path(argv[8])/"benchmark.prn";
    std::filesystem::create_directories(path.parent_path());
    std::vector<cv::Mat> planes;
    for(int c=0;c<channels;++c){
        cv::Mat p(h,w,CV_8UC1);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x)
            p.ptr<unsigned char>(y)[x]=static_cast<unsigned char>((x*13u+y*7u+c*3u)&((1u<<bits)-1));
        planes.push_back(p);
    }
    cv::Mat gray(h,w,CV_8UC1);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)gray.ptr<unsigned char>(y)[x]=(x*17u+y*11u)&255;
    prnrip::ContinuousInkImage ink{{w,h},{0,0},{}};
    if(scenario=="cmyk-tone")for(int c=0;c<4;++c){
        cv::Mat p(h,w,CV_32FC1);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x)p.ptr<float>(y)[x]=float((x*17u+y*11u+c*47u)&255)/255.f;
        ink.planes.push_back({prnrip::cmykChannelIds[c],p});
    }
    prn::PrnHeader header{};
    header.signature=0x5555;header.width=w;header.height=h;header.colors=channels;
    header.xDpi=600;header.yDpi=600;header.reserved0=bits;
    header.bytesPerLine=static_cast<std::uint32_t>(((std::uint64_t(w)*bits+31)/32)*4);
    auto run=[&]{
        if(scenario=="raw"){
            prn::PrnStatus status;
            if(!prn::prnWriteImage(path.string(),header,bits,planes,false,status))throw std::runtime_error(status.message);
        }else if(scenario=="publish"){
            prnrip::publishRaster(path,planes,{std::uint32_t(bits)},600,600);
        }else if(scenario=="gray-legacy"||scenario=="gray-ordered"){
            prnrip::RipJob job;job.dpiX=job.dpiY=600;
            job.mode=bits==1?prnrip::PrintMode::gray1:prnrip::PrintMode::s01Gray2;
            if(scenario=="gray-ordered")job.tone.halftone=prnrip::HalftoneMethod::ordered8x8;
            prnrip::writePrn({gray,prnrip::ColorModel::gray},job,path);
        }else if(scenario=="cmyk-raw"){
            if(channels!=4||bits!=2)throw std::runtime_error("CMYK requires 4 channels / 2 bits");
            prnrip::writeCmykPrn(prnrip::CmykRaster{{w,h},{0,0},{planes[0],planes[1],planes[2],planes[3]}},600,600,path);
        }else if(scenario=="cmyk-tone"){
            prnrip::CmykRipJob job;job.dpiX=job.dpiY=600;prnrip::writeCmykPrn(ink,job,path);
        }else throw std::runtime_error("Unknown scenario");
    };
    std::vector<double> times;
    for(int i=-1;i<repeats;++i){
        std::filesystem::remove(path);
        const auto start=std::chrono::steady_clock::now();run();
        const auto end=std::chrono::steady_clock::now();
        if(i>=0)times.push_back(std::chrono::duration<double,std::milli>(end-start).count());
    }
    std::sort(times.begin(),times.end());
    std::ifstream input(path,std::ios::binary);std::uint64_t hash=14695981039346656037ull;
    char buffer[65536];
    while(input){input.read(buffer,sizeof(buffer));for(std::streamsize i=0;i<input.gcount();++i){hash^=static_cast<unsigned char>(buffer[i]);hash*=1099511628211ull;}}
    std::cout<<scenario<<','<<w<<','<<h<<','<<bits<<','<<channels<<','<<threads<<','
             <<std::fixed<<std::setprecision(3)<<times[times.size()/2]<<','<<times.front()<<','<<times.back()<<','
             <<std::filesystem::file_size(path)<<','<<std::hex<<hash<<'\n';
    std::filesystem::remove(path);
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
