// PRN 输出适配。这里负责当前 48 字节模式的头字段与发布，具体位打包复用 prn_core。
#include "PublishPrn.h"
#include "prn_core/PrnWriter.h"

#include <cerrno>
#include <algorithm>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <system_error>
#include <limits>
#include <opencv2/core.hpp>
#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <fcntl.h>
#include <unistd.h>
#include <sys/syscall.h>
#endif

namespace fs = std::filesystem;

namespace {

/**
 * @brief 为本次作业保留一个临时目录，并在退出时尝试清理
 *
 * 目录建在输出文件所在的父目录内，便于写完后通过同一文件系统发布。
 * Writer 先写入其中的 job.prn，完成全部行并关闭后再交给 moveNewFile。
 */
struct StagingDirectory {
    fs::path path;
    /**
     * @param parent 输出文件所在的父目录，须已存在且可写。
     * @note 用 create_directory 的成功返回来确认本次调用实际占有了目录，
     *       遇到同名目录就换一个随机名称重试。
     */
    explicit StagingDirectory(const fs::path& parent)
    {
        std::random_device random;
        for (int attempt = 0; attempt < 32; ++attempt) {
            path = parent / (".prnrip-" + std::to_string(random()));
            if (fs::create_directory(path)) return;
        }
        throw std::runtime_error("Could not reserve a temporary output directory");
    }
    ~StagingDirectory()
    {
        // 析构也可能发生在异常退出过程中，清理失败时使用 error_code 接收错误。
        std::error_code ignored;
        fs::remove(path / "job.prn", ignored);
        fs::remove(path, ignored);
    }
};

/**
 * @brief 将已经写完的临时文件发布到一个新的目标路径
 * @param source 已关闭的临时 PRN 文件。
 * @param output 调用方指定的最终路径。
 * @throws std::system_error / std::filesystem::filesystem_error 发布失败时抛出。
 * @note 覆盖保护由文件系统操作一次完成，避免“先检查存在、再写入”之间的竞争。
 *       其他平台的硬链接路径由临时目录对象在退出时移除源链接。
 */
void moveNewFile(const fs::path& source, const fs::path& output)
{
#ifdef _WIN32
    if (!MoveFileExW(source.c_str(), output.c_str(), 0))
        throw std::system_error(GetLastError(), std::system_category(), "Publish PRN");
#elif defined(__APPLE__)
    if (renamex_np(source.c_str(), output.c_str(), RENAME_EXCL) != 0)
        throw std::system_error(errno, std::generic_category(), "Publish PRN");
#elif defined(__linux__) && defined(SYS_renameat2)
    if (syscall(SYS_renameat2, AT_FDCWD, source.c_str(), AT_FDCWD, output.c_str(),
                RENAME_NOREPLACE) != 0)
        throw std::system_error(errno, std::generic_category(), "Publish PRN");
#else
    fs::create_hard_link(source, output);
#endif
}

} // namespace

void prnrip::publishGray(const fs::path& output, const cv::Mat& plane,
                         RasterEncoding encoding, std::uint32_t dpiX, std::uint32_t dpiY)
{
    publishRaster(output,{plane},encoding,dpiX,dpiY);
}

void prnrip::publishRaster(const fs::path& output,const std::vector<cv::Mat>& planes,
                           RasterEncoding encoding,std::uint32_t dpiX,std::uint32_t dpiY)
{
    validateRasterEncoding(encoding);
    const auto bits = encoding.bitsPerSample;
    if (bits == 3)
        throw std::invalid_argument("3bpp needs a separately specified bitstream codec");
    if(planes.empty() || planes.size()>std::numeric_limits<std::uint32_t>::max() || dpiX==0 || dpiY==0)
        throw std::invalid_argument("Expected nonempty raster and positive DPI");
    const auto& plane=planes.front();
    for(const auto& p:planes)
        if(p.empty() || p.dims!=2 || p.type()!=CV_8UC1 || p.size()!=plane.size())
            throw std::invalid_argument("Raw planes must match in size and fit the encoding capacity");
    // raw 范围统一由 Writer 校验，避免在适配层再扫描整图。
    publishRasterBands(output,plane.size(),static_cast<std::uint32_t>(planes.size()),encoding,dpiX,dpiY,
        [&](int y,int rows) {
            std::vector<cv::Mat> band;
            for(const auto& p:planes)band.push_back(p.rowRange(y,y+rows));
            return band;
        });
}

void prnrip::publishRasterBands(const fs::path& output,cv::Size size,std::uint32_t colors,
                                RasterEncoding encoding,std::uint32_t dpiX,std::uint32_t dpiY,
                                const std::function<std::vector<cv::Mat>(int,int)>& produce)
{
    validateRasterEncoding(encoding);
    const auto bits=encoding.bitsPerSample;
    if(bits==3)throw std::invalid_argument("3bpp needs a separately specified bitstream codec");
    if(size.width<=0 || size.height<=0 || colors==0 || dpiX==0 || dpiY==0 || !produce)
        throw std::invalid_argument("Expected positive raster dimensions, channels and DPI");
    // 1. 文件位深来自模式编码，不来自有效档位数。gray1 的头是软件参考，待设备确认。
    // 48 字节头的 paperWidth 与其余保留字段置零；S01 的既有字段保持不变。
    prn::PrnHeader header{};
    header.signature = 0x5555;
    header.xDpi = dpiX;
    header.yDpi = dpiY;
    header.width = size.width;
    header.height = size.height;
    header.colors = colors;
    header.reserved0 = bits;
    // 一行先计算有效位数，再对齐到 32 位。宽度乘位深必须先提升到 uint64_t。
    const auto stride=((std::uint64_t(header.width)*bits+31u)/32u)*4u;
    if(stride>std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("PRN row stride exceeds uint32 capacity");
    header.bytesPerLine = static_cast<std::uint32_t>(stride);

    // 2. 用独立目录承接 Writer 的半成品，失败退出时由 staging 尝试清理。
    StagingDirectory staging(output.parent_path());
    const auto temporary = staging.path / "job.prn";
    prn::PrnStatus status;
    // 3. 使用零 padding 的条带 Writer。各平面元素是 raw 码，不先乘 85 或 255。
    // Writer 按 MSB 优先打包，1bpp 每字节八码、2bpp 每字节四码。
    prn::PrnWriter writer;
    if (!writer.open(temporary.string(),header,bits,nullptr,false,status))
        throw std::runtime_error(status.message);
    const auto bandRows=static_cast<int>(std::min<std::uint64_t>(256,
        std::max<std::uint64_t>(1,(8u<<20)/(std::uint64_t(size.width)*colors))));
    for(int y=0;y<size.height;) {
        const int rows=std::min(bandRows,size.height-y);
        const auto band=produce(y,rows);
        if(!writer.writeBand(y,rows,band,status)) {
            if(status.code==prn::PrnErrorCode::kValueOutOfRange)
                throw std::invalid_argument(status.message);
            throw std::runtime_error(status.message);
        }
        y+=rows;
    }
    if(!writer.close(status))throw std::runtime_error(status.message);
    // 4. Writer 成功返回表示全部行已写完且文件关闭，此时再发布到最终路径。
    moveNewFile(temporary, output);
}
