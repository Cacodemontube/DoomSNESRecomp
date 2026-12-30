#include "doom_update.h"
#include "doom_update_install.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#if !defined(DOOM_UPDATE_DEMO_START) && !defined(DOOM_UPDATE_DEMO_FINISH)
#include "doom_update_http.h"
#endif

namespace doom_update {
namespace fs = std::filesystem;
using std::string;

const char* currentVersion() {
#if defined(DOOM_UPDATE_DEMO_FINISH)
    return "0.05";
#elif defined(DOOM_UPDATE_DEMO_START)
    return "0.04";
#else
    return DOOM_UPDATE_VERSION;
#endif
}
bool simulated() {
#if defined(DOOM_UPDATE_DEMO_START) || defined(DOOM_UPDATE_DEMO_FINISH)
    return true;
#else
    return false;
#endif
}

namespace {
struct State {
    std::mutex mutex;
    DoomUpdateStatus status{};
    std::atomic<int> progress{0};
    Release release;
    std::unique_ptr<Handoff> handoff;
    bool checked = false;
    State() {
        std::snprintf(status.installed,sizeof(status.installed),"%s",currentVersion());
        status.demo = simulated();
    }
};
// Checking for a new version must never make the player wait on exit.
// The immutable HTTP client and thread state live for the process lifetime.
static State& state() {
    static State* instance = new State;
    return *instance;
}
static void fail(State& s, const char* message) {
    std::snprintf(s.status.error,sizeof(s.status.error),"%s",message);
    s.status.phase = DOOM_UPDATE_ERROR;
}
template<class F> void background(State& s, F work) {
    try {
        std::thread([&s,work=std::move(work)]() {
            try { work(s); }
            catch (const std::exception& e) {
                std::lock_guard<std::mutex> guard(s.mutex);
                fail(s,e.what());
            }
        }).detach();
    } catch (const std::exception& e) { fail(s,e.what()); }
}

#ifdef DOOM_UPDATE_DEMO_START
static fs::path fixture() {
    return installation()/L"UpdateDemo"/L"DoomSNESRecomp-v0.05-Windows-x64.zip";
}
#endif

static Release check() {
#ifdef DOOM_UPDATE_DEMO_START
    // Exercise the real metadata parser without permitting an editable feed,
    // a user-supplied digest, or any internet access in the simulation.
    const auto path = fixture();
    if (!fs::is_regular_file(path) || fs::file_size(path) > max_download)
        throw std::runtime_error("Extract the entire demo ZIP, including the UpdateDemo folder.");
    Release r{"0.05",DOOM_UPDATE_DEMO_SHA256,size_t(fs::file_size(path))};
    const string json = "{\"tag_name\":\"v0.05\",\"draft\":false,\"prerelease\":false,\"assets\":["
        "{\"name\":\""+r.stem()+".zip\",\"state\":\"uploaded\",\"size\":"+std::to_string(r.size)+
        ",\"digest\":\"sha256:"+r.sha256+"\",\"browser_download_url\":\"https://github.com"+
        r.downloadPath()+"\"}]}";
    return latest(json,currentVersion());
#elif defined(DOOM_UPDATE_DEMO_FINISH)
    return {};
#else
    return checkGitHub(currentVersion());
#endif
}

static Bytes download(const Release& release, std::atomic<int>& progress) {
#ifdef DOOM_UPDATE_DEMO_START
    std::ifstream file(fixture(),std::ios::binary);
    Bytes data(release.size);
    if (!file.read(reinterpret_cast<char*>(data.data()),data.size()) || file.peek()!=EOF)
        throw std::runtime_error("The local simulation package was changed or removed.");
    progress.store(100);
    return data;
#elif defined(DOOM_UPDATE_DEMO_FINISH)
    (void)release; (void)progress;
    throw std::runtime_error("The offline simulation has already finished.");
#else
    return downloadGitHub(release,progress);
#endif
}
static void forceLauncher(int* argc,char** argv) {
    static char arg[] = "--launcher";
    // Only private invocations that already have enough argument slots.
    argv[1] = arg;
    argv[2] = nullptr;
    *argc = 2;
}
} // namespace
} // namespace doom_update

using namespace doom_update;

