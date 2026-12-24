#pragma once
#include "doom_update_package.h"
#include <filesystem>
#include <memory>

namespace doom_update {
std::filesystem::path installation();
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
void acceptRestart(const char* event, const char* version);
void presented();
}

