// 消费者兼容验收：旧平铺路径和新分组路径可在同一翻译单元中混用。
// 不调用可选 ICC 引擎，关闭颜色构建时同样检查公开头文件兼容性。
#include "prnrip/SourceImage.h"
#include "prnrip/ImageReader.h"
#include "prnrip/ContinuousInkImage.h"
#include "prnrip/ColorSettings.h"
#include "prnrip/ProfileReader.h"
#include "prnrip/GeometrySettings.h"
#include "prnrip/DeviceGrid.h"
#include "prnrip/InkGeometry.h"
#include "prnrip/PrintMode.h"
#include "prnrip/RasterMode.h"
#include "prnrip/ChannelMap.h"
#include "prnrip/RasterEncoding.h"
#include "prnrip/DeviceLevels.h"
#include "prnrip/CmykMode.h"
#include "prnrip/GrayTone.h"
#include "prnrip/Halftone.h"
#include "prnrip/ToneCurve.h"
#include "prnrip/ToneSettings.h"
#include "prnrip/RipJob.h"
#include "prnrip/GrayRip.h"
#include "prnrip/Rip.h"
#include "prnrip/CmykRip.h"
#include "prnrip/ColorSeparation.h"

#include "prnrip/image/SourceImage.h"
#include "prnrip/image/ImageReader.h"
#include "prnrip/image/ContinuousInkImage.h"
#include "prnrip/color/ColorSettings.h"
#include "prnrip/color/ProfileReader.h"
#include "prnrip/color/CmykPreset.h"
#include "prnrip/geometry/GeometrySettings.h"
#include "prnrip/geometry/DeviceGrid.h"
#include "prnrip/geometry/InkGeometry.h"
#include "prnrip/mode/PrintMode.h"
#include "prnrip/mode/RasterMode.h"
#include "prnrip/mode/ChannelMap.h"
#include "prnrip/mode/RasterEncoding.h"
#include "prnrip/mode/DeviceLevels.h"
#include "prnrip/mode/CmykMode.h"
#include "prnrip/mode/RasterModeFile.h"
#include "prnrip/tone/GrayTone.h"
#include "prnrip/tone/Halftone.h"
#include "prnrip/tone/ToneCurve.h"
#include "prnrip/tone/ToneSettings.h"
#include "prnrip/gray/RipJob.h"
#include "prnrip/gray/GrayRip.h"

int main()
{
    auto mode=prnrip::cmyk2ReferenceMode();
    mode.outputChannels={{0,"K"},{1,"C"},{2,"M"},{3,"Y"}};
    return prnrip::resolveOutputChannelMap({"C","M","Y","K"},mode)
        ==std::vector<std::size_t>{3,0,1,2} ? 0 : 1;
}