int DoomUpdateEntry(int* argc,char** argv) {
    if (*argc < 2) return -1;
    if (!std::strcmp(argv[1],"--apply-release")) return installerMain(*argc,argv);
    if (!std::strcmp(argv[1],"--confirm-release")) {
        try {
            if (*argc != 4) return 2;
            if (acceptRestart(argv[2],argv[3])) return 0;
            auto& s = state();
            s.status.phase = DOOM_UPDATE_INSTALLED;
            s.checked = true;
        } catch (...) { return 2; }
        forceLauncher(argc,argv);
    } else if (!std::strcmp(argv[1],"--restore-launcher")) {
        state().checked = true;
        forceLauncher(argc,argv);
    }
    return -1;
}
void DoomUpdatePresented(void) { presented(); }

void DoomUpdateCheck(int manual) {
#ifdef DOOM_UPDATE_DEMO_FINISH
    // The restart confirmation is the final automatic message of the demo.
    if (!manual) return;
#endif
    if (std::getenv("DOOM_XBAND_LOCAL_ROLE") || std::getenv("DOOM_XBAND_UDP_ROLE")) return;
    if (!manual && !simulated() && (std::getenv("LNG_SCRIPT") || std::getenv("LNG_TEST_HIDDEN") ||
                                    std::getenv("RNET_TEST_NO_ACCOUNT"))) return;
    auto& s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    if (s.checked && !manual) return;
    if (s.status.phase == DOOM_UPDATE_CHECKING || s.status.phase == DOOM_UPDATE_AVAILABLE) {
        if (manual) s.status.manual = 1;
        return;
    }
    if (s.status.phase != DOOM_UPDATE_IDLE && s.status.phase != DOOM_UPDATE_CURRENT &&
        s.status.phase != DOOM_UPDATE_ERROR) return;
    s.checked = true;
    s.status.manual = manual || simulated();
    s.status.phase = DOOM_UPDATE_CHECKING;
    s.status.error[0] = 0;
    s.progress.store(0);
    background(s,[](State& s) {
        auto release = check();
        const bool protect = !release.version.empty() && protectDevelopmentBuild();
        if (protect) {
            const auto installed = installation()/L"releases"/release.stem();
            std::ifstream file(installed/L"VERSION");
            string version;
            if (file >> version && version == release.version && fs::is_regular_file(installed/app)) {
                std::lock_guard<std::mutex> guard(s.mutex);
                s.status.phase = s.status.manual ? DOOM_UPDATE_CURRENT : DOOM_UPDATE_IDLE;
                s.status.separate = 1;
                std::snprintf(s.status.offered,sizeof(s.status.offered),"%s",version.c_str());
                return;
            }
        }
        std::lock_guard<std::mutex> guard(s.mutex);
        s.release = std::move(release);
        s.status.separate = protect;
        s.status.bytes = static_cast<unsigned long>(s.release.size);
        std::snprintf(s.status.offered,sizeof(s.status.offered),"%s",s.release.version.c_str());
        s.status.phase = s.release.version.empty() ? DOOM_UPDATE_CURRENT : DOOM_UPDATE_AVAILABLE;
    });
}

DoomUpdateStatus DoomUpdatePoll(void) {
    auto& s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    auto status = s.status;
    status.percent = s.progress.load();
    return status;
}
void DoomUpdateDismiss(void) {
    auto& s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    if (s.status.phase == DOOM_UPDATE_AVAILABLE || s.status.phase == DOOM_UPDATE_CURRENT ||
        s.status.phase == DOOM_UPDATE_ERROR || s.status.phase == DOOM_UPDATE_INSTALLED)
        s.status.phase = DOOM_UPDATE_IDLE;
    s.status.manual = 0;
}
void DoomUpdateInstall(void) {
    auto& s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    if (s.status.phase != DOOM_UPDATE_AVAILABLE) return;
    s.status.phase = DOOM_UPDATE_DOWNLOADING;
    s.status.manual = 1;
    background(s,[](State& s) {
        auto data = download(s.release,s.progress);
        {
            std::lock_guard<std::mutex> guard(s.mutex);
            s.status.phase = DOOM_UPDATE_VERIFYING;
        }
        auto channel = prepare(s.release,data);
        std::lock_guard<std::mutex> guard(s.mutex);
        s.handoff = std::move(channel);
        s.status.phase = DOOM_UPDATE_READY;
    });
}
int DoomUpdateCommit(void) {
    auto& s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    if (s.status.phase != DOOM_UPDATE_READY) return 0;
    if (!s.handoff || !s.handoff->commit()) {
        fail(s,"The update helper stopped. Your previous version is unchanged.");
        return 0;
    }
    s.status.phase = DOOM_UPDATE_RESTARTING;
    return 1;
}

