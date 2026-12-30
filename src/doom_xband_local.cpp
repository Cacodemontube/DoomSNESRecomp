#include "doom_xband_local.h"
#include "doom_xband_settings.h"
#include "doom_xband_runtime.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <wincrypt.h>
#else
#include "host_paths.h"
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif
#include "desktop/sdl_compat.h"
#include <filesystem>
#include <fstream>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <cwctype>
#include <map>
#include <vector>
namespace fs=std::filesystem;
#ifdef _WIN32
static HANDLE profile_mutex;
static HANDLE local_games[2];
static fs::path Executable() {
    wchar_t name[32768];DWORD n=GetModuleFileNameW(nullptr,name,32768);
    if(!n || n==32768)throw std::runtime_error("Cannot resolve executable folder");
    return fs::path(name);
}
static std::wstring ProfileKey(const fs::path &path) {
    std::wstring key=fs::weakly_canonical(path).wstring();
    for(auto &c:key)c=(c==L'\\' || c==L'/')?L'_':(wchar_t)std::towlower(c);
    return L"Local\\DoomXbandProfile-"+key;
}
#else
static pid_t local_games[2];
static fs::path Executable() {
    char name[4096];
    if(!snesrecomp_exe_path(name,sizeof(name)))throw std::runtime_error("Cannot resolve executable folder");
    return fs::absolute(name);
}

