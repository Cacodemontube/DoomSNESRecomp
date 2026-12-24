#pragma once
#include "doom_update_package.h"
#include <atomic>

namespace doom_update {
Release checkGitHub(const std::string& installed);
Bytes downloadGitHub(const Release& release, std::atomic<int>& percent);
}
