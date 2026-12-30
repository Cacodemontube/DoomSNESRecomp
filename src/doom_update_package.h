#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace doom_update {
using Bytes = std::vector<uint8_t>;
inline constexpr size_t max_download = 96 * 1024 * 1024;
inline constexpr size_t max_metadata = 1024 * 1024;
inline constexpr char app[] = "DoomSNESRecomp.exe";
inline constexpr char repo[] = "/repos/Cacodemontube/DoomSNESRecomp";
inline constexpr const char *platform = sizeof(void*) == 8 ? "Windows-x64" : "Windows-x86";

struct Release {
    std::string version;  // Numeric, without the Git tag's v prefix.
    std::string sha256;
    size_t size = 0;
    std::string stem() const;
    std::string downloadPath() const;
};
struct File {
    std::string name;
    Bytes data;
};

bool newer(const std::string& offered, const std::string& installed);
std::string hash(const Bytes& data);
Release latest(const std::string& metadata, const std::string& installed);
std::vector<File> unpack(const Release& release, const Bytes& archive);

// V1.0 hands the new application an extracted directory, not the ZIP.
// Only names from its checked release inventory may be read.
inline constexpr char inventory[] = "BUILD_INFO.json";
using ReadFileData = std::function<Bytes(const std::string&, size_t)>;
std::vector<File> readInstalledRelease(const Release& release, Bytes catalog,
                                       const ReadFileData& readFile);
}