// Keep a lock on the profile directory itself. A process exit always releases
// it, including when a user closes one of the two game windows unexpectedly.
class ProfileLock {
    int fd=-1;
public:
    bool acquire(const fs::path &dir) {
        fd=open(dir.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
        if(fd<0)return false;
        if(!flock(fd,LOCK_EX|LOCK_NB))return true;
        release();
        return false;
    }
    void release() {
        if(fd>=0){close(fd);fd=-1;}
    }
    ~ProfileLock(){release();}
};
static ProfileLock current_profile;
#endif
static fs::path Base(){return Executable().parent_path();}
static void CheckDestination(const fs::path &base,const fs::path &dest) {
    auto rel=fs::weakly_canonical(dest).lexically_relative(fs::weakly_canonical(base));
    if(rel.empty() || rel.is_absolute() || *rel.begin()=="..")
        throw std::runtime_error("Local multiplayer folder points outside this package");
}
static void CopyStatic(const fs::path &base,const fs::path &source,const fs::path &dest) {
    CheckDestination(base,dest);fs::create_directories(dest.parent_path());
    if(fs::exists(dest) && fs::file_size(source)==fs::file_size(dest) &&
       fs::last_write_time(source)==fs::last_write_time(dest))return;
    fs::copy_file(source,dest,fs::copy_options::overwrite_existing);
    fs::last_write_time(dest,fs::last_write_time(source));
}
static unsigned FreePort() {
#ifdef _WIN32
    WSADATA ws;if(WSAStartup(MAKEWORD(2,2),&ws))throw std::runtime_error("Network startup failed");
    SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);sockaddr_in addr={};
    addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int len=sizeof(addr);unsigned port=0;
    if(s!=INVALID_SOCKET && !bind(s,(sockaddr*)&addr,sizeof(addr)) && !getsockname(s,(sockaddr*)&addr,&len))port=ntohs(addr.sin_port);
    if(s!=INVALID_SOCKET)closesocket(s);WSACleanup();
#else
    int s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    sockaddr_in addr={};
    addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    socklen_t len=sizeof(addr);
    unsigned port=0;
    if(s>=0) {
        if(!bind(s,(sockaddr*)&addr,len) && !getsockname(s,(sockaddr*)&addr,&len))port=ntohs(addr.sin_port);
        close(s);
    }
#endif
    if(!port)throw std::runtime_error("Cannot select a local UDP test port");
    return port;
}
int DoomXbandLocalPairRunning(void) {
#ifdef _WIN32
    bool running=false;
    for (HANDLE &game : local_games) {
        if (!game) continue;
        if (WaitForSingleObject(game,0)==WAIT_TIMEOUT) running=true;
        else {CloseHandle(game);game=nullptr;}
    }
#else
    bool running=false;
    for(pid_t &game:local_games)if(game>0) {
        int status;
        pid_t rc=waitpid(game,&status,WNOHANG);
        if(rc==0 || (rc<0 && errno==EINTR))running=true;
        else game=0;
    }
#endif
    if (running) return 1;
    // Also cover a pair opened from a shortcut or a reopened parent.
    static Uint64 next_check;
    static bool other_pair;
    const Uint64 now=SDL_GetTicks();
    if (now>=next_check) {
        next_check=now+350;
        other_pair=false;
        try {
#ifdef _WIN32
            for (const auto *role : {L"host",L"guest"}) {
                const auto key=ProfileKey(Base()/L"local-native-test"/role);
                if (HANDLE lock=OpenMutexW(SYNCHRONIZE,FALSE,key.c_str())) {
                    CloseHandle(lock); other_pair=true; break;
                }
            }
#else
            for(const auto *role:{"host","guest"}) {
                const auto dir=Base()/"local-native-test"/role;
                ProfileLock probe;
                if(fs::is_directory(dir) && !probe.acquire(dir)){other_pair=true;break;}
            }
#endif
        } catch (...) { /* Existence check only, no profile writes. */ }
    }
    return other_pair;
}
extern "C" int DoomXbandPregameActive(void);
extern "C" int DoomXbandOnlineActive(void);
int DoomXbandHoldLauncherMusic(int in_session) {
    if (std::getenv("DOOM_XBAND_LOCAL_ROLE") || DoomXbandLocalPairRunning()) return 1;
    return in_session && (DoomXbandRuntimeMultiplayer() || DoomXbandPregameActive() || DoomXbandOnlineActive());
}
int DoomXbandLaunchTwo(const char *rom,int wait_in_lobby,char *error,size_t capacity) {
    if(std::getenv("DOOM_XBAND_UDP_ROLE") || std::getenv("DOOM_XBAND_LOCAL_ROLE")) {
        std::snprintf(error,capacity,"Open a new pair from the main launcher after closing both local game windows.");
        return 0;
    }
    if (DoomXbandLocalPairRunning()) {
        std::snprintf(error,capacity,"Close both local game windows before starting another pair.");
        return 0;
    }
#ifdef _WIN32
    std::vector<PROCESS_INFORMATION> children;
    children.reserve(2);
#else
    pid_t children[2]={};
#endif
    try {
        fs::path base=Base(),sessions=base/L"local-native-test";
        DoomXbandSettings options={};
        if(!DoomXbandSettingsRead(DOOM_XBAND_SETTINGS_FILE,&options))throw std::runtime_error("Cannot read multiplayer preferences");
        char local_settings[DOOM_XBAND_SETTINGS_SIZE];
        if(!DoomXbandSettingsFormat(local_settings,&options))
            throw std::runtime_error("Cannot prepare local multiplayer settings");
        CheckDestination(base,sessions);
        fs::path selected;
        if(rom && *rom)selected=fs::u8path(rom);
        else {std::ifstream f(base/L"rom.cfg");std::string line;std::getline(f,line);if(!line.empty() && line.back()=='\r')line.pop_back();selected=fs::u8path(line);}
        if(selected.empty() || !fs::is_regular_file(selected))throw std::runtime_error("Select your Doom (USA).sfc ROM in the launcher first");
        selected=fs::absolute(selected);
        unsigned port=FreePort();
#ifdef _WIN32
        BYTE secret[40];HCRYPTPROV provider=0;
        if(!CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))
            throw std::runtime_error("Cannot create secure session credentials");
        BOOL generated=CryptGenRandom(provider,sizeof(secret),secret);CryptReleaseContext(provider,0);
        if(!generated)throw std::runtime_error("Cannot create secure session credentials");
        auto hex=[](const BYTE *data,size_t size){std::wstring out;for(size_t n=0;n<size;n++){out+=L"0123456789abcdef"[data[n]>>4];out+=L"0123456789abcdef"[data[n]&15];}return out;};
        std::wstring key=hex(secret,32),id=hex(secret+32,8);SecureZeroMemory(secret,sizeof(secret));
        if(id==L"0000000000000000")throw std::runtime_error("Please retry session creation");
#else
        unsigned char secret[40];
        if(!std::ifstream("/dev/urandom",std::ios::binary).read(reinterpret_cast<char *>(secret),sizeof(secret)))
            throw std::runtime_error("Cannot create secure session credentials");
        auto hex=[](const unsigned char *data,size_t size) {
            std::string out;
            for(size_t n=0;n<size;n++) {
                out+="0123456789abcdef"[data[n]>>4];out+="0123456789abcdef"[data[n]&15];
            }
            return out;
        };
        const std::string key=hex(secret,32),id=hex(secret+32,8);
        if(id=="0000000000000000")throw std::runtime_error("Please retry session creation");
        fs::create_directories(sessions);
        ProfileLock opening;
        if(!opening.acquire(sessions))throw std::runtime_error("Another pair is already starting");
#endif
        fs::path profiles[2]={sessions/"host",sessions/"guest"};
        /* Check both locks before refreshing any files. Never open a second
         * process on the same mutable config/report/save directory. */
        for(const auto &dir:profiles) {
            CheckDestination(base,dir);
#ifdef _WIN32
            std::wstring key=ProfileKey(dir);
            HANDLE lock=OpenMutexW(SYNCHRONIZE,FALSE,key.c_str());
            if(lock){CloseHandle(lock);throw std::runtime_error("Close both existing local game windows before opening a new pair");}
#else
            ProfileLock probe;
            if(fs::exists(dir) && !probe.acquire(dir))
                throw std::runtime_error("Close both existing local game windows before opening a new pair");
#endif
        }
        for(unsigned i=0;i<2;i++) {
            const fs::path &dir=profiles[i];CheckDestination(base,dir);fs::create_directories(dir);
            for(const auto *folder:{"assets","mods"}) {
                for(const auto &entry:fs::recursive_directory_iterator(base/folder)) {
                    if(!entry.is_regular_file() || entry.is_symlink())continue;
                    if(entry.path().filename().u8string().find("state.toml")==0 || entry.path().extension()==".sav" || entry.path().extension()==".srm")continue;
                    auto relative=entry.path().lexically_relative(base);
                    CopyStatic(base,entry.path(),dir/relative);
                }
            }
            CheckDestination(base,dir/"config.ini");
            if(!fs::exists(dir/"config.ini")) {
                std::ofstream f(dir/"config.ini");
                f<<"[General]\nAutosave = 0\nDisableFrameDelay = 0\nRunAhead = 0\n[Graphics]\nRenderer = auto\nWindowScale = 2\nFullscreen = 0\nNewRenderer = 1\nNoSpriteLimits = 1\nVSync = 1\n[Sound]\nEnableAudio = 1\n[Controller]\nSourceP1 = 1\nSourceP2 = 0\n[GamepadMap]\nEnableGamepad1 = false\nEnableGamepad2 = false\n";
                if(!f)throw std::runtime_error("Cannot create local multiplayer configuration");
            }
            if(fs::is_regular_file(base/"keybinds.ini") && !fs::exists(dir/"keybinds.ini"))
                CopyStatic(base,base/"keybinds.ini",dir/"keybinds.ini");
            /* Refresh both seats on every launch. The parent just committed
             * the current Mods selection, and a previous pair may be stale. */
            const fs::path state="mods/preloaded/state.toml";
            CheckDestination(base,dir/state);
            if(fs::is_regular_file(base/state))
                fs::copy_file(base/state,dir/state,fs::copy_options::overwrite_existing);
            else if(fs::exists(dir/state)) {
                std::ofstream defaults(dir/state);
                defaults<<"format_version = 1\n";
                defaults.close();
                if(!defaults)throw std::runtime_error("Cannot initialize the local multiplayer mods");
            }
            /* Each new pair uses the options selected in the main launcher.
             * Child files otherwise retain old animation settings forever. */
            CheckDestination(base,dir/DOOM_XBAND_SETTINGS_FILE);
            std::ofstream settings(dir/DOOM_XBAND_SETTINGS_FILE);
            settings<<local_settings;
            settings.close();
            if(!settings)throw std::runtime_error("Cannot save the local game window's preferences");
            CheckDestination(base,dir/"boot.txt");
            std::ofstream boot(dir/"boot.txt");
            boot<<"wait 400\npress start 1\nwait 150\npress start 1\nwait 150\npress a 1\nwait 150\npress a 1\n";
            if(!boot)throw std::runtime_error("Cannot create automatic first-map startup");
        }
        // Construct each child's environment directly: no session secrets or
        // role changes are installed in the launcher's process environment.
#ifdef _WIN32
        struct Less {bool operator()(const std::wstring &a,const std::wstring &b)const{return _wcsicmp(a.c_str(),b.c_str())<0;}};
        std::map<std::wstring,std::wstring,Less> inherited;
        LPWCH environment=GetEnvironmentStringsW();if(!environment)throw std::runtime_error("Cannot read process environment");
        for(const wchar_t *p=environment;*p;p+=wcslen(p)+1) {
            std::wstring entry=p;auto at=entry.find(L'=',1);if(at==std::wstring::npos)continue;
            std::wstring name=entry.substr(0,at);
            if(!_wcsnicmp(name.c_str(),L"DOOM_XBAND_",11) &&
               _wcsicmp(name.c_str(),L"DOOM_XBAND_NO_UI") &&
               _wcsicmp(name.c_str(),L"DOOM_XBAND_LEGACY_LAUNCHER_VOTE") &&
               _wcsicmp(name.c_str(),L"DOOM_XBAND_TEST_VOTE_LEVEL"))continue;
            inherited[name]=entry.substr(at+1);
        }
        FreeEnvironmentStringsW(environment);
        auto quote=[](const std::wstring &arg) {
            std::wstring result=L"\"";unsigned slashes=0;
            for(wchar_t c:arg){if(c==L'\\'){slashes++;continue;}result.append(c==L'\"'?slashes*2+1:slashes,L'\\');result+=c;slashes=0;}
            result.append(slashes*2,L'\\');return result+L"\"";
        };
        for(unsigned i=0;i<2;i++) {
            auto values=inherited;
            if(wait_in_lobby)values[L"DOOM_XBAND_WAIT_IN_LOBBY"]=L"1";
            values[L"DOOM_XBAND_ENGINE_PROBE"]=L"1";values[L"DOOM_XBAND_FIXED_PROBE"]=L"1";
            values[L"DOOM_XBAND_MODE"]=options.cooperative?L"coop":L"deathmatch";
            values[L"DOOM_XBAND_PROBE_START"]=L"1";values[L"DOOM_XBAND_PROBE_RETURN_FIRE"]=L"0";
            values[L"DOOM_XBAND_UDP_ROLE"]=i?L"guest":L"host";
            values[L"DOOM_XBAND_UDP_BIND"]=L"127.0.0.1:"+std::to_wstring(i?0:port);
            values[L"DOOM_XBAND_UDP_PEER"]=i?L"127.0.0.1:"+std::to_wstring(port):L"";
            values[L"DOOM_XBAND_UDP_ID"]=id;values[L"DOOM_XBAND_UDP_KEY"]=key;
            std::vector<wchar_t> block;
            for(const auto &v:values){auto line=v.first+L"="+v.second;block.insert(block.end(),line.begin(),line.end());block.push_back(0);}block.push_back(0);
            auto exe=Executable();
            std::wstring command=quote(exe.wstring())+L" --xband-profile "+quote(profiles[i].wstring())+
                L" --config "+quote((profiles[i]/L"config.ini").wstring())+L" --rom "+quote(selected.wstring());
            const char *no_ui=std::getenv("DOOM_XBAND_NO_UI");
            if(no_ui && !std::strcmp(no_ui,"1"))command+=L" --no-launcher --script "+quote((profiles[i]/L"boot.txt").wstring());
            else command+=L" --launcher --xband-local-role "+std::wstring(i?L"guest":L"host")+L" --xband-test-port "+std::to_wstring(port);
            STARTUPINFOW si={};si.cb=sizeof(si);PROCESS_INFORMATION pi={};
            if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_UNICODE_ENVIRONMENT|CREATE_SUSPENDED,block.data(),profiles[i].c_str(),&si,&pi))
                throw std::runtime_error("Close both local game windows and try again.");
            children.push_back(pi);
        }
        for(auto &child:children)if(ResumeThread(child.hThread)==(DWORD)-1)throw std::runtime_error("Cannot resume both local windows");
        for (size_t i=0;i<children.size();++i) {
            CloseHandle(children[i].hThread);
            local_games[i]=children[i].hProcess;
        }
        children.clear();
