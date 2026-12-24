/* Normal folder/command-line startup is deliberately disabled in the tools
 * runtime. This is a launch-path guard, not a security or DRM boundary. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>
#include <string.h>

int PreviewEngineAuthorize(int argc, char **argv)
{
    DWORD parent = 0, self = GetCurrentProcessId();
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry = {0}; entry.dwSize = sizeof(entry);
    if (snapshot != INVALID_HANDLE_VALUE) {
        if (Process32FirstW(snapshot, &entry)) do {
            if (entry.th32ProcessID == self) { parent = entry.th32ParentProcessID; break; }
        } while (Process32NextW(snapshot, &entry));
        CloseHandle(snapshot);
    }
    wchar_t current[32768], caller[32768], expected[32768];
    DWORD length = GetModuleFileNameW(NULL, current, 32768);
    int allowed = 0, check = 0;
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--preview-launch-check")) check = 1;
    HANDLE process = parent ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, parent) : NULL;
    if (process && length && length < 32768) {
        DWORD capacity = 32768;
        if (QueryFullProcessImageNameW(process, 0, caller, &capacity)) {
            wchar_t *slash = wcsrchr(current, L'\\');
            if (slash) {
                *slash = 0; slash = wcsrchr(current, L'\\');
                if (slash) {
                    *slash = 0;
                    const wchar_t *names[] = {L"\\DoomSNESconv.exe", L"\\DoomSNESed.exe"};
                    for (int i = 0; i < 2; ++i) {
                        if (wcslen(current) + wcslen(names[i]) < 32768) {
                            wcscpy(expected, current); wcscat(expected, names[i]);
                            if (!_wcsicmp(expected, caller)) allowed = 1;
                        }
                    }
                }
            }
        }
        CloseHandle(process);
    } else if (process) CloseHandle(process);
    if (!allowed) {
        if (!check) MessageBoxW(NULL,
            L"Start PreviewEngine from DoomSNESconv or DoomSNESed using Play preview.",
            L"PreviewEngine", MB_OK | MB_ICONINFORMATION);
        return 2;
    }
    return check ? 0 : -1;
}
