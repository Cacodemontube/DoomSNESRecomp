#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include "doom_update_install.h"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace doom_update {
namespace fs = std::filesystem;
using std::string;
using std::wstring;
namespace {
constexpr wchar_t backups[] = L"Update Backups";
constexpr wchar_t exe[] = L"DoomSNESRecomp.exe";
constexpr char helperError[] = "The update helper could not start. Extract the complete ZIP into a writable folder and try again.";
constexpr char pathError[] = "The update folder is not writable or contains a link. Use a regular folder on a local drive.";
constexpr char invalid[] = "Invalid update handoff.";

static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Close {
    void operator()(HANDLE h) const { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};
using Handle = std::unique_ptr<void, Close>;
static Handle handle(HANDLE value, const char* message = helperError) {
    require(value && value != INVALID_HANDLE_VALUE, message);
    return Handle(value);
}
static wstring number(HANDLE h) { return std::to_wstring(reinterpret_cast<uintptr_t>(h)); }
static uintptr_t parse(const char* arg) {
    uintptr_t n = 0;
    const auto end = arg + strlen(arg);
    auto result = std::from_chars(arg,end,n);
    require(result.ec == std::errc{} && result.ptr == end && n != 0,invalid);
    return n;
}
static Handle inherited(const char* arg) {
    auto h = reinterpret_cast<HANDLE>(parse(arg));
    DWORD flags = 0;
    require(GetHandleInformation(h,&flags) && (flags & HANDLE_FLAG_INHERIT),invalid);
    require(SetHandleInformation(h,HANDLE_FLAG_INHERIT,0),invalid);
    return handle(h,invalid);
}

static fs::path executable() {
    wchar_t path[32768];
    const auto size = GetModuleFileNameW(nullptr,path,32768);
    require(size && size < 32768,helperError);
    return fs::path(path);
}

// No shell, external updater, URL, arbitrary destination or token on the
// command line. Inherit just the anonymous objects for this one transaction.
static Handle spawn(const fs::path& path, const wstring& args, std::vector<HANDLE> handles) {
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    PROCESS_INFORMATION process{};
    SIZE_T bytes = 0;
    std::vector<unsigned char> attributes;
    if (!handles.empty()) {
        InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        attributes.resize(bytes);
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        require(InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes),helperError);
    }
    wstring command = L"\"" + path.wstring() + L"\" " + args;
    const bool ready = handles.empty() || UpdateProcThreadAttribute(si.lpAttributeList,0,
        PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles.data(),handles.size()*sizeof(HANDLE),nullptr,nullptr);
    const bool created = ready && CreateProcessW(path.c_str(),command.data(),nullptr,nullptr,
        !handles.empty(),EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
        nullptr,path.parent_path().c_str(),&si.StartupInfo,&process);
    if (si.lpAttributeList) DeleteProcThreadAttributeList(si.lpAttributeList);
    require(created,helperError);
    CloseHandle(process.hThread);
    return handle(process.hProcess);
}

// An Explorer-extracted directory may fit MAX_PATH while a backup of
// the same file does not. Use absolute Unicode file API paths for I/O.
// Keep ordinary paths for process launch, display and parent comparison.
static wstring diskPath(const fs::path& path) {
    auto s = path.native();
    if (s.size() < 220 || s.rfind(L"\\\\?\\",0) == 0) return s;
    std::replace(s.begin(),s.end(),L'/',L'\\');
    if (s.rfind(L"\\\\",0) == 0) return L"\\\\?\\UNC\\" + s.substr(2);
    return L"\\\\?\\" + s;
}
static bool regular(const fs::path& path, bool directory) {
    const auto name = diskPath(path);
    DWORD attr = GetFileAttributesW(name.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        const auto error = GetLastError();
        require(error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND,pathError);
        return false;
    }
    require(!(attr & FILE_ATTRIBUTE_REPARSE_POINT) && !!(attr & FILE_ATTRIBUTE_DIRECTORY) == directory,pathError);
    return true;
}
static void folder(const fs::path& path, bool exclusive = false) {
    const auto name = diskPath(path);
    require(CreateDirectoryW(name.c_str(),nullptr) || (!exclusive && GetLastError() == ERROR_ALREADY_EXISTS),pathError);
    require(regular(path,true),pathError);
}
static fs::path filePath(fs::path base, const string& name) {
    // All names reaching here have already passed unpack's strict allowlist.
    const auto relative = fs::path(name);
    require(regular(base,true),pathError);
    for (const auto& part : relative.parent_path()) {
        base /= part;
        folder(base);
    }
    return base / relative.filename();
}
static void save(const fs::path& path, const Bytes& contents) {
    const char* message = "Could not stage all update files. Check free disk space and folder permissions.";
    auto file = handle(CreateFileW(diskPath(path).c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL,nullptr),message);
    DWORD written = 0;
    require(WriteFile(file.get(),contents.data(),DWORD(contents.size()),&written,nullptr) &&
            written == contents.size() && FlushFileBuffers(file.get()),message);
}
// Check the staged bytes again after the launcher exits. Hold the read
// handle through the rename, denying in-place writes to the staged file.
static Handle verified(const fs::path& path, const Bytes& data) {
    constexpr char error[] = "A staged update file was changed. Please try again.";
    auto file = handle(CreateFileW(diskPath(path).c_str(),GENERIC_READ,FILE_SHARE_READ | FILE_SHARE_DELETE,
                       nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr),error);
    LARGE_INTEGER size{};
    require(GetFileSizeEx(file.get(),&size) && size.QuadPart == static_cast<LONGLONG>(data.size()),error);
    BYTE buffer[32768];
    for (size_t pos = 0; pos < data.size();) {
        DWORD n = DWORD(std::min<size_t>(sizeof(buffer),data.size()-pos)), got = 0;
        require(ReadFile(file.get(),buffer,n,&got,nullptr) && got == n &&
                !std::memcmp(data.data()+pos,buffer,n),error);
        pos += n;
    }
    return file;
}
static bool replace(const fs::path& src, const fs::path& dst, bool overwrite) {
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (overwrite ? MOVEFILE_REPLACE_EXISTING : 0);
    const auto from = diskPath(src), to = diskPath(dst);
    for (unsigned attempt = 0; attempt < 30; ++attempt) {
        if (MoveFileExW(from.c_str(),to.c_str(),flags)) return true;
        const DWORD error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) break;
        Sleep(50);
    }
    return false;
}

