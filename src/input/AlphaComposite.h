#pragma once
#include "prnrip/image/SourceImage.h"
#include <stdexcept>

namespace prnrip {
/**
 * @brief 将解码后的 RGBA8 合成到白底，输出既有流水线要求的 RGB8。
 * @param source 解码器持有的图像；合成后替换像素并记录透明度处理。
 * @param associated TIFF 是否明确标为预乘 Alpha；PNG 使用非预乘。
 * @note 在源颜色空间的编码数值上合成，不做线性光合成；ICC 字节保持原样。
 *       这里只定义软件白底策略，不保证任意输出 ICC 下纯白都对应零墨。
 */
inline void compositeWhite(SourceImage& source, bool associated=false)
{
    const auto& rgba=source.pixels;
    cv::Mat rgb(rgba.rows,rgba.cols,CV_8UC3);
    for(int y=0;y<rgba.rows;++y){
        const auto* input=rgba.ptr<unsigned char>(y);auto* output=rgb.ptr<unsigned char>(y);
        for(int x=0;x<rgba.cols;++x){
            const unsigned alpha=input[4*x+3];
            for(int c=0;c<3;++c){
                const unsigned value=input[4*x+c];
                if(associated && value>alpha)
                    throw std::invalid_argument("Invalid TIFF premultiplied RGB sample exceeds alpha");
                output[3*x+c]=static_cast<unsigned char>(associated
                    ?value+255-alpha:(value*alpha+255*(255-alpha)+127)/255);
            }
        }
    }
    source.pixels=std::move(rgb);
    source.metadata.alphaCompositedOnWhite=true;
}
}
