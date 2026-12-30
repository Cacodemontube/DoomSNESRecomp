#pragma once
#include "doom_update_package.h"
#include <filesystem>
#include <memory>

namespace doom_update {
std::filesystem::path installation();
// XBAND ships in public builds. Only an actual source or build folder needs
// a side-by-side installation, regardless of optional game features.
inline bool protectedFolder(const std::filesystem::path& root) {
    namespace fs = std::filesystem;
    return fs::exists(root/L"CMakeCache.txt") || fs::exists(root/L"build.ninja") ||
           fs::exists(root/L"CMakeFiles") || fs::exists(root/L".git") ||
           fs::exists(root/L"CMakeLists.txt");
}
bool protectDevelopmentBuild();
const char* currentVersion();
bool simulated();

// The launcher keeps a handoff alive until it has accepted the helper's
// preflight. Exiting early without commit never authorizes a file change.
struct Handoff {
    virtual ~Handoff() = default;
    virtual bool commit() = 0;
};
std::unique_ptr<Handoff> prepare(const Release& release, const Bytes& archive);
int installerMain(int argc, char** argv);
// True when the V1.0 compatibility handoff already started the real launcher.
bool acceptRestart(const char* event, const char* version);
void presented();
}