enum Stage : LONG { preparing, ready, approved, failed };
struct Packet {
    volatile LONG state;
    char version[40];
    char sha[65];
    char error[320];
    // The verified ZIP data follows. Nothing here supplies a path.
};
struct Channel final : Handoff {
    Handle helper;
    Handle mapping;
    Packet* packet = nullptr;
    explicit Channel(Handle m, size_t size) : mapping(std::move(m)) {
        packet = static_cast<Packet*>(MapViewOfFile(mapping.get(),FILE_MAP_WRITE,0,0,sizeof(Packet)+size));
        require(packet != nullptr,helperError);
    }
    ~Channel() override { UnmapViewOfFile(packet); }
    LONG state() { return InterlockedCompareExchange(&packet->state,preparing,preparing); }
    void report(Stage value) { InterlockedExchange(&packet->state,value); }
    bool commit() override {
        if (!helper || WaitForSingleObject(helper.get(),0) != WAIT_TIMEOUT || state() != ready) return false;
        report(approved);
        return true;
    }
};

static SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
static Handle confirm;
static DWORD parentId() {
    auto processes = handle(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Process32FirstW(processes.get(),&entry); ok; ok = Process32NextW(processes.get(),&entry)) {
        if (entry.th32ProcessID == GetCurrentProcessId()) return entry.th32ParentProcessID;
    }
    return 0;
}
static fs::path processPath(HANDLE process) {
    wchar_t image[32768];
    DWORD size = 32768;
    require(QueryFullProcessImageNameW(process,0,image,&size) && size,invalid);
    return fs::path(image);
}
static bool parentMatches(HANDLE parent, const fs::path& original) {
    const DWORD pid = GetProcessId(parent);
    return pid && parentId() == pid && !_wcsicmp(processPath(parent).c_str(),original.c_str());
}
static void notify(const char* text) {
    if (std::getenv("LNG_TEST_HIDDEN") && std::getenv("LNG_SCRIPT")) {
        std::fprintf(stderr,"[update] %s\n",text);
        return;
    }
    MessageBoxA(nullptr,text,"DoomSNESRecomp update",MB_OK|MB_ICONWARNING|MB_SETFOREGROUND);
}

