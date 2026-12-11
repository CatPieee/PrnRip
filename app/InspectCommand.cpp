// 诊断已有 PRN，格式读取和 raw 解包均复用共享 prn_core；本入口只整理用户输出。
#include "Commands.h"
#include "prn_core/PrnBpp.h"
#include "prn_core/PrnReader.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

int runInspectCommand(int argc,char** argv)
{
    constexpr auto usage="PrnRip inspect INPUT.prn [--bpp 1|2|4|8]\n"
                         "Reads Hoson48 or uncompressed BYHX84; reports stored raw codes without changing the file.\n";
    if(argc==2 && std::string_view(argv[1])=="--help"){std::cout<<usage;return 0;}
    if((argc!=2 && argc!=4) || (argc==4 && std::string_view(argv[2])!="--bpp")){
        std::cerr<<usage;return 2;
    }
    try {
        // 1. 自动位深只负责选择参数；BYHX 的明确字段和后续完整文件校验由 Reader 把关。
        std::ifstream file(std::filesystem::path(argv[1]),std::ios::binary);
        if(!file)throw std::runtime_error("Cannot open input PRN");
        prn::PrnHeader header;prn::PrnStatus status;
        if(!prn::prnReadHeader(file,header,status))throw std::runtime_error(status.message);
        file.close();
        std::uint32_t bits=0;
        if(argc==4){
            const std::string_view value(argv[3]);const auto result=std::from_chars(value.data(),value.data()+value.size(),bits);
            if(result.ec!=std::errc{} || result.ptr!=value.data()+value.size())throw std::invalid_argument("Invalid bpp");
        }else{
            prn::PrnBppSource source;
            if(!prn::prnResolveBpp(header,bits,source,status))throw std::invalid_argument(status.message+"; use --bpp explicitly");
        }
        prn::PrnReader reader;
        if(!reader.open(argv[1],bits,status))throw std::runtime_error(status.message);
        const auto& h=reader.header();
        std::cout<<"Format: "<<prn::prnHeaderFormatName(h.format)<<"\nHeader bytes: "<<prn::prnHeaderBytes(h)
                 <<"\nSize: "<<h.width<<" x "<<h.height<<"\nChannels: "<<h.colors<<"\nBpp: "<<bits
                 <<"\nDPI: "<<h.xDpi<<" x "<<h.yDpi<<"\nBytes per channel row: "<<h.bytesPerLine
                 <<"\nFile bytes: "<<std::filesystem::file_size(argv[1])<<'\n';
        if(h.format==prn::PrnHeaderFormat::kByhx84)
            std::cout<<"Version: "<<h.byhx.version<<"\nCompression: "<<h.byhx.compression
                     <<"\nBidirection: "<<h.byhx.bidirection<<"\nPass: "<<h.reserved1<<"\nSpeed: "<<h.byhx.speed<<'\n';
        // 2. 分带累加频数，不把整幅 raw 平面留在内存，也不猜通道的实际墨色和极性。
        std::vector<std::array<std::uint64_t,256>> counts(h.colors);
        std::vector<cv::Mat> planes;
        for(std::uint32_t y=0;y<h.height;){
            const auto rows=std::min(64u,h.height-y);
            if(!reader.readBand(y,rows,planes,status))throw std::runtime_error(status.message);
            for(std::size_t c=0;c<planes.size();++c)for(int row=0;row<planes[c].rows;++row){
                const auto* pixels=planes[c].ptr<unsigned char>(row);
                for(int x=0;x<planes[c].cols;++x)++counts[c][pixels[x]];
            }
            y+=rows;
        }
        for(std::size_t c=0;c<counts.size();++c){
            std::cout<<"Channel "<<c<<':';
            for(unsigned value=0;value<(1u<<bits);++value)std::cout<<' '<<value<<'='<<counts[c][value];
            std::cout<<'\n';
        }
        std::cout<<"Raw codes only; stored channel order and polarity are preserved.\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"PrnRip inspect: "<<error.what()<<'\n';return 1;}
}
