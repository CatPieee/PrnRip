// 文件容量与有效档位的内存验收。刻意用稀疏/逆序码和不等距响应，防止两者被重新绑死。
#include "prnrip/mode/DeviceLevels.h"
#include "prnrip/tone/Halftone.h"
#include "prnrip/Rip.h"
#include "prn_core/PrnReader.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
void rejects(const std::function<void()>& work)
{
    bool rejected=false;
    try { work(); } catch (const std::invalid_argument&) { rejected=true; }
    require(rejected,"Expected invalid_argument");
}
}

int main(int argc, char** argv)
{
    if (argc!=2) return 2;
    try {
        const auto& binary=prnrip::printModeSpec(prnrip::PrintMode::gray1);
        const auto& four=prnrip::printModeSpec(prnrip::PrintMode::s01Gray2);
        require(binary.encoding.bitsPerSample==1 && binary.levels.size()==2,"binary mode differs");
        require(four.encoding.bitsPerSample==2 && four.levels.size()==4,"four-level mode differs");
        const cv::Mat half(8,8,CV_32FC1,cv::Scalar(.5));
        const auto q=prnrip::orderedGray(half,binary.encoding,binary.levels);
        require(cv::countNonZero(q==1)==32 && cv::countNonZero(q==0)==32,"binary half differs");

        // 文件仍有四个编码槽，只使用 0/3；按响应排序，不要求 raw 码递增。
        const prnrip::DeviceLevels sparse{{0,0},{3,1}};
        const auto pair=prnrip::orderedGray(half,{2},sparse);
        require(cv::countNonZero(pair==0)==32 && cv::countNonZero(pair==3)==32,"sparse levels differ");
        const prnrip::DeviceLevels nonlinear{{3,0},{0,.25f},{2,1}};
        const auto mixed=prnrip::orderedGray(half,{2},nonlinear);
        require(cv::countNonZero(mixed==2)==21 && cv::countNonZero(mixed==0)==43,"nonlinear response ignored");
        const auto exact=prnrip::orderedGray(cv::Mat(8,8,CV_32FC1,cv::Scalar(.25)),{2},nonlinear);
        require(cv::countNonZero(exact!=0)==0,"exact device response is not solid");
        const auto tie=prnrip::quantizeNearest(cv::Mat(1,1,CV_32FC1,cv::Scalar(.125)),{2},nonlinear);
        require(tie.at<unsigned char>(0,0)==0,"nearest tie must select higher response");
        // 逻辑模型可描述未来 3/4/8bpp；这不代表当前 CLI 或 Writer 已接入这些模式。
        for (unsigned bits : {3u,4u,8u}) {
            const auto levels=prnrip::uniformDeviceLevels({bits});
            const auto endpoints=prnrip::orderedGray(cv::Mat(1,1,CV_32FC1,cv::Scalar(1)),{bits},levels);
            require(endpoints.at<unsigned char>(0,0)==(1u<<bits)-1,"future encoding capacity lost");
            const auto middle=prnrip::orderedGray(half,{bits},levels);
            require(cv::countNonZero(middle==((1u<<bits)/2-1))==32 &&
                    cv::countNonZero(middle==((1u<<bits)/2))==32,"future level mixture differs");
        }
        const auto remapped=prnrip::orderedGray(half,{8},{{255,0},{17,1}});
        require(cv::countNonZero(remapped==255)==32 && cv::countNonZero(remapped==17)==32,
                "raw code ordering leaked into response interpolation");
        // 二值阈值的严格大于边界，以及带行跨度的 ROI/非八行分带。
        const auto threshold=prnrip::orderedGray(cv::Mat(8,8,CV_32FC1,cv::Scalar(.5/64)),{1},binary.levels);
        require(cv::countNonZero(threshold)==0,"threshold tie must choose low response");
        cv::Mat tone(19,21,CV_32FC1);
        for(int y=0;y<tone.rows;++y) for(int x=0;x<tone.cols;++x) tone.at<float>(y,x)=((y*21+x)%101)/100.f;
        const cv::Point origin{7,11};const auto full=prnrip::orderedGray(tone,{1},binary.levels,origin);
        for(int bandHeight : {1,3,7,16}) for(int y=0;y<tone.rows;y+=bandHeight) {
            const int end=std::min(y+bandHeight,tone.rows);
            const auto band=prnrip::orderedGray(tone.rowRange(y,end),{1},binary.levels,{origin.x,origin.y+y});
            require(cv::norm(band,full.rowRange(y,end),cv::NORM_INF)==0,"binary band phase differs");
        }
        const cv::Rect roi{3,2,7,9};
        require(cv::norm(prnrip::orderedGray(tone(roi),{1},binary.levels,{10,13}),full(roi),cv::NORM_INF)==0,"binary ROI differs");
        const int max=std::numeric_limits<int>::max();
        require(cv::norm(prnrip::orderedGray(half,{1},binary.levels,{max,max}),
                         prnrip::orderedGray(half,{1},binary.levels,{7,7}),cv::NORM_INF)==0,"large origin overflow");
        for(const auto& levels : std::vector<prnrip::DeviceLevels>{
                {},{{0,0}},{{0,0},{0,1}},{{0,0},{4,1}},{{0,0},{1,.5f}},
                {{0,.1f},{1,1}},{{0,0},{1,.5f},{2,.5f},{3,1}},
                {{0,0},{1,std::numeric_limits<float>::quiet_NaN()},{2,1}}})
            rejects([&]{prnrip::validateDeviceLevels({2},levels);});
        for(unsigned bits : {0u,5u,9u,32u}) rejects([&]{prnrip::uniformDeviceLevels({bits});});
        rejects([&]{prnrip::orderedGray(half,{1},sparse);});
        rejects([&]{prnrip::orderedGray(half,{1},binary.levels,{-1,0});});
        rejects([&]{prnrip::orderedGray(cv::Mat(1,1,CV_8UC1),{1},binary.levels);});
        for(float invalid : {-1.f,2.f,std::numeric_limits<float>::quiet_NaN()}) {
            const cv::Mat bad(1,1,CV_32FC1,cv::Scalar(invalid));
            rejects([&]{prnrip::orderedGray(bad,{1},binary.levels);});
            rejects([&]{prnrip::quantizeNearest(bad,{1},binary.levels);});
        }
        rejects([&]{prnrip::printModeSpec(static_cast<prnrip::PrintMode>(999));});

        // 同一个 2bpp 文件模式使用两种有效码：检查头部位深仍是 2，Reader 读回只有 0/3。
        prnrip::SourceImage source;source.pixels=cv::Mat(8,8,CV_8UC1,cv::Scalar(128));
        prnrip::RipJob job{prnrip::PrintMode::s01Gray2,600,600,prnrip::Polarity::direct};
        job.levels=sparse;job.tone.halftone=prnrip::HalftoneMethod::ordered8x8;
        const auto path=std::filesystem::path(argv[1])/"sparse.prn";
        prnrip::writePrn(source,job,path);
        prn::PrnReader reader;prn::PrnStatus status;
        require(reader.open(path.string(),2,status),"cannot open sparse output");
        require(reader.header().reserved0==2,"active level count leaked into file depth");
        std::vector<cv::Mat> planes;require(reader.readBand(0,8,planes,status),"cannot read sparse output");
        require(cv::countNonZero(planes[0]==0)==32 && cv::countNonZero(planes[0]==3)==32,"sparse job not applied");
        job.tone.halftone=prnrip::HalftoneMethod::legacy;
        const auto nearestPath=std::filesystem::path(argv[1])/"sparse-nearest.prn";
        prnrip::writePrn(source,job,nearestPath);
        prn::PrnReader nearestReader;
        require(nearestReader.open(nearestPath.string(),2,status),"cannot open sparse nearest output");
        require(nearestReader.readBand(0,8,planes,status),"cannot read sparse nearest output");
        require(cv::countNonZero(planes[0]!=3)==0,"nearest job used inactive codes");
        job.mode=prnrip::PrintMode::gray1;
        const auto rejectedPath=std::filesystem::path(argv[1])/"invalid.prn";
        rejects([&]{prnrip::writePrn(source,job,rejectedPath);});
        require(!std::filesystem::exists(rejectedPath),"invalid level job published output");
        std::cout<<"Encoding, active responses, binary screening, phase and writer boundary verified\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