#else
        std::map<std::string,std::string> inherited;
        for(char **item=environ;item && *item;++item) {
            std::string line=*item;
            auto at=line.find('=');
            if(at==std::string::npos)continue;
            const auto name=line.substr(0,at);
            if(name.compare(0,11,"DOOM_XBAND_")==0 && name!="DOOM_XBAND_NO_UI" &&
               name!="DOOM_XBAND_LEGACY_LAUNCHER_VOTE" && name!="DOOM_XBAND_TEST_VOTE_LEVEL")continue;
            inherited[name]=line.substr(at+1);
        }
        if(wait_in_lobby)inherited["DOOM_XBAND_WAIT_IN_LOBBY"]="1";
        inherited["DOOM_XBAND_ENGINE_PROBE"]="1";inherited["DOOM_XBAND_FIXED_PROBE"]="1";
        inherited["DOOM_XBAND_MODE"]=options.cooperative?"coop":"deathmatch";
        inherited["DOOM_XBAND_PROBE_START"]="1";inherited["DOOM_XBAND_PROBE_RETURN_FIRE"]="0";
        inherited["DOOM_XBAND_UDP_ID"]=id;inherited["DOOM_XBAND_UDP_KEY"]=key;
        auto arguments=[](std::vector<std::string> &list) {
            std::vector<char *> result;
            for(auto &arg:list)result.push_back(arg.data());
            result.push_back(nullptr);
            return result;
        };
        const auto exe=Executable();
        const auto endpoint="127.0.0.1:"+std::to_string(port);
        for(unsigned i=0;i<2;++i) {
            const char *role=i?"guest":"host";
            inherited["DOOM_XBAND_UDP_ROLE"]=role;
            inherited["DOOM_XBAND_UDP_BIND"]=i?"127.0.0.1:0":endpoint;
            inherited["DOOM_XBAND_UDP_PEER"]=i?endpoint:"";
            std::vector<std::string> block;
            for(const auto &item:inherited)block.push_back(item.first+"="+item.second);
            std::vector<std::string> args={exe.string(),"--xband-profile",profiles[i].string(),
                "--config",(profiles[i]/"config.ini").string(),"--rom",selected.string()};
            const char *no_ui=std::getenv("DOOM_XBAND_NO_UI");
            if(no_ui && !std::strcmp(no_ui,"1"))
                args.insert(args.end(),{"--no-launcher","--script",(profiles[i]/"boot.txt").string()});
            else args.insert(args.end(),{"--launcher","--xband-local-role",role,"--xband-test-port",std::to_string(port)});
            auto argv=arguments(args),envp=arguments(block);
            pid_t pid=0;
            if(posix_spawn(&pid,exe.c_str(),nullptr,nullptr,argv.data(),envp.data()))
                throw std::runtime_error("Cannot start a local game window");
            children[i]=pid;
        }
        for(unsigned i=0;i<2;++i)local_games[i]=children[i];
