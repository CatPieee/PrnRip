#include "IccDescription.h"
#include <lcms2.h>
#include <algorithm>

namespace {
// 每次检查独占上下文，可在后台线程调用；不修改 CMM 的全局错误回调。
struct Profile {
    cmsContext context=cmsCreateContext(nullptr,nullptr);
    cmsHPROFILE handle=nullptr;
    ~Profile(){if(handle)cmsCloseProfile(handle);if(context)cmsDeleteContext(context);}
};
void ignoreMetadataError(cmsContext,cmsUInt32Number,const char*){}
}
QString describeEmbeddedIcc(const std::vector<std::uint8_t>& bytes){
    if(bytes.empty())return "无";
    const auto size=QString::number(bytes.size())+" 字节";
    if(bytes.size()<128 || bytes.size()>64u*1024u*1024u)return "已内嵌，无法解析（"+size+"）";
    Profile profile;
    if(!profile.context)return "已内嵌，暂时无法读取名称（"+size+"）";
    cmsSetLogErrorHandlerTHR(profile.context,ignoreMetadataError);
    profile.handle=cmsOpenProfileFromMemTHR(profile.context,bytes.data(),static_cast<cmsUInt32Number>(bytes.size()));
    if(!profile.handle)return "已内嵌，无法解析（"+size+"）";
    // 优先英语描述，缺失时由 LittleCMS 回退到可用语言；宽字符接口保留 Unicode。
    const auto count=cmsGetProfileInfo(profile.handle,cmsInfoDescription,"en","US",nullptr,0);
    if(count==0 || count>1024*1024)return "已内嵌，未提供可读取的名称（"+size+"）";
    std::vector<wchar_t> buffer((count+sizeof(wchar_t)-1)/sizeof(wchar_t)+1,0);
    const auto read=cmsGetProfileInfo(profile.handle,cmsInfoDescription,"en","US",buffer.data(),count);
    if(!read)return "已内嵌，未提供可读取的名称（"+size+"）";
    const auto end=std::find(buffer.begin(),buffer.end(),L'\0');
    const auto name=QString::fromWCharArray(buffer.data(),static_cast<qsizetype>(end-buffer.begin())).trimmed();
    return name.isEmpty()?"已内嵌，未提供可读取的名称（"+size+"）":name+"（"+size+"）";
}