// An update can fail before the game writes its usual last-run report. Leave
// a small local log next to the rollback files, without user paths or tokens.
struct UpdateLog {
    Handle output;
    UpdateLog(const fs::path& backup, const Release& release) {
        HANDLE file = CreateFileW(diskPath(backup/L"update.log").c_str(),GENERIC_WRITE,
                                  FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (file != INVALID_HANDLE_VALUE) output.reset(file);
        line(release.stem().c_str());
    }
    void line(const char* message) const noexcept {
        if (!output) return;
        DWORD written = 0;
        WriteFile(output.get(),message,DWORD(strlen(message)),&written,nullptr);
        WriteFile(output.get(),"\r\n",2,&written,nullptr);
    }
};

struct Change {
    fs::path original, staged, backup;
    bool existed;
};
struct Transaction {
    fs::path backup;
    fs::path destination;
    fs::path staged;
    std::vector<Change> changes;
    size_t replaced = 0;
    bool separate;

    Transaction(const fs::path& folderPath, const fs::path& root, const Release& release,
                bool legacy = false)
        : backup(folderPath), destination(root), staged(backup/(legacy ? L"handoff" : L"incoming")),
          separate(protectedFolder(root)) {
        require(!legacy || !separate,pathError);
        if (separate) {
            destination /= L"releases";
            folder(destination);
            destination /= release.stem();
            require(!regular(destination,true),"This release is already in the releases folder. Open it from there.");
            folder(destination,true);
        }
        folder(staged,true);
    }
    void stage(const std::vector<File>& files) {
        changes.reserve(files.size());
        for (const auto& file : files) {
            // Short staging names also limit the number of directories and
            // keep long license paths out of the scratch area.
            Change change{filePath(destination,file.name),staged/std::to_string(changes.size()),
                          filePath(backup,file.name),false};
            change.existed = regular(change.original,false);
            require(!separate || !change.existed,pathError);
            if (change.existed && file.name != app) {
                require(CopyFileW(diskPath(change.original).c_str(),diskPath(change.backup).c_str(),TRUE),
                        "Could not back up the existing files. Check folder permissions and free space.");
            }
            changes.push_back(std::move(change));
            save(changes.back().staged,file.data);
        }
    }
    void apply(const std::vector<File>& files) {
        for (const auto& change : changes) {
            const auto& file = files[replaced];
            require(filePath(destination,file.name) == change.original &&
                    regular(staged,true) &&
                    regular(change.original,false) == change.existed && regular(change.staged,false),pathError);
            auto checked = verified(change.staged,file.data);
            require(replace(change.staged,change.original,change.existed),
                    "A file was in use. Close any other copies of DoomSNESRecomp and try again.");
            ++replaced;
        }
    }
    bool restore() noexcept {
        bool ok = true;
        while (replaced) {
            const auto& change = changes[--replaced];
            if (change.existed) {
                // Copy through a temporary name so the backup stays usable
                // even if restoring one of the files fails.
                if (!CopyFileW(diskPath(change.backup).c_str(),diskPath(change.staged).c_str(),TRUE) ||
                    !replace(change.staged,change.original,true)) ok = false;
            } else if (!DeleteFileW(diskPath(change.original).c_str())) ok = false;
        }
        return ok;
    }
    ~Transaction() {
        // Remove only the staging files that this transaction created.
        // Never recurse into an existing installation or an unknown directory.
        for (const auto& change : changes) {
            DeleteFileW(diskPath(change.staged).c_str());
            if (separate && !replaced) {
                for (fs::path dir = change.original.parent_path(); dir != destination && dir.has_relative_path();
                     dir = dir.parent_path()) RemoveDirectoryW(diskPath(dir).c_str());
            }
        }
        RemoveDirectoryW(diskPath(staged).c_str());
        if (separate && !replaced) RemoveDirectoryW(diskPath(destination).c_str());
    }
};

static void restart(const fs::path& program, const string& version) {
    auto event = handle(CreateEventW(&inherit,TRUE,FALSE,nullptr));
    auto process = spawn(program, L"--confirm-release " + number(event.get()) + L" " +
                         wstring(version.begin(),version.end()),{event.get()});
    HANDLE objects[] = {event.get(),process.get()};
    auto result = WaitForMultipleObjects(2,objects,FALSE,60000);
    if (result == WAIT_OBJECT_0) return;
    if (result == WAIT_OBJECT_0 + 1)
        throw std::runtime_error("The updated launcher exited before its first frame.");
    // Do not replace a live program or terminate a slow machine's process.
    notify("The new launcher has not confirmed startup yet. Your previous files are in Update Backups.");
}

// Read a single allowlisted file from the directory V1.0 just installed.
// Do not enumerate the user's tree, traverse links or create missing paths.
static Bytes readReleaseFile(fs::path base, const string& name, size_t limit) {
    const fs::path relative(name);
    require(regular(base,true),pathError);
    for (const auto& part : relative.parent_path()) {
        base /= part;
        require(regular(base,true),pathError);
    }
    const auto path = base/relative.filename();
    require(regular(path,false),pathError);
    auto input = handle(CreateFileW(diskPath(path).c_str(),GENERIC_READ,FILE_SHARE_READ,
        nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr),pathError);
    LARGE_INTEGER size{};
    require(GetFileSizeEx(input.get(),&size) && size.QuadPart >= 0 &&
            size.QuadPart <= static_cast<LONGLONG>(limit),invalid);
    Bytes bytes(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    require(bytes.empty() || (ReadFile(input.get(),bytes.data(),DWORD(bytes.size()),&got,nullptr)
            && got == bytes.size()),pathError);
    return bytes;
}

// Public V1.0 incorrectly installed every XBAND update side by side. Its
// helper still owns update.lock, the old executable backup and the original
// restart event. Finish that same transaction while it waits for us.
static void finishLegacyUpdate(const fs::path& root, const fs::path& source, const Release& release) {
    require(regular(root,true) && regular(root/backups,true) &&
            regular(source.parent_path(),true) && regular(source,true),pathError);
    auto parent = handle(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                                     FALSE,parentId()),invalid);
    const auto backup = processPath(parent.get()).parent_path();
    require(backup.parent_path() == root/backups &&
            backup.filename().native().rfind(L"v1.0-",0) == 0 &&
            parentMatches(parent.get(),backup/exe) && regular(backup,true) &&
            WaitForSingleObject(parent.get(),0) == WAIT_TIMEOUT,invalid);
    const auto version = readReleaseFile(root,"VERSION",40);
    const string installed(version.begin(),version.end());
    require((installed == "1.0" || installed == "1.0\n" || installed == "1.0\r\n") &&
            newer(release.version,"1.0"),invalid);
    // The parent must be running the unchanged backup made by the original
    // launcher. A normal open of an extracted ZIP must never do this.
    const auto original = readReleaseFile(root,app,80 * 1024 * 1024);
    auto backupHandle = verified(backup/exe,original);
    UpdateLog log(backup,release);
    log.line("Continuing the V1.0 update in the original installation.");
    Transaction tx(backup,root,release,true);
    try {
        auto files = readInstalledRelease(release,readReleaseFile(source,inventory,max_metadata),
            [&](const string& name, size_t limit){ return readReleaseFile(source,name,limit); });
        tx.stage(files);
        // Close the verification handle on the destination before MoveFileExW.
        // Windows permits a shared-delete handle on the incoming file, but an
        // open destination still prevents replacing the original executable.
        verified(root/exe,original);
        require(WaitForSingleObject(parent.get(),0) == WAIT_TIMEOUT,invalid);
        log.line("Release verified and previous files backed up.");
        tx.apply(files);
        log.line("Starting the updated launcher.");
        restart(root/exe,release.version);
        log.line("Installed in the original folder.");
    } catch (const std::exception& e) {
        log.line(e.what());
        const bool restored = tx.restore();
        log.line(restored ? "Original files restored." : "Rollback incomplete.");
        if (!restored)
            notify("Some files could not be restored. Your previous files are in Update Backups.");
        throw;
    }
}
} // namespace

