// 模式层验收只处理名称、档位和索引，不借助图像、ICC 或 Writer 构造预期。
#include "prnrip/mode/RasterMode.h"
#include "prnrip/mode/ChannelMap.h"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace prnrip;

void require(bool ok, const std::string& message)
{
    if (!ok) throw std::runtime_error(message);
}

void rejects(const std::function<void()>& operation)
{
    bool rejected=false;
    try { operation(); } catch (const std::invalid_argument&) { rejected=true; }
    require(rejected,"Expected std::invalid_argument");
}

bool same(const RasterModeDefinition& a, const RasterModeDefinition& b)
{
    if (a.id!=b.id || a.revision!=b.revision || a.encoding.bitsPerSample!=b.encoding.bitsPerSample ||
        a.inks.size()!=b.inks.size() || a.outputChannels.size()!=b.outputChannels.size()) return false;
    for (std::size_t i=0; i<a.inks.size(); ++i) {
        if (a.inks[i].id!=b.inks[i].id || a.inks[i].levels.size()!=b.inks[i].levels.size()) return false;
        for (std::size_t j=0; j<a.inks[i].levels.size(); ++j)
            if (a.inks[i].levels[j].code!=b.inks[i].levels[j].code ||
                a.inks[i].levels[j].response!=b.inks[i].levels[j].response) return false;
    }
    for (std::size_t i=0; i<a.outputChannels.size(); ++i)
        if (a.outputChannels[i].slot!=b.outputChannels[i].slot ||
            a.outputChannels[i].inkId!=b.outputChannels[i].inkId) return false;
    return true;
}

void defaults()
{
    auto mode=cmyk2ReferenceMode();
    require(mode.id=="cmyk2-reference" && mode.revision==1 && mode.encoding.bitsPerSample==2,
            "Reference identity or encoding differs");
    const std::vector<std::string> ids{"C","M","Y","K"};
    require(mode.inks.size()==4 && mode.outputChannels.size()==4,"Reference ink count differs");
    const std::array<float,4> expected{0.f,1.f/3.f,2.f/3.f,1.f};
    for (std::size_t i=0; i<4; ++i) {
        require(mode.inks[i].id==ids[i],"Reference logical inks differ");
        require(mode.outputChannels[i].slot==i && mode.outputChannels[i].inkId==ids[i],"Reference output order differs");
        require(mode.inks[i].levels.size()==4,"Reference levels missing");
        for (std::size_t j=0; j<4; ++j)
            require(mode.inks[i].levels[j].code==j && mode.inks[i].levels[j].response==expected[j],
                    "Reference code/response differs from manual expectation");
    }
    validateRasterModeDefinition(mode);
    require(resolveOutputChannelMap(ids,mode)==std::vector<std::size_t>({0,1,2,3}),"Reference identity map differs");
    const auto snapshot=mode;
    validateRasterModeDefinition(mode);
    require(same(mode,snapshot),"Validation modified mode");
    // 返回独立值：用户改动自己的工厂结果，不得污染下一次作业或其他墨色的档位。
    mode.inks[0].levels[1].response=0.25f;
    mode.outputChannels[0].inkId="Changed";
    require(same(cmyk2ReferenceMode(),snapshot),"Reference factory shares mutable state");
    require(mode.inks[1].levels[1].response==expected[1],"Ink levels share mutable storage");
}

void mapping()
{
    auto mode=cmyk2ReferenceMode();
    const std::vector<std::string> source{"C","M","Y","K"};
    mode.outputChannels={{0,"K"},{1,"C"},{2,"M"},{3,"Y"}};
    require(resolveOutputChannelMap(source,mode)==std::vector<std::size_t>({3,0,1,2}),"CMYK to KCMY map differs");
    require(resolveOutputChannelMap({"Y","K","C","M"},mode)==std::vector<std::size_t>({1,2,3,0}),
            "Map assumed input vector order");
    // 独立按名称核对全部 24×24 种源/目标排列，绑定存放顺序也反转。
    std::vector<std::string> input{"C","K","M","Y"};
    do {
        std::vector<std::string> output{"C","K","M","Y"};
        do {
            for (std::size_t i=0; i<4; ++i) mode.outputChannels[i]={static_cast<std::uint32_t>(i),output[i]};
            std::reverse(mode.outputChannels.begin(),mode.outputChannels.end());
            std::reverse(mode.inks.begin(),mode.inks.end());
            const auto snapshot=mode;
            const auto savedInput=input;
            const auto indices=resolveOutputChannelMap(input,mode);
            require(indices.size()==4,"Map size differs");
            std::array<bool,4> used{};
            for (std::size_t slot=0; slot<4; ++slot) {
                require(indices[slot]<input.size(),"Map index out of bounds");
                require(!used[indices[slot]],"Map duplicates a source ink");
                used[indices[slot]]=true;
                require(input[indices[slot]]==output[slot],"Output slot is bound to wrong ink");
            }
            require(same(mode,snapshot) && input==savedInput,"Resolution changed input metadata");
        } while (std::next_permutation(output.begin(),output.end()));
    } while (std::next_permutation(input.begin(),input.end()));
    // 结构可以描述自定义墨组，不代表现有 CMYK 执行入口支持此多墨模式。
    RasterModeDefinition custom{"metadata-only",1,{2},
        {{"Orange",{{0,0},{3,1}}},{"LightCyan",{{0,0},{2,1}}},{"Black",{{0,0},{1,1}}}},
        {{2,"Orange"},{0,"Black"},{1,"LightCyan"}}};
    require(resolveOutputChannelMap({"LightCyan","Orange","Black"},custom)==std::vector<std::size_t>({2,0,1}),
            "Map hard-coded four CMYK names");
    auto indices=resolveOutputChannelMap(source,cmyk2ReferenceMode());
    indices[0]=3;
    require(resolveOutputChannelMap(source,cmyk2ReferenceMode())[0]==0,"Map result shares mutable storage");
}

