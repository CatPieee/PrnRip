#include "prnrip/ColorSeparation.h"
#include "SourceProfile.h"
#include "ColorControlAdapter.h"
#include <stdexcept>
class prnrip::ColorSeparator::Impl {
public:
    SelectedSourceProfile source;
    ColorControlAdapter adapter;
    Impl(const SourceMetadata& metadata,const ColorSettings& settings)
        :source(selectSourceProfile(metadata,settings)),adapter(source.profile,settings){}
};
prnrip::ColorSeparator::ColorSeparator(const SourceMetadata& metadata,const ColorSettings& settings)
    :impl_(std::make_unique<Impl>(metadata,settings)){}
prnrip::ColorSeparator::~ColorSeparator()=default;
prnrip::ColorSeparator::ColorSeparator(ColorSeparator&&) noexcept=default;
prnrip::ColorSeparator& prnrip::ColorSeparator::operator=(ColorSeparator&&) noexcept=default;
prnrip::SourceProfileOrigin prnrip::ColorSeparator::sourceProfileOrigin() const {
    if(!impl_)throw std::logic_error("Moved-from color context");
    return impl_->source.origin;
}
const prnrip::IccProfileData& prnrip::ColorSeparator::sourceProfile() const {
    if(!impl_)throw std::logic_error("Moved-from color context");
    return impl_->source.profile;
}
prnrip::ContinuousInkImage prnrip::ColorSeparator::convertBand(const cv::Mat& rgb,cv::Point origin,cv::Size fullSize){
    if(!impl_)throw std::logic_error("Moved-from color context");
    if(rgb.empty() || rgb.dims!=2 || rgb.type()!=CV_8UC3 || origin.x<0 || origin.y<0 ||
       fullSize.width<=0 || fullSize.height<=0 || origin.x>fullSize.width || origin.y>fullSize.height ||
       rgb.cols>fullSize.width-origin.x || rgb.rows>fullSize.height-origin.y)
        throw std::invalid_argument("Expected RGB8 region contained in a positive full grid");
    ContinuousInkImage result{fullSize,origin,{}};
    for(const auto* name:{"C","M","Y","K"})result.planes.push_back({name,cv::Mat(rgb.size(),CV_32FC1)});
    impl_->adapter.convert(rgb,result);return result;
}
prnrip::ContinuousInkImage prnrip::separateRgbToCmyk(const SourceImage& source,const ColorSettings& settings){
    if(source.colorModel!=ColorModel::rgb)throw std::invalid_argument("Color separation requires RGB source semantics");
    ColorSeparator separator(source.metadata,settings);
    return separator.convertBand(source.pixels,{0,0},source.pixels.size());
}
