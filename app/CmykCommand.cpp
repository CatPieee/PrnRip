// 连续分色命令：菜单和脚本共用，输出数值平面与配置证据。
#include "Commands.h"
#include "prnrip/ColorSeparation.h"
#include "prnrip/image/ImageReader.h"
#include "prnrip/color/ProfileReader.h"
#include "prnrip/color/CmykPreset.h"
#include "prnrip/CmykRip.h"
#include "prnrip/mode/CmykMode.h"
#include "prnrip/mode/RasterModeFile.h"
#include "ModeOptions.h"
#include <nlohmann/json.hpp>
#include "ToneCurveFile.h"
#include "GeometryOptions.h"
#include "prnrip/geometry/DeviceGrid.h"
#include "prnrip/geometry/InkGeometry.h"
#include <opencv2/imgcodecs.hpp>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string_view>
#include <charconv>
#include <iomanip>
#include <locale>
#include <optional>
#include <algorithm>

namespace fs=std::filesystem;
namespace {
const char* usage=
 "PrnRip cmyk INPUT NEW_OUTPUT_DIR --printer-icc FILE\n"
 "  [--source-icc FILE] [--assume-srgb yes|no]\n"
 "  [--intent relative|absolute|perceptual|saturation] [--bpc yes|no]\n"
 "  [--dpi-x N --dpi-y N] [--width-mm W --height-mm H]\n"
 "Input: RGB8 PNG/BMP/TIFF/JPEG; PNG/TIFF RGBA8 is composited on white. Without dimensions, the source grid is preserved.\n"
 "Dimensions require both DPI values. Source DPI metadata never changes the grid automatically.\n"
 "Resampling: ICC -> continuous CMYK -> area-down/center-linear-up -> curves/halftone.\n"
 "Output: C/M/Y/K.pfm (0..1 float32), request previews, selected ICCs, manifest.json.\n"
 "Output directory must not exist. Previews show request magnitude, not fabric colors.\n";
const char* prnUsage=
 "PrnRip cmyk-prn INPUT NEW_OUTPUT_DIR --dpi-x N --dpi-y N\n"
 "  --printer-icc FILE OR --preset FILE (schema 1 output-ICC preset)\n"
 "  [--source-icc FILE] [--assume-srgb yes|no]\n"
 "  [--intent relative|absolute|perceptual|saturation] [--bpc yes|no]\n"
 "  [--curve-c C.csv] [--curve-m M.csv] [--curve-y Y.csv] [--curve-k K.csv]\n"
 "  [--width-mm W --height-mm H]\n"
 "  [--output-order CMYK] (any uppercase permutation of CMYK, e.g. KCMY)\n"
 "  [--mode-file FILE] (schema 1 JSON; mutually exclusive with --output-order)\n"
 "--preset binds mode and output ICC; conflicts with --printer-icc, --mode-file, --output-order.\n"
 "JSON controls ID/revision, encoding, ink levels and slots; ICC/DPI/curves remain job options.\n"
 "Output: output.prn, continuous PFM/PNG, raw-code previews, ICCs and manifest.\n"
 "Mode: CMYK logical inks, default CMYK output order, 2bpp, shared-phase ordered8x8.\n"
 "Without dimensions, the source grid is preserved. Both dimensions specify a target rectangle.\n"
 "Resampling: ICC -> continuous CMYK -> area-down/center-linear-up -> curves/halftone.\n"
 "Source DPI metadata is informational; no extra mixed-ink limiting.\n"
 "Software reference only; printer driver compatibility is unverified.\n";

std::uint32_t dpi(std::string_view text) {
 std::uint32_t value=0;const auto result=std::from_chars(text.data(),text.data()+text.size(),value);
 if(result.ec!=std::errc{} || result.ptr!=text.data()+text.size() || value==0)
  throw std::invalid_argument("DPI must be a positive uint32");
 return value;
}

bool yesNo(std::string_view text){
 if(text=="yes")return true;if(text=="no")return false;
 throw std::invalid_argument("Boolean option must be yes or no");
}
/// 独占输出目录。失败清理本次生成物，manifest 最后关闭成功才表示完整交付。
struct OutputDirectory {
 fs::path path;bool complete=false;
 explicit OutputDirectory(const fs::path& p):path(p){
  if(!fs::create_directory(path))throw std::runtime_error("Output directory already exists");
 }
 ~OutputDirectory(){if(!complete){std::error_code error;fs::remove_all(path,error);}}
};
void writeBytes(const fs::path& path,const std::vector<std::uint8_t>& bytes){
 std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
 file.close();if(!file)throw std::runtime_error("Cannot write profile: "+path.string());
}
/// 仅写入本次已独占的新结果目录；目录失败清理与 manifest 完成标记沿用同一规则。
void writeText(const fs::path& path,const std::string& text){
 std::ofstream file(path,std::ios::binary);file.write(text.data(),text.size());file.close();
 if(!file)throw std::runtime_error("Cannot write preset snapshot: "+path.string());
}
/** @brief 标准单通道 PFM：小端 IEEE float32，文件行从底部向上，值仍为名义请求 0～1。 */
void writePfm(const fs::path& path,const cv::Mat& samples){
 static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,"PFM requires IEEE float32");
 std::ofstream file(path,std::ios::binary);
 file<<"Pf\n"<<samples.cols<<' '<<samples.rows<<"\n-1.0\n";
 std::vector<char> bytes(std::size_t(samples.cols)*4);
 for(int y=samples.rows-1;y>=0;--y){
  const auto* row=samples.ptr<float>(y);
  for(int x=0;x<samples.cols;++x){
   std::uint32_t bits;std::memcpy(&bits,row+x,4);
   for(unsigned b=0;b<4;++b)bytes[std::size_t(x)*4+b]=char((bits>>(8*b))&255u);
  }
  file.write(bytes.data(),bytes.size());
 }
 file.close();if(!file)throw std::runtime_error("Cannot write PFM: "+path.string());
}
const char* originName(prnrip::SourceProfileOrigin origin){
 switch(origin){
 case prnrip::SourceProfileOrigin::overrideProfile:return "override";
 case prnrip::SourceProfileOrigin::embedded:return "embedded";
 case prnrip::SourceProfileOrigin::assumedSrgb:return "assumed-srgb";
 }
 throw std::logic_error("Unknown profile origin");
}
}
static int runColorCommand(int argc,char** argv,bool makePrn){
 const auto* help=makePrn?prnUsage:usage;
 if(argc==2 && std::string_view(argv[1])=="--help"){std::cout<<help;return 0;}
 if(argc<5 || (argc-3)%2){std::cerr<<help;return 2;}
 try{
  prnrip::ColorSettings settings;bool printer=false;std::set<std::string_view> seen;
  prnrip::CmykRipJob job;
  std::optional<fs::path> modeFile;
  std::optional<fs::path> presetFile;
  std::optional<prnrip::LoadedCmykPreset> preset;
  std::optional<double> widthMm,heightMm;
  std::string_view intent="relative";
  for(int i=3;i<argc;i+=2){
   const std::string_view key(argv[i]),value(argv[i+1]);
   if(!seen.insert(key).second)throw std::invalid_argument("Repeated option");
   if(key=="--printer-icc"){settings.printerProfile=prnrip::readIccProfileFile(argv[i+1]);printer=true;}
   else if(key=="--source-icc")settings.sourceOverride=prnrip::readIccProfileFile(argv[i+1]);
   else if(key=="--assume-srgb")settings.missingSource=yesNo(value)?prnrip::MissingSourceProfile::assumeSrgb:prnrip::MissingSourceProfile::reject;
   else if(key=="--bpc")settings.blackPointCompensation=yesNo(value);
   else if(key=="--dpi-x")job.dpiX=dpi(value);
   else if(key=="--dpi-y")job.dpiY=dpi(value);
   else if(key=="--width-mm")widthMm=prnrip_cli::parseMillimeters(value);
   else if(key=="--height-mm")heightMm=prnrip_cli::parseMillimeters(value);
   else if(makePrn && key=="--output-order"){
    job.rasterMode=referenceModeForOrder(value);
   }
   else if(makePrn && key=="--mode-file"){
    modeFile=fs::path(argv[i+1]);job.rasterMode=prnrip::readRasterModeFile(*modeFile);
   }
   else if(makePrn && key=="--preset")presetFile=fs::path(argv[i+1]);
   else if(makePrn && (key=="--curve-c" || key=="--curve-m" || key=="--curve-y" || key=="--curve-k")){
    const auto index=std::string_view("cmyk").find(key.back());
    job.channels[index].curve=readToneCurveFile(argv[i+1]);
   }
   else if(key=="--intent"){
    intent=value;
    if(value=="relative")settings.intent=prnrip::RenderingIntent::relativeColorimetric;
    else if(value=="absolute")settings.intent=prnrip::RenderingIntent::absoluteColorimetric;
    else if(value=="perceptual")settings.intent=prnrip::RenderingIntent::perceptual;
    else if(value=="saturation")settings.intent=prnrip::RenderingIntent::saturation;
    else throw std::invalid_argument("Invalid rendering intent");
   }else throw std::invalid_argument("Unknown option: "+std::string(key));
  }
  if(modeFile && seen.count("--output-order"))
   throw std::invalid_argument("--mode-file and --output-order are mutually exclusive");
  if(presetFile){
   if(printer || modeFile || seen.count("--output-order"))
    throw std::invalid_argument("--preset conflicts with --printer-icc, --mode-file and --output-order");
   preset=prnrip::readCmykPresetFile(*presetFile);
   job.rasterMode=preset->rasterMode;settings.printerProfile=preset->outputProfile;printer=true;
  }
  if(!printer)throw std::invalid_argument(makePrn?"Provide --printer-icc or --preset":"--printer-icc is required");
  if(makePrn && (!job.dpiX || !job.dpiY))throw std::invalid_argument("Both DPI values are required");
  if(bool(job.dpiX)!=bool(job.dpiY))throw std::invalid_argument("Provide both DPI values");
  if(widthMm.has_value()!=heightMm.has_value())throw std::invalid_argument("Provide both --width-mm and --height-mm");
  if(widthMm){
   if(!job.dpiX)throw std::invalid_argument("Physical dimensions require both DPI values");
   job.physicalSize=prnrip::PhysicalSize{*widthMm,*heightMm};
  }
  // 模式只准备一次：加网、打包、预览解释和 manifest 均读取同一份只读快照。
  std::optional<prnrip::PreparedCmykMode> prepared;
  if(makePrn)prepared.emplace(job);
  const auto source=prnrip::readImage(argv[1],prnrip::ImageReadMode::rgbOnly);
  const auto target=job.dpiX?prnrip::resolveDeviceSize(source.pixels.size(),job.dpiX,job.dpiY,job.physicalSize)
                            :source.pixels.size();
  prnrip::ColorSeparator separator(source.metadata,settings);
  auto output=separator.convertBand(source.pixels,{0,0},source.pixels.size());
  // 几何在 ICC 输出的连续墨路域执行，不对 RGB8 或离散设备码做 resize。
  // 相同网格直接保留原平面，避免无意义地再分配四路整图。
  if(target!=source.pixels.size())output=prnrip::resampleContinuousInk(output,target);
  // 分色与设备码计算分离；同一份 raw 结果用于写 PRN 和预览，避免重复加网。
  prnrip::CmykRaster raster;
  if(makePrn)raster=prnrip::rasterizeCmykWithMode(output,*prepared);
  // 参数、输入和分色均成功后才独占输出目录；数值转换失败不会产生输出路径。
  OutputDirectory directory(argv[2]);
  if(makePrn){
   prnrip::writeCmykPrn(raster,*prepared,job.dpiX,job.dpiY,directory.path/"output.prn");
   for(std::size_t c=0;c<4;++c){
    cv::Mat preview;raster.planes[c].convertTo(preview,CV_8UC1,85);
    if(!cv::imwrite((directory.path/(std::string(prnrip::cmykChannelIds[c])+"-codes.png")).string(),preview))
     throw std::runtime_error("Cannot write raw-code preview");
   }
  }
  for(const auto& plane:output.planes){
   writePfm(directory.path/(plane.id+".pfm"),plane.samples);
   cv::Mat preview;plane.samples.convertTo(preview,CV_8UC1,255);
   if(!cv::imwrite((directory.path/(plane.id+".png")).string(),preview))throw std::runtime_error("Cannot write preview");
  }
  writeBytes(directory.path/"source.icc",separator.sourceProfile().bytes);
  writeBytes(directory.path/"printer.icc",settings.printerProfile.bytes);
  // 保存实际用于执行的模式快照；不要求消费者以后仍能访问原 JSON 路径。
  // 文件模式或方案新增此交付；原有纯手动作业保持原文件集合与内容。
  if(modeFile || preset)prnrip::writeRasterModeFile(prepared->mode(),directory.path/"raster-mode.json");
  if(preset){
   auto snapshot=preset->definition;snapshot.rasterMode="raster-mode.json";snapshot.outputIcc="printer.icc";
   writeText(directory.path/"preset.json",prnrip::serializeCmykPresetJson(snapshot));
  }
  std::ofstream manifest(directory.path/"manifest.json");
  manifest.imbue(std::locale::classic());
  manifest<<std::setprecision(std::numeric_limits<double>::max_digits10);
  manifest<<"{\n  \"schema\": 1,\n  \"width\": "<<output.fullSize.width<<",\n  \"height\": "<<output.fullSize.height
   <<",\n  \"origin\": [0,0],\n  \"channels\": [\"C\",\"M\",\"Y\",\"K\"],\n  \"units\": \"normalized-request-0..1\",\n  \"format\": \"PFM-float32-little-endian-bottom-up\",\n  \"source_origin\": \""
   <<originName(separator.sourceProfileOrigin())<<"\",\n  \"intent\": \""<<intent<<"\",\n  \"black_point_compensation\": "
   <<(settings.blackPointCompensation?"true":"false")<<",\n  \"lcms2_build_version\": \""<<PRNRIP_LCMS_VERSION<<"\",\n  \"source_icc_bytes\": "
   <<separator.sourceProfile().bytes.size()<<",\n  \"printer_icc_bytes\": "<<settings.printerProfile.bytes.size();
  manifest<<",\n  \"alpha_processing\": \""<<(source.metadata.alphaCompositedOnWhite?"source-encoded-white-composite":"none")<<"\"";
  manifest<<",\n  \"source_size\": ["<<source.pixels.cols<<','<<source.pixels.rows<<"],\n  \"source_dpi\": [";
  if(source.metadata.dpiX)manifest<<*source.metadata.dpiX;else manifest<<"null";
  manifest<<',';if(source.metadata.dpiY)manifest<<*source.metadata.dpiY;else manifest<<"null";
  manifest<<"],\n  \"requested_size_mm\": ";
  if(job.physicalSize)manifest<<'['<<job.physicalSize->widthMm<<','<<job.physicalSize->heightMm<<']';
  else manifest<<"null";
  manifest<<",\n  \"dpi\": ";
  if(job.dpiX)manifest<<'['<<job.dpiX<<','<<job.dpiY<<']';else manifest<<"null";
  manifest<<",\n  \"actual_size_mm\": ";
  if(job.dpiX)manifest<<'['<<target.width*25.4/job.dpiX<<','<<target.height*25.4/job.dpiY<<']';
  else manifest<<"null";
  const auto filter=[](int source,int target){return target<source?"area":target>source?"linear":"identity";};
  manifest<<",\n  \"resampling\": {\"space\": \"continuous-ink\", \"order\": \""
          <<(makePrn?"icc-resample-curves-halftone":"icc-resample")<<"\", \"x_filter\": \""
          <<filter(source.pixels.cols,target.width)<<"\", \"y_filter\": \""
          <<filter(source.pixels.rows,target.height)<<"\", \"axis_order\": \"x-then-y\","
            " \"coordinates\": \"full-image-pixel-centers\", \"linear_boundary\": \"clamp-edge\","
            " \"precision\": \"float32\", \"source_dpi_policy\": \"informational-only\"}";
  if(makePrn){
   const auto& plan=*prepared;
   manifest<<",\n  \"mode\": "<<nlohmann::json(plan.mode().id).dump()<<",\n  \"mode_revision\": "<<plan.mode().revision
    <<",\n  \"bpp\": "<<plan.mode().encoding.bitsPerSample
    <<",\n  \"halftone\": \"ordered8x8\",\n  \"screen_origin\": [0,0],\n  \"screen_phase\": \"shared-CMYK\",\n  \"prn_layout\": \"row-channel-MSB-4byte-aligned\",\n  \"output_ink_order\": [";
   for(std::size_t slot=0;slot<4;++slot){if(slot)manifest<<',';manifest<<'"'<<plan.outputInkOrder()[slot]<<'"';}
   manifest<<"],\n  \"source_index_by_output_slot\": [";
   for(std::size_t slot=0;slot<4;++slot){if(slot)manifest<<',';manifest<<plan.sourceIndexByOutputSlot()[slot];}
   manifest<<"],\n  \"output_slot_previews\": [";
   for(std::size_t slot=0;slot<4;++slot){if(slot)manifest<<',';manifest<<'"'<<plan.outputInkOrder()[slot]<<"-codes.png\"";}
   manifest<<"],\n  \"curves\": [";
   manifest<<std::setprecision(std::numeric_limits<float>::max_digits10);
   for(std::size_t c=0;c<4;++c){
    if(c)manifest<<',';manifest<<'[';
    for(std::size_t i=0;i<plan.logicalChannels()[c].curve.size();++i){
     const auto& point=plan.logicalChannels()[c].curve[i];if(i)manifest<<',';manifest<<'['<<point.input<<','<<point.output<<']';
    }
    manifest<<']';
   }
   const auto writeLevels=[&](const prnrip::DeviceLevels& levels){
    manifest<<'[';
    for(std::size_t i=0;i<levels.size();++i){if(i)manifest<<',';manifest<<'['<<levels[i].code<<','<<levels[i].response<<']';}
    manifest<<']';
   };
   manifest<<"],\n  \"effective_levels_by_ink\": {";
   for(std::size_t c=0;c<4;++c){
    if(c)manifest<<',';manifest<<'"'<<prnrip::cmykChannelIds[c]<<"\":";writeLevels(*plan.logicalChannels()[c].levels);
   }
   manifest<<"},\n  \"effective_levels\": ";
   // 旧字段仅在四路确实共用同一张表时保留；逐路实际配置始终以上面的按墨色字段为准。
   const auto& first=*plan.logicalChannels()[0].levels;
   const auto equal=[&](const auto& channel){const auto& v=*channel.levels;
    return first.size()==v.size() && std::equal(first.begin(),first.end(),v.begin(),[](const auto& a,const auto& b){return a.code==b.code && a.response==b.response;});};
   if(std::all_of(plan.logicalChannels().begin(),plan.logicalChannels().end(),equal))writeLevels(first);
   else manifest<<"null";
   manifest<<",\n  \"device_compatibility\": \"unverified\"";
   if(modeFile)manifest<<",\n  \"raster_mode_file\": \"raster-mode.json\",\n  \"mode_source\": {\"type\": \"json-file\", \"path\": "
                       <<nlohmann::json(modeFile->string()).dump()<<'}';
   if(preset)manifest<<",\n  \"raster_mode_file\": \"raster-mode.json\",\n  \"preset_file\": \"preset.json\",\n  \"preset_id\": "
                    <<nlohmann::json(preset->definition.id).dump()<<",\n  \"preset_revision\": "<<preset->definition.revision
                    <<",\n  \"preset_source\": "<<nlohmann::json({{"file",preset->sourcePath.generic_u8string()},
                        {"raster_mode",preset->rasterModePath.generic_u8string()},{"output_icc",preset->outputIccPath.generic_u8string()}}).dump();
  }
  manifest<<"\n}\n";
  manifest.close();if(!manifest)throw std::runtime_error("Cannot finish manifest");
  directory.complete=true;
  std::cout<<std::setprecision(10)<<output.fullSize.width<<" x "<<output.fullSize.height;
  if(job.dpiX)std::cout<<", "<<target.width*25.4/job.dpiX<<" x "<<target.height*25.4/job.dpiY<<" mm";
  std::cout<<(makePrn?", CMYK 2bpp reference PRN, source=":", continuous CMYK, source=")
           <<originName(separator.sourceProfileOrigin());
  if(makePrn){std::cout<<", output order=";for(const auto& ink:prepared->outputInkOrder())std::cout<<ink;}
  std::cout<<" -> "<<directory.path.string()<<'\n';
  return 0;
 }catch(const std::exception&e){std::cerr<<(makePrn?"PrnRip cmyk-prn: ":"PrnRip cmyk: ")<<e.what()<<'\n';return 1;}
}

int runCmykCommand(int argc,char** argv){return runColorCommand(argc,argv,false);}
int runCmykPrnCommand(int argc,char** argv){return runColorCommand(argc,argv,true);}