#endif
        return 1;
    }catch(const std::exception &e){
#ifdef _WIN32
        for(auto &child:children){TerminateProcess(child.hProcess,1);CloseHandle(child.hThread);CloseHandle(child.hProcess);}
#else
        for(pid_t child:children)if(child>0) {
            kill(child,SIGTERM);
            while(waitpid(child,nullptr,0)<0 && errno==EINTR){}
        }
#endif
        std::snprintf(error,capacity,"%s",e.what());return 0;
    }
}
static bool returning_to_launcher;
int DoomXbandReturningToLauncher(void) {return returning_to_launcher;}
void DoomXbandMarkLobbyReturn(void) {returning_to_launcher=true;}
int DoomXbandLocalConfigure(int *argc,char **argv) {
    bool pair=false;const char *rom=nullptr,*profile=nullptr;
    for(int i=1;i<*argc;i++) {
        if(!std::strcmp(argv[i],"--rom") && i+1<*argc)rom=argv[i+1];
        if(!std::strcmp(argv[i],"--xband-return")) {
            returning_to_launcher=true;
            for(int j=i;j<*argc;j++)argv[j]=argv[j+1];
            --*argc;--i;continue;
        }
        if(!std::strcmp(argv[i],"--xband-two-windows"))pair=true;
        if(!std::strcmp(argv[i],"--xband-profile")) {
            if(i+1>=*argc)return -1;profile=argv[i+1];
            for(int j=i;j+2<=*argc;j++)argv[j]=argv[j+2];*argc-=2;i--;continue;
        }
        if(!std::strcmp(argv[i],"--xband-local-role") || !std::strcmp(argv[i],"--xband-test-port")) {
            bool role=!std::strcmp(argv[i],"--xband-local-role");
            if(i+1>=*argc)return -1;
            const char *value=argv[i+1];
            if(role && std::strcmp(value,"host") && std::strcmp(value,"guest"))return -1;
#ifdef _WIN32
            if(_putenv_s(role?"DOOM_XBAND_LOCAL_ROLE":"DOOM_XBAND_TEST_PORT",value))return -1;
#else
            if(setenv(role?"DOOM_XBAND_LOCAL_ROLE":"DOOM_XBAND_TEST_PORT",value,1))return -1;
#endif
            for(int j=i;j+2<=*argc;j++)argv[j]=argv[j+2];*argc-=2;i--;
        }
    }
    if(pair){char error[512];if(DoomXbandLaunchTwo(rom,0,error,sizeof(error)))return 1;
        if(!getenv("DOOM_XBAND_NO_UI"))SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Local multiplayer",error,nullptr);
        std::fprintf(stderr,"Local multiplayer: %s\n",error);return -1;}
#ifndef _WIN32
    if(!profile || !*profile)return 0;
#endif
    try {
        fs::path directory=Base();
        if(profile && *profile) {
            directory=fs::absolute(fs::path(profile));CheckDestination(Base(),directory);
            const char *config=nullptr;
            for(int i=1;i+1<*argc;i++)if(!std::strcmp(argv[i],"--config"))config=argv[i+1];
            if(!fs::is_directory(directory) || !config ||
               fs::weakly_canonical(fs::path(config)).parent_path()!=fs::weakly_canonical(directory))
                throw std::runtime_error("An isolated XBAND profile requires an existing directory and --config in that directory");
#ifndef _WIN32
            if(!current_profile.acquire(directory))throw std::runtime_error("This local profile is already open");
#endif
            fs::current_path(directory);
        }
#ifdef _WIN32
        std::wstring key=ProfileKey(directory);
        profile_mutex=CreateMutexW(nullptr,FALSE,key.c_str());
        if(!profile_mutex || GetLastError()==ERROR_ALREADY_EXISTS) {
            if(!getenv("DOOM_XBAND_NO_UI"))SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,"Doom - XBAND Multiplayer",
                "This copy is already open. Use Play XBAND two windows.cmd for isolated host and guest windows.",nullptr);
            DoomXbandLocalShutdown();return -1;
        }
#endif
    }catch(const std::exception &e){
        std::fprintf(stderr,"Local multiplayer: %s\n",e.what());
        return -1;
    }
    return 0;
}
void DoomXbandLocalShutdown(void) {
#ifdef _WIN32
    for (HANDLE &game : local_games) if (game) {CloseHandle(game);game=nullptr;}
    if(profile_mutex){CloseHandle(profile_mutex);profile_mutex=nullptr;}
#else
    current_profile.release();
    for(pid_t game:local_games)if(game>0)waitpid(game,nullptr,WNOHANG);
#endif
}
