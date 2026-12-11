#include "ColorControlAdapter.h"
#include <stdexcept>
namespace {
::RenderingIntent intent(prnrip::RenderingIntent value){
    switch(value){
    case prnrip::RenderingIntent::perceptual:return ::RenderingIntent::Perceptual;
    case prnrip::RenderingIntent::relativeColorimetric:return ::RenderingIntent::RelativeColorimetric;
    case prnrip::RenderingIntent::saturation:return ::RenderingIntent::Saturation;
    case prnrip::RenderingIntent::absoluteColorimetric:return ::RenderingIntent::AbsoluteColorimetric;
    }
    throw std::invalid_argument("Invalid rendering intent");
}
}
prnrip::ColorControlAdapter::ColorControlAdapter(const IccProfileData& source,const ColorSettings& settings)
 :transform_(source.bytes,settings.printerProfile.bytes,intent(settings.intent),settings.blackPointCompensation){}
void prnrip::ColorControlAdapter::convert(const cv::Mat& rgb,ContinuousInkImage& output){
    input_.resize(std::size_t(rgb.cols)*3);output_.resize(std::size_t(rgb.cols)*4);
    for(int y=0;y<rgb.rows;++y){
        // 按行处理 ROI；RGB8 精确扩展 257 倍，CMYK16 明确按 65535 归一化。
        const auto* row=rgb.ptr<unsigned char>(y);
        for(std::size_t i=0;i<input_.size();++i)input_[i]=std::uint16_t(row[i]*257u);
        transform_.transformRgb16(input_.data(),output_.data(),rgb.cols);
        for(int c=0;c<4;++c){
            auto* target=output.planes[c].samples.ptr<float>(y);
            for(int x=0;x<rgb.cols;++x)target[x]=float(output_[std::size_t(x)*4+c])/65535.f;
        }
    }
}