void rejection()
{
    const std::vector<std::string> ids{"C","M","Y","K"};
    const auto original=cmyk2ReferenceMode();
    const auto bad=[&](const std::function<void(RasterModeDefinition&)>& edit) {
        auto mode=original; edit(mode);
        rejects([&]{validateRasterModeDefinition(mode);});
        // resolve 必须自带校验，不能仅在调用者手动 validate 时才安全。
        rejects([&]{resolveOutputChannelMap(ids,mode);});
    };
    bad([](auto& m){m.id.clear();});
    bad([](auto& m){m.revision=0;});
    bad([](auto& m){m.inks.clear();m.outputChannels.clear();});
    bad([](auto& m){m.inks[0].id.clear();});
    bad([](auto& m){m.inks[0].id="K";});
    bad([](auto& m){m.outputChannels.clear();});
    bad([](auto& m){m.outputChannels.pop_back();});
    bad([](auto& m){m.outputChannels.push_back({4,"Orange"});});
    bad([](auto& m){m.outputChannels[0].slot=1;});
    bad([](auto& m){m.outputChannels[0].slot=4;});
    bad([](auto& m){m.outputChannels[0].slot=std::numeric_limits<std::uint32_t>::max();});
    bad([](auto& m){m.outputChannels[0].inkId="K";});
    bad([](auto& m){m.outputChannels[0].inkId="Orange";});
    bad([](auto& m){m.outputChannels[0].inkId.clear();});
    bad([](auto& m){m.outputChannels[0].inkId="c";});
    for (unsigned bits:{0u,5u,16u,32u,std::numeric_limits<std::uint32_t>::max()})
        bad([bits](auto& m){m.encoding.bitsPerSample=bits;});
    for (const auto& source : std::vector<std::vector<std::string>>{
            {},{"C","M","Y"},{"C","M","Y","K","Orange"},{"C","M","Y","Y"},
            {"C","M","Y",""},{"C","M","Y","k"},{"C","M","Y","Orange"}})
        rejects([&]{resolveOutputChannelMap(source,original);});
    require(same(original,cmyk2ReferenceMode()),"Invalid attempts changed defaults");
}

void levels()
{
    for (unsigned bits:{1u,2u,3u,4u,8u}) {
        const unsigned maximum=(1u<<bits)-1;
        // 逻辑模型接受逆序 raw 与未用满的码槽；有效响应独立于编码数值。
        RasterModeDefinition mode{"levels-only",1,{bits},{{"K",{{maximum,0.f},{0,1.f}}}},{{0,"K"}}};
        validateRasterModeDefinition(mode);
        require(resolveOutputChannelMap({"K"},mode)==std::vector<std::size_t>({0}),"Logical bit-depth map differs");
    }
    auto mode=cmyk2ReferenceMode();
    mode.inks[0].levels={{3,0.f},{0,0.2f},{2,1.f}};
    const auto snapshot=mode;
    validateRasterModeDefinition(mode);
    require(same(mode,snapshot),"Validation rewrote nonuniform responses");
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    const std::vector<DeviceLevels> badLevels{
        {},{{0,0}},{{0,0},{4,1}},{{0,0},{256,1}},{{0,0},{std::numeric_limits<std::uint32_t>::max(),1}},
        {{0,0},{0,1}},{{0,0.1f},{3,1}},{{0,0},{3,0.9f}},{{0,0},{1,0.5f},{2,0.5f},{3,1}},
        {{0,0},{1,0.8f},{2,0.2f},{3,1}},{{0,0},{1,-0.1f},{3,1}},{{0,0},{1,1.1f},{3,1}},
        {{0,0},{1,nan},{3,1}},{{0,0},{1,inf},{3,1}}};
    for (const auto& table:badLevels) {
        auto invalid=cmyk2ReferenceMode();invalid.inks[0].levels=table;
        rejects([&]{validateRasterModeDefinition(invalid);});
        rejects([&]{resolveOutputChannelMap({"C","M","Y","K"},invalid);});
    }
}
}

int main(int argc, char** argv)
{
    if (argc!=2) return 2;
    try {
        const std::string name=argv[1];
        if (name=="defaults") defaults();
        else if (name=="mapping") mapping();
        else if (name=="reject") rejection();
        else if (name=="levels") levels();
        else return 2;
        std::cout<<"Raster mode "<<name<<" passed (metadata only)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
