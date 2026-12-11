// 测试解码器：先输出归一后的尺寸/方向/元数据，再输出 RGB 原始字节。
#include "prnrip/image/ImageReader.h"
#include <iostream>
#include <iomanip>
int main(int argc,char**argv){
 if(argc!=2)return 2;
 try{auto s=prnrip::readImage(argv[1],prnrip::ImageReadMode::rgbOnly);
  std::cout<<s.pixels.cols<<' '<<s.pixels.rows<<' '<<int(s.metadata.originalOrientation)<<' ';
  for(int y=0;y<s.pixels.rows;++y)for(int x=0;x<s.pixels.cols*3;++x)
   std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(s.pixels.ptr<unsigned char>(y)[x]);
  std::cout<<' ';for(auto b:s.metadata.iccProfile)std::cout<<std::setw(2)<<unsigned(b);
 }catch(const std::exception&e){std::cerr<<e.what();return 1;}
}
