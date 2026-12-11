#include "colorcontrol/IccTransform.h"
#include <lcms2.h>
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
cmsUInt32Number intentValue(RenderingIntent intent){
    switch(intent){
    case RenderingIntent::Perceptual:return INTENT_PERCEPTUAL;
    case RenderingIntent::RelativeColorimetric:return INTENT_RELATIVE_COLORIMETRIC;
    case RenderingIntent::Saturation:return INTENT_SATURATION;
    case RenderingIntent::AbsoluteColorimetric:return INTENT_ABSOLUTE_COLORIMETRIC;
    }
    throw std::invalid_argument("Invalid rendering intent");
}
}
std::vector<std::uint8_t> colorcontrol::makeSrgbProfile(){
    const auto profile=cmsCreate_sRGBProfile();
    if(!profile)throw std::runtime_error("Cannot create sRGB profile");
    struct Close {cmsHPROFILE profile;~Close(){cmsCloseProfile(profile);}} close{profile};
    cmsUInt32Number size=0;
    if(!cmsSaveProfileToMem(profile,nullptr,&size))throw std::runtime_error("Cannot serialize sRGB");
    std::vector<std::uint8_t> bytes(size);
    if(!cmsSaveProfileToMem(profile,bytes.data(),&size))throw std::runtime_error("Cannot serialize sRGB");
    return bytes;
}
class colorcontrol::IccTransform::Impl {
public:
    cmsContext context=nullptr;
    cmsHPROFILE source=nullptr,printer=nullptr;
    cmsHTRANSFORM transform=nullptr;
    std::string error;
    std::vector<std::uint8_t> sourceBytes,printerBytes; // 保留原始存储，覆盖所有延迟读取的生命周期。
    ~Impl(){
        if(transform)cmsDeleteTransform(transform);
        if(printer)cmsCloseProfile(printer);
        if(source)cmsCloseProfile(source);
        if(context)cmsDeleteContext(context);
    }
    static void report(cmsContext ctx,cmsUInt32Number,const char* message) noexcept {
        // C 回调不得抛异常，也不修改其他变换实例的诊断状态。
        try{static_cast<Impl*>(cmsGetContextUserData(ctx))->error=message?message:"ICC failure";}catch(...){}
    }
};

colorcontrol::IccTransform::IccTransform(const std::vector<std::uint8_t>& source,
 const std::vector<std::uint8_t>& printer,RenderingIntent intent,bool bpc):impl_(std::make_unique<Impl>())
{
    const auto value=intentValue(intent);
    for(const auto* bytes:{&source,&printer})
        if(bytes->size()<128 || bytes->size()>64u*1024u*1024u)throw std::invalid_argument("Invalid ICC size");
    impl_->sourceBytes=source;impl_->printerBytes=printer;
    impl_->context=cmsCreateContext(nullptr,impl_.get());
    if(!impl_->context)throw std::runtime_error("Cannot create ICC context");
    cmsSetLogErrorHandlerTHR(impl_->context,Impl::report);
    impl_->source=cmsOpenProfileFromMemTHR(impl_->context,impl_->sourceBytes.data(),static_cast<cmsUInt32Number>(source.size()));
    impl_->printer=cmsOpenProfileFromMemTHR(impl_->context,impl_->printerBytes.data(),static_cast<cmsUInt32Number>(printer.size()));
    if(!impl_->source || !impl_->printer)throw std::invalid_argument("Cannot parse ICC: "+impl_->error);
    const auto sourceClass=cmsGetDeviceClass(impl_->source);
    const bool supportedSource=sourceClass==cmsSigInputClass || sourceClass==cmsSigDisplayClass ||
        sourceClass==cmsSigOutputClass || sourceClass==cmsSigColorSpaceClass;
    if(!supportedSource || cmsGetColorSpace(impl_->source)!=cmsSigRgbData ||
       cmsGetColorSpace(impl_->printer)!=cmsSigCmykData || cmsGetDeviceClass(impl_->printer)!=cmsSigOutputClass)
        throw std::invalid_argument("Expected an RGB source profile and CMYK output printer profile");
    impl_->transform=cmsCreateTransformTHR(impl_->context,impl_->source,TYPE_RGB_16,impl_->printer,
        TYPE_CMYK_16,value,bpc?cmsFLAGS_BLACKPOINTCOMPENSATION:0);
    if(!impl_->transform)throw std::runtime_error("Cannot create RGB16 to CMYK16 transform: "+impl_->error);
}
colorcontrol::IccTransform::~IccTransform()=default;
void colorcontrol::IccTransform::transformRgb16(const std::uint16_t* rgb,std::uint16_t* cmyk,std::size_t count)
{
    if(!count)return;
    // 不仅检查 lcms2 的 uint32 计数，还限制指针运算与字节容量，之后才允许读写。
    if(!rgb || !cmyk || count>std::size_t(std::numeric_limits<std::ptrdiff_t>::max())/(4*sizeof(std::uint16_t)))
        throw std::invalid_argument("Invalid ICC batch buffers or pixel count");
    const auto inputBegin=reinterpret_cast<std::uintptr_t>(rgb),outputBegin=reinterpret_cast<std::uintptr_t>(cmyk);
    if(inputBegin>std::numeric_limits<std::uintptr_t>::max()-count*6 ||
       outputBegin>std::numeric_limits<std::uintptr_t>::max()-count*8 ||
       (inputBegin<outputBegin+count*8 && outputBegin<inputBegin+count*6))
        throw std::invalid_argument("ICC buffers overlap or address range overflows");
    impl_->error.clear();
    for(std::size_t done=0;done<count;){
        const auto n=static_cast<cmsUInt32Number>(std::min(count-done,std::size_t(std::numeric_limits<cmsUInt32Number>::max())));
        cmsDoTransform(impl_->transform,rgb+done*3,cmyk+done*4,n);
        if(!impl_->error.empty())throw std::runtime_error("ICC conversion failed: "+impl_->error);
        done+=n;
    }
}
