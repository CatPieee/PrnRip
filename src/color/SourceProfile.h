#pragma once
#include "prnrip/image/SourceImage.h"
#include "prnrip/color/ColorSettings.h"
namespace prnrip {
struct SelectedSourceProfile { IccProfileData profile; SourceProfileOrigin origin; };
/// 优先级为覆盖、内嵌、显式回退；坏 profile 留给共享内核报错，不按缺失处理。
SelectedSourceProfile selectSourceProfile(const SourceMetadata&,const ColorSettings&);
}
