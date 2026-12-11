// JPEG 解码使用 libjpeg；APP2 ICC 与 APP1 EXIF 由本层保留、检查和归一化。
#include "ImageDecoders.h"
#include <opencv2/core.hpp>
#include <cstddef>
#include <cstdio>
#include <jpeglib.h>
#include <array>
#include <csetjmp>
#include <cstring>
#include <limits>
#include <set>
#include <stdexcept>

namespace {
struct Error {jpeg_error_mgr base{};std::jmp_buf jump;char message[JMSG_LENGTH_MAX]{};};
struct Input {
    jpeg_decompress_struct jpeg{};Error error;std::FILE* file=nullptr;bool created=false;
    ~Input(){if(created)jpeg_destroy_decompress(&jpeg);if(file)std::fclose(file);}
};
void fail(j_common_ptr jpeg){auto* e=reinterpret_cast<Error*>(jpeg->err);jpeg->err->format_message(jpeg,e->message);std::longjmp(e->jump,1);}
void warning(j_common_ptr jpeg,int level){if(level<0)fail(jpeg);}
// setjmp 所在函数只保留普通局部变量；Mat/vector/文件均由调用方栈帧拥有。
void header(Input& input){
    if(setjmp(input.error.jump))throw std::runtime_error(std::string("Invalid JPEG: ")+input.error.message);
    input.created=true;jpeg_create_decompress(&input.jpeg);jpeg_stdio_src(&input.jpeg,input.file);
    jpeg_save_markers(&input.jpeg,JPEG_APP0+1,0xffff);jpeg_save_markers(&input.jpeg,JPEG_APP0+2,0xffff);
    if(jpeg_read_header(&input.jpeg,TRUE)!=JPEG_HEADER_OK)throw std::invalid_argument("Expected a JPEG image header");
}
void pixels(Input& input,prnrip::SourceImage& source,bool rgb){
    if(setjmp(input.error.jump))throw std::runtime_error(std::string("Invalid or incomplete JPEG: ")+input.error.message);
    input.jpeg.out_color_space=rgb?JCS_RGB:JCS_GRAYSCALE;
    if(!jpeg_start_decompress(&input.jpeg))throw std::runtime_error("Cannot start JPEG decompression");
    if(input.jpeg.output_width>std::numeric_limits<int>::max() || input.jpeg.output_height>std::numeric_limits<int>::max())
        throw std::invalid_argument("JPEG dimensions exceed cv::Mat limits");
    if(input.jpeg.output_components!=(rgb?3:1))throw std::invalid_argument("Unexpected JPEG output components");
    source.pixels.create(input.jpeg.output_height,input.jpeg.output_width,rgb?CV_8UC3:CV_8UC1);
    while(input.jpeg.output_scanline<input.jpeg.output_height){
        JSAMPROW row=source.pixels.ptr<unsigned char>(input.jpeg.output_scanline);
        if(jpeg_read_scanlines(&input.jpeg,&row,1)!=1)throw std::runtime_error("Incomplete JPEG scanline");
    }
    if(!jpeg_finish_decompress(&input.jpeg))throw std::runtime_error("Incomplete JPEG image");
}

/// 只解释 EXIF IFD0 中的方向/密度；每次取值先验证标记内的相对偏移。
struct Exif {
    const unsigned char* data;std::size_t size;bool little;
    void bounds(std::size_t at,std::size_t count)const{if(at>size || count>size-at)throw std::invalid_argument("EXIF offset exceeds APP1 marker");}
    std::uint16_t u16(std::size_t at)const{bounds(at,2);return little?data[at]|(unsigned(data[at+1])<<8):(unsigned(data[at])<<8)|data[at+1];}
    std::uint32_t u32(std::size_t at)const{bounds(at,4);std::uint32_t n=0;for(int i=0;i<4;++i)n|=std::uint32_t(data[at+i])<<(8*(little?i:3-i));return n;}
    double rational(std::size_t at)const{const auto a=u32(at),b=u32(at+4);if(!a||!b)throw std::invalid_argument("Invalid EXIF density rational");return double(a)/b;}
};
void exif(const unsigned char* data,std::size_t size,prnrip::SourceMetadata& metadata){
    if(size<8 || !((data[0]=='I'&&data[1]=='I')||(data[0]=='M'&&data[1]=='M')))throw std::invalid_argument("Invalid EXIF TIFF header");
    Exif e{data,size,data[0]=='I'};if(e.u16(2)!=42)throw std::invalid_argument("Unsupported EXIF TIFF signature");
    const auto offset=e.u32(4);if(offset<8)throw std::invalid_argument("Invalid EXIF IFD0 offset");
    const auto count=e.u16(offset);e.bounds(std::size_t(offset)+2,std::size_t(count)*12+4);
    std::optional<double> x,y;unsigned unit=2;std::set<unsigned> seen;
    for(unsigned i=0;i<count;++i){const auto at=std::size_t(offset)+2+i*12;const auto tag=e.u16(at);
        if(tag!=274 && tag!=282 && tag!=283 && tag!=296)continue;
        if(!seen.insert(tag).second)throw std::invalid_argument("Duplicate EXIF direction/density tag");
        if(e.u32(at+4)!=1 || e.u16(at+2)!=(tag==282||tag==283?5:3))throw std::invalid_argument("Invalid EXIF tag type/count");
        if(tag==274){const auto o=e.u16(at+8);if(o<1||o>8)throw std::invalid_argument("Invalid EXIF orientation");metadata.originalOrientation=static_cast<prnrip::ImageOrientation>(o);}
        if(tag==282)x=e.rational(e.u32(at+8));if(tag==283)y=e.rational(e.u32(at+8));
        if(tag==296){unit=e.u16(at+8);if(unit<1||unit>3)throw std::invalid_argument("Invalid EXIF resolution unit");}
    }
    if(unit!=1){if(x)metadata.dpiX=*x*(unit==3?2.54:1);if(y)metadata.dpiY=*y*(unit==3?2.54:1);}
}
void markers(Input& input,prnrip::SourceMetadata& metadata){
    // JFIF 的密度仅在具有物理单位时使用；可用的 EXIF 密度优先。
    const auto& j=input.jpeg;
    if(j.saw_JFIF_marker && (j.density_unit==1||j.density_unit==2)){
        const auto scale=j.density_unit==2?2.54:1;
        if(j.X_density)metadata.dpiX=j.X_density*scale;if(j.Y_density)metadata.dpiY=j.Y_density*scale;
    }
    std::array<std::vector<std::uint8_t>,256> parts;std::array<bool,256> seen{};unsigned total=0;bool hasExif=false;
    for(auto* m=j.marker_list;m;m=m->next){
        if(m->marker==JPEG_APP0+1 && m->data_length>=6 && std::memcmp(m->data,"Exif\0\0",6)==0){
            if(hasExif)throw std::invalid_argument("Multiple JPEG EXIF blocks are ambiguous");hasExif=true;exif(m->data+6,m->data_length-6,metadata);
        }
        if(m->marker!=JPEG_APP0+2 || m->data_length<12 || std::memcmp(m->data,"ICC_PROFILE\0",12)!=0)continue;
        if(m->data_length<14)throw std::invalid_argument("Incomplete JPEG ICC marker");
        const unsigned seq=m->data[12],count=m->data[13];
        if(!count || !seq || seq>count || (total&&total!=count) || seen[seq])throw std::invalid_argument("Invalid or duplicate JPEG ICC segment");
        total=count;seen[seq]=true;parts[seq].assign(m->data+14,m->data+m->data_length);
    }
    for(unsigned i=1;i<=total;++i){if(!seen[i] || parts[i].empty())throw std::invalid_argument("Missing or empty JPEG ICC segment");
        metadata.iccProfile.insert(metadata.iccProfile.end(),parts[i].begin(),parts[i].end());}
}
void orient(prnrip::SourceImage& source){
    auto& p=source.pixels;const auto o=static_cast<int>(source.metadata.originalOrientation);cv::Mat result;
    switch(o){case 1:return;case 2:cv::flip(p,result,1);break;case 3:cv::flip(p,result,-1);break;
    case 4:cv::flip(p,result,0);break;case 5:cv::transpose(p,result);break;
    case 6:cv::rotate(p,result,cv::ROTATE_90_CLOCKWISE);break;
    case 7:cv::transpose(p,result);cv::flip(result,result,-1);break;case 8:cv::rotate(p,result,cv::ROTATE_90_COUNTERCLOCKWISE);break;}
    p=std::move(result);if(o>=5)std::swap(source.metadata.dpiX,source.metadata.dpiY);
}
}
prnrip::SourceImage prnrip::readJpeg(const std::filesystem::path& path,ImageReadMode mode){
    Input input;input.jpeg.err=jpeg_std_error(&input.error.base);input.error.base.error_exit=fail;input.error.base.emit_message=warning;
#ifdef _WIN32
    input.file=_wfopen(path.c_str(),L"rb");
#else
    input.file=std::fopen(path.c_str(),"rb");
#endif
    if(!input.file)throw std::runtime_error("Cannot open JPEG: "+path.string());
    header(input);const bool rgb=mode==ImageReadMode::rgbOnly;
    const auto color=input.jpeg.jpeg_color_space;
    if(input.jpeg.data_precision!=8 || (rgb?(color!=JCS_RGB&&color!=JCS_YCbCr):color!=JCS_GRAYSCALE))
        throw std::invalid_argument("Expected requested gray/RGB8 JPEG; CMYK/YCCK and implicit color conversion are unsupported");
    SourceImage source;source.metadata.format=ImageFormat::jpeg;source.colorModel=rgb?ColorModel::rgb:ColorModel::gray;
    markers(input,source.metadata);pixels(input,source,rgb);orient(source);return source;
}