fs::path installation() { return executable().parent_path(); }
bool protectDevelopmentBuild() { return protectedFolder(installation()); }

std::unique_ptr<Handoff> prepare(const Release& release, const Bytes& archive) {
    // Reject bad inputs before creating a helper, then repeat validation in
    // the helper using its private view of the same anonymous archive.
    unpack(release,archive);
    const auto source = executable();
    require(!_wcsicmp(source.filename().c_str(),exe),
        "Restore the filename DoomSNESRecomp.exe before updating.");
    const auto root = source.parent_path();
    require(regular(root,true) && regular(source,false),pathError);
    const auto base = root/backups;
    folder(base);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t leaf[128];
    swprintf(leaf,128,L"v%hs-%04u%02u%02u-%02u%02u%02u-%04lx",currentVersion(),
             now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,
             GetCurrentProcessId());
    const auto backup = base/leaf;
    folder(backup,true);
    auto parent = handle(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,TRUE,GetCurrentProcessId()));
    auto mapping = handle(CreateFileMappingW(INVALID_HANDLE_VALUE,&inherit,PAGE_READWRITE,0,
                                            DWORD(sizeof(Packet)+archive.size()),nullptr));
    auto channel = std::make_unique<Channel>(std::move(mapping),archive.size());
    auto* msg = channel->packet;
    std::snprintf(msg->version,sizeof(msg->version),"%s",release.version.c_str());
    std::snprintf(msg->sha,sizeof(msg->sha),"%s",release.sha256.c_str());
    std::memcpy(msg+1,archive.data(),archive.size());
    const auto helper = backup/exe;
    require(CopyFileW(diskPath(source).c_str(),diskPath(helper).c_str(),TRUE),pathError);
    channel->helper = spawn(helper,L"--apply-release " + number(parent.get()) + L" " +
                            number(channel->mapping.get()) + L" " + std::to_wstring(archive.size()),
                            {parent.get(),channel->mapping.get()});
    const ULONGLONG until = GetTickCount64() + 120000;
    while (channel->state() == preparing && GetTickCount64() < until) {
        if (WaitForSingleObject(channel->helper.get(),30) != WAIT_TIMEOUT) break;
    }
    require(channel->state() == ready,channel->state() == failed && msg->error[0] ? msg->error : helperError);
    return channel;
}

