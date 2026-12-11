// 用 libjpeg 编码固定测试图，再以手写像素/方向预期检查项目解码；不经过 OpenCV JPEG 解码。
#include "prnrip/image/ImageReader.h"
#include "prnrip/color/ProfileReader.h"
#include <opencv2/imgcodecs.hpp>
#include <cstddef>
#include <cstdio>
#include <jpeglib.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs=std::filesystem;
using Bytes=std::vector<unsigned char>;
void require(bool b,const char* s){if(!b)throw std::runtime_error(s);}
Bytes exif(int orientation,bool big=false){
    // 小端 TIFF IFD0：方向、X/YResolution 与英寸单位，源 DPI 为 300×600。
    Bytes b=big?Bytes{'E','x','i','f',0,0,'M','M',0,42,0,0,0,8,0,4}:Bytes{'E','x','i','f',0,0,'I','I',42,0,8,0,0,0,4,0};
    auto u16=[&](unsigned n){b.push_back(big?n>>8:n&255);b.push_back(big?n&255:n>>8);};
    auto u32=[&](unsigned n){for(int i=0;i<4;++i)b.push_back((n>>(8*(big?3-i:i)))&255);};
    for(auto tag:{274,282,283,296}){u16(tag);u16(tag==282||tag==283?5:3);u32(1);
        if(tag==274||tag==296){u16(tag==274?orientation:2);u16(0);}else u32(tag==282?62:70);}
    u32(0);u32(300);u32(1);u32(600);u32(1);return b;
}
void encode(const fs::path& path,bool gray,bool progressive,bool ycbcr,const std::vector<Bytes>& icc={},Bytes meta={},bool cmyk=false){
    jpeg_compress_struct c{};jpeg_error_mgr err;c.err=jpeg_std_error(&err);jpeg_create_compress(&c);
    unsigned char* data=nullptr;unsigned long size=0;jpeg_mem_dest(&c,&data,&size);
    c.image_width=16;c.image_height=24;c.input_components=cmyk?4:gray?1:3;c.in_color_space=cmyk?JCS_CMYK:gray?JCS_GRAYSCALE:JCS_RGB;
    jpeg_set_defaults(&c);if(!gray && !ycbcr && !cmyk)jpeg_set_colorspace(&c,JCS_RGB);
    c.density_unit=1;c.X_density=72;c.Y_density=144;jpeg_set_quality(&c,100,TRUE);
    if(progressive)jpeg_simple_progression(&c);jpeg_start_compress(&c,TRUE);
    if(!meta.empty())jpeg_write_marker(&c,JPEG_APP0+1,meta.data(),meta.size());
    for(const auto& m:icc)jpeg_write_marker(&c,JPEG_APP0+2,m.data(),m.size());
    Bytes row(16*c.input_components);
    while(c.next_scanline<c.image_height){for(int x=0;x<16;++x){const auto v=32*(1+x/8+2*(c.next_scanline/8));
        if(gray)row[x]=v;else for(int k=0;k<c.input_components;++k)row[x*c.input_components+k]=ycbcr?128:v+k*16;}
        JSAMPROW p=row.data();jpeg_write_scanlines(&c,&p,1);}
    jpeg_finish_compress(&c);std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<char*>(data),size);f.close();free(data);jpeg_destroy_compress(&c);
}
int main(int argc,char** argv){try{
    if(argc!=4)return 2;const std::string which=argv[1];const fs::path root=argv[2];fs::create_directories(root);
    const auto profile=prnrip::readIccProfileFile(argv[3]).bytes;
    std::vector<Bytes> markers;
    for(int seq:{3,1,2}){Bytes m={'I','C','C','_','P','R','O','F','I','L','E',0,static_cast<unsigned char>(seq),3};
        const auto first=profile.size()*(seq-1)/3,last=profile.size()*seq/3;m.insert(m.end(),profile.begin()+first,profile.begin()+last);markers.push_back(m);}
    const auto file=root/"source.jpg";
    if(which=="decode" || which=="fixtures"){
        for(bool gray:{false,true})for(bool progressive:{false,true}){
            encode(file,gray,progressive,false);const auto s=prnrip::readImage(file,gray?prnrip::ImageReadMode::grayOnly:prnrip::ImageReadMode::rgbOnly);
            require(s.pixels.cols==16&&s.pixels.rows==24,"JPEG dimensions");
            for(int y=0;y<24;++y)for(int x=0;x<16;++x)for(int k=0;k<(gray?1:3);++k)
                require(s.pixels.ptr<unsigned char>(y)[x*(gray?1:3)+k]==32*(1+x/8+2*(y/8))+k*16,"JPEG golden pixels");
        }
        encode(root/"ycbcr.jpeg",false,true,true);auto y=prnrip::readImage(root/"ycbcr.jpeg",prnrip::ImageReadMode::rgbOnly);
        require(cv::countNonZero(y.pixels.reshape(1)!=128)==0,"YCbCr to RGB");
        fs::copy_file(root/"ycbcr.jpeg",root/"renamed.bin",fs::copy_options::overwrite_existing);
        require(prnrip::readImage(root/"renamed.bin",prnrip::ImageReadMode::rgbOnly).pixels.size()==y.pixels.size(),"signature dispatch");
        encode(root/"rgb.jpg",false,true,false,markers,exif(6));const auto s=prnrip::readImage(root/"rgb.jpg",prnrip::ImageReadMode::rgbOnly);
        cv::Mat bgr(s.pixels.size(),CV_8UC3);for(int r=0;r<bgr.rows;++r)for(int x=0;x<bgr.cols;++x)for(int k=0;k<3;++k)bgr.ptr<unsigned char>(r)[x*3+k]=s.pixels.ptr<unsigned char>(r)[x*3+2-k];
        require(cv::imwrite((root/"reference.png").string(),bgr),"PNG reference write");
        encode(root/"gray.jpg",true,true,false);const auto g=prnrip::readImage(root/"gray.jpg");require(cv::imwrite((root/"gray.png").string(),g.pixels),"gray reference write");
    }else if(which=="metadata"){
        for(bool big:{false,true})for(int o=1;o<=8;++o){encode(file,false,false,false,markers,exif(o,big));const auto s=prnrip::readImage(file,prnrip::ImageReadMode::rgbOnly);
            require(s.metadata.iccProfile==profile,"JPEG ICC split/order reconstruction");
            require(int(s.metadata.originalOrientation)==o,"EXIF original orientation");
            require(s.pixels.cols==(o>=5?24:16)&&s.pixels.rows==(o>=5?16:24),"EXIF rotated dimensions");
            require(s.metadata.dpiX==(o>=5?600:300)&&s.metadata.dpiY==(o>=5?300:600),"EXIF density priority/swap");
            for(int y=0;y<s.pixels.rows;++y)for(int x=0;x<s.pixels.cols;++x){int sx=x,sy=y;
                if(o==2)sx=15-x;if(o==3){sx=15-x;sy=23-y;}if(o==4)sy=23-y;
                if(o==5){sx=y;sy=x;}if(o==6){sx=y;sy=23-x;}if(o==7){sx=15-y;sy=23-x;}if(o==8){sx=15-y;sy=x;}
                for(int k=0;k<3;++k)require(s.pixels.ptr<unsigned char>(y)[3*x+k]==32*(1+sx/8+2*(sy/8))+k*16,"EXIF orientation pixels");}
        }
        encode(file,false,false,true);const auto s=prnrip::readImage(file,prnrip::ImageReadMode::rgbOnly);
        require(s.metadata.dpiX==72&&s.metadata.dpiY==144,"JFIF density");
    }else if(which=="reject"){
        auto rejected=[&]{try{prnrip::readImage(file,prnrip::ImageReadMode::rgbOnly);return false;}catch(const std::exception&){return true;}};
        encode(file,true,false,false);require(rejected(),"No implicit gray to RGB");
        encode(file,false,false,false,{},{},true);require(rejected(),"CMYK JPEG must be explicitly rejected");
        auto bad=markers;bad.pop_back();encode(file,false,false,false,bad);require(rejected(),"Missing ICC segment");
        bad=markers;bad.push_back(markers[0]);encode(file,false,false,false,bad);require(rejected(),"Duplicate ICC segment");
        bad=markers;bad[0][12]=0;encode(file,false,false,false,bad);require(rejected(),"Invalid ICC sequence");
        encode(file,false,false,false,{},exif(9));require(rejected(),"Invalid EXIF orientation");
        auto broken=exif(1);broken[10]=255;broken[11]=255;encode(file,false,false,false,{},broken);require(rejected(),"EXIF offset bounds");
        encode(file,false,true,true);fs::resize_file(file,fs::file_size(file)-10);require(rejected(),"Truncated JPEG must not synthesize EOI");
    }else return 2;
    std::cout<<"JPEG "<<which<<" verified\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
