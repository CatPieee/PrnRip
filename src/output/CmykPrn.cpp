#include "prnrip/CmykRip.h"
#include "prnrip/mode/CmykMode.h"
#include "prnrip/geometry/DeviceGrid.h"
#include "prnrip/geometry/InkGeometry.h"
#include "PublishPrn.h"
#include <algorithm>
#include <stdexcept>

void prnrip::writeCmykPrn(const CmykRaster& raster,std::uint32_t dpiX,std::uint32_t dpiY,
                         const std::filesystem::path& output)
{
    writeCmykPrn(raster,PreparedCmykMode(CmykRipJob{}),dpiX,dpiY,output);
}

namespace {
std::array<cv::Mat,4> outputPlanes(const prnrip::CmykRaster& raster,const prnrip::PreparedCmykMode& mode,
                                 bool writerChecksCapacity)
{
    // 先验证区域和每个逻辑平面，再按已经编译的槽位索引取视图。
    for(const auto& plane:raster.planes)
        if(plane.empty() || plane.dims!=2 || plane.type()!=CV_8UC1)
            throw std::invalid_argument("Expected nonempty 2D CMYK byte-code planes");
    const auto size=raster.planes[0].size();
    if(raster.fullSize.width<=0 || raster.fullSize.height<=0 || raster.origin.x<0 || raster.origin.y<0 ||
       raster.origin.x>raster.fullSize.width || raster.origin.y>raster.fullSize.height ||
       size.width>raster.fullSize.width-raster.origin.x || size.height>raster.fullSize.height-raster.origin.y)
        throw std::invalid_argument("CMYK raw region must fit a positive full grid");
    for(std::size_t c=0;c<4;++c){
        const auto& plane=raster.planes[c];
        if(plane.empty() || plane.dims!=2 || plane.type()!=CV_8UC1 || plane.size()!=size)
            throw std::invalid_argument("CMYK raw planes must match and contain byte codes");
        std::array<bool,4> active{};
        for(const auto& level:*mode.logicalChannels()[c].levels)active[level.code]=true;
        // 全四码模式只需 Writer 的容量校验；稀疏模式仍在这里拒绝未启用码。
        if(writerChecksCapacity && std::all_of(active.begin(),active.end(),[](bool value){return value;}))continue;
        for(int y=0;y<plane.rows;++y){
            const auto* row=plane.ptr<unsigned char>(y);
            for(int x=0;x<plane.cols;++x)
                if(row[x]>=4 || !active[row[x]])throw std::invalid_argument("Raw code is not enabled for its logical ink");
        }
    }
    std::array<cv::Mat,4> result;
    for(std::size_t slot=0;slot<4;++slot)result[slot]=raster.planes[mode.sourceIndexByOutputSlot()[slot]];
    return result;
}
}

std::array<cv::Mat,4> prnrip::cmykOutputPlanes(const CmykRaster& raster,const PreparedCmykMode& mode)
{
    return outputPlanes(raster,mode,false);
}

void prnrip::writeCmykPrn(const CmykRaster& raster,const PreparedCmykMode& mode,
                         std::uint32_t dpiX,std::uint32_t dpiY,const std::filesystem::path& output)
{
    // 本轮交付完整文件；带坐标的加网结果可供未来调度使用，但不可误写成整幅。
    if(raster.origin!=cv::Point(0,0) || raster.fullSize.width<=0 || raster.fullSize.height<=0)
        throw std::invalid_argument("PRN output requires a complete CMYK grid at origin zero");
    const auto ordered=outputPlanes(raster,mode,true);
    for(const auto& plane:ordered)
        if(plane.size()!=raster.fullSize)throw std::invalid_argument("CMYK raster must cover the full grid");
    const std::vector<cv::Mat> planes(ordered.begin(),ordered.end());
    publishRaster(output,planes,mode.mode().encoding,dpiX,dpiY);
}

void prnrip::writeCmykPrn(const ContinuousInkImage& source,const CmykRipJob& job,
                         const std::filesystem::path& output)
{
    if(job.dpiX==0 || job.dpiY==0)throw std::invalid_argument("Both DPI values must be positive");
    const PreparedCmykMode mode(job);
    const auto target=resolveDeviceSize(source.fullSize,job.dpiX,job.dpiY,job.physicalSize);
    if(source.origin!=cv::Point(0,0) || source.planes.size()!=4)
        throw std::invalid_argument("PRN output requires a complete CMYK source at origin zero");
    for(const auto& p:source.planes)
        if(p.samples.empty() || p.samples.dims!=2 || p.samples.type()!=CV_32FC1 || p.samples.size()!=source.fullSize)
            throw std::invalid_argument("CMYK source planes must cover the full grid");
    // 重采样仍使用整图坐标和邻域；曲线、加网和设备码按条带消费。
    const auto device=target==source.fullSize ? source : resampleContinuousInk(source,target);
    publishRasterBands(output,target,4,mode.mode().encoding,job.dpiX,job.dpiY,
        [&](int y,int rows) {
            ContinuousInkImage band{target,{0,y},{}};
            for(const auto& p:device.planes)band.planes.push_back({p.id,p.samples.rowRange(y,y+rows)});
            const auto raster=rasterizeCmykWithMode(band,mode);
            std::vector<cv::Mat> ordered;
            // 生产器已经按已准备档位选码；Writer 保留 raw 容量校验。
            for(const auto index:mode.sourceIndexByOutputSlot())ordered.push_back(raster.planes[index]);
            return ordered;
        });
}
