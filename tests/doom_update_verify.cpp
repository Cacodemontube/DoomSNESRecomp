// Read-only driver. It never writes an archive member or starts a process.
#include "doom_update_package.h"
#include "doom_update_install.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--folder-policy") {
        std::cout << (doom_update::protectedFolder(argv[2]) ? "separate" : "in-place") << '\n';
        return 0;
    }
    if (argc != 4) return 2;
    std::ifstream feed(argv[1],std::ios::binary);
    std::ifstream zip(argv[3],std::ios::binary);
    if (!feed || !zip) return 2;
    try {
        const std::string json{std::istreambuf_iterator<char>(feed),{}};
        const auto release = doom_update::latest(json,argv[2]);
        if (release.version.empty()) {
            std::cout << "current\n";
            return 0;
        }
        const doom_update::Bytes bytes{std::istreambuf_iterator<char>(zip),{}};
        auto files = doom_update::unpack(release,bytes);
        if (files.empty() || files.back().name != doom_update::app) return 4;
        std::cout << release.version << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 3;
    }
}

