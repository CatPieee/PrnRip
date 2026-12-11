#include "prnrip/color/ProfileReader.h"
#include <fstream>
#include <stdexcept>

prnrip::IccProfileData prnrip::readIccProfileFile(const std::filesystem::path& path)
{
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input)throw std::runtime_error("Cannot open ICC: "+path.string());
    const auto size=input.tellg();
    if(size<128 || size>64*1024*1024)throw std::invalid_argument("ICC size must be 128 bytes..64 MiB");
    IccProfileData profile;profile.bytes.resize(static_cast<std::size_t>(size));
    input.seekg(0);
    if(!input.read(reinterpret_cast<char*>(profile.bytes.data()),size))throw std::runtime_error("Incomplete ICC file");
    return profile;
}