int installerMain(int argc,char** argv) {
    std::unique_ptr<Channel> channel;
    try {
        require(argc == 5,invalid);
        auto parent = inherited(argv[2]);
        const size_t size = parse(argv[4]);
        require(size <= max_download,invalid);
        const auto here = installation();
        const auto root = here.parent_path().parent_path();
        require(here.parent_path().filename() == backups && regular(root,true) &&
                regular(here.parent_path(),true) && regular(here,true) &&
                parentMatches(parent.get(),root/exe),invalid);
        channel = std::make_unique<Channel>(inherited(argv[3]),size);
        auto* msg = channel->packet;
        require(!msg->version[sizeof(msg->version)-1] && !msg->sha[64] &&
                newer(msg->version,currentVersion()),invalid);
        Release release{msg->version,msg->sha,size};
        const auto* data = reinterpret_cast<const uint8_t*>(msg+1);
        auto files = unpack(release,Bytes(data,data+size));
        auto lock = handle(CreateFileW(diskPath(here.parent_path()/L"update.lock").c_str(),GENERIC_WRITE,0,
            nullptr,CREATE_NEW,FILE_FLAG_DELETE_ON_CLOSE,nullptr),"Another update is in progress.");
        UpdateLog log(here,release);
        Transaction tx(here,root,release);
        log.line(tx.separate ? "Development folder. Installing separately." : "Updating in place.");
        tx.stage(files);
        channel->report(ready);
        if (WaitForSingleObject(parent.get(),150000) != WAIT_OBJECT_0 || channel->state() != approved)
            return 2;
        try {
            tx.apply(files);
            log.line("Starting the updated launcher.");
            restart(tx.destination/exe,release.version);
            log.line("Installed.");
            return 0;
        } catch (const std::exception& e) {
            const bool restored = tx.restore();
            log.line(e.what());
            log.line(restored ? "Original files restored." : "Rollback incomplete.");
            string message = string("Update failed. ") + e.what();
            message += restored ? "\n\nYour previous version was restored." :
                     "\n\nSome files could not be restored. Your previous files are in Update Backups.";
            notify(message.c_str());
            if (restored) spawn(root/exe,L"--restore-launcher",{});
            return 3;
        }
    } catch (const std::exception& e) {
        if (channel) {
            std::snprintf(channel->packet->error,sizeof(channel->packet->error),"%s",e.what());
            channel->report(failed);
        }
        return 1;
    }
}
bool acceptRestart(const char* event, const char* version) {
    // A patch-zero tag is the same release. The original updater uses the
    // exact tag spelling for the download directory and the VERSION file.
    const string running = currentVersion();
    require(running == version || running + ".0" == version,invalid);
    confirm = inherited(event);
    if (simulated()) return false;
    const Release release{version,{},0};
    const auto source = installation();
    if (source.filename() != release.stem() || source.parent_path().filename() != L"releases")
        return false;
    const auto root = source.parent_path().parent_path();
    if (protectedFolder(root)) return false;
    finishLegacyUpdate(root,source,release);
    // Only acknowledge the V1.0 helper after the launcher at the original
    // path has confirmed its first frame. Never start a second UI here.
    presented();
    return true;
}
void presented() {
    if (confirm) {
        SetEvent(confirm.get());
        confirm.reset();
    }
}
} // namespace doom_update

