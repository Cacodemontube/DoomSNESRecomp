/* Opt-in diagnostic executable. Normal builds omit this file. */
#include "desktop/sdl_compat.h"
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>
#define MB_ICONINFORMATION SDL_MESSAGEBOX_INFORMATION
#define MB_ICONERROR SDL_MESSAGEBOX_ERROR
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#ifdef FORCEINLINE
#undef FORCEINLINE
#endif
#include "doom_diagnostic.h"
#include "desktop/config.h"
#include "crc32.h"
#include "sha256.h"
#include "doom_input.h"
#include "doom_renderer.h"
#include "doom_rotations.h"
#include "mod_runtime.h"

static char directory[2048], archive[2048], report_root[1536];
static DoomVideoSettings video;
static int have_video;
static int modern_controls, vertical_look;
static int rotations_active, infighting_enabled, crosshair_enabled;
static int silent;
static FILE *report;
static unsigned test_work_us;
static void Path(char *out, size_t size, const char *name);
enum { CADENCE_CAPACITY = 32768 };
typedef struct Cadence {
    uint64_t ns, accepted, reused, captures, fallbacks, retries;
    unsigned field, hash, menu, scale, wide;
    uint32_t scene;
    int view_x,view_y,view_z;
    unsigned view_angle,segments[3];
    unsigned background_triplet;
    double world_pose_age_ms;
    double world_pose_lead_ms,world_pose_error_units,world_yaw_error_degrees;
    unsigned captured_field,snapshot_interval;
    int native_x,native_y,native_z;
    unsigned native_angle;
    uint64_t single_view_passes,single_view_fallbacks;
} Cadence;
static Cadence cadence[CADENCE_CAPACITY];
static uint64_t picture_count;
static uint64_t input_events, input_batches, pending_input_events;
static double input_queue_ms, input_queue_max_ms, pending_input_ns;
static double input_picture_ms, input_picture_max_ms;
void DoomDiagnosticInputEvent(const void *opaque) {
    const SDL_Event *event=opaque;
    if(!event)return;
    switch(event->type) {
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
    case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP:
        break;
    default:return;
    }
    uint64_t now=SDL_GetTicksNS(), stamp=event->common.timestamp;
    /* SDL3 timestamps share this clock. Ignore absent/future timestamps;
     * record timing only, never keys, button identities or motion values. */
    if(!stamp || stamp>now)return;
    double delay=(now-stamp)/1e6;
    input_events++;input_queue_ms+=delay;
    if(delay>input_queue_max_ms)input_queue_max_ms=delay;
    pending_input_events++;pending_input_ns+=(double)stamp;
}
void DoomDiagnosticPicture(const uint8_t *pixels, size_t pitch, unsigned width, unsigned height, unsigned field) {
    if(pending_input_events) {
        double delay=((double)SDL_GetTicksNS()-pending_input_ns/pending_input_events)/1e6;
        input_batches++;input_picture_ms+=delay;
        if(delay>input_picture_max_ms)input_picture_max_ms=delay;
        pending_input_events=0;pending_input_ns=0;
    }
    /* Sample the world area, avoiding HUD/borders. This is a change detector,
     * not an exact pixel identity check or proof of monitor delivery. */
    unsigned hash=2166136261u;
    for(unsigned y=height/5;y<height*3/4;y+=height/32 ? height/32 : 1)
        for(unsigned x=width/8;x<width*7/8;x+=width/40 ? width/40 : 1)
            for(unsigned c=0;c<3;c++) hash=(hash^pixels[y*pitch+x*4+c])*16777619u;
    DoomRendererStats r; DoomRendererGetStats(&r);
    cadence[picture_count++ % CADENCE_CAPACITY]=(Cadence){SDL_GetTicksNS(),r.async_accepted,
        r.async_reused,r.captures,r.async_fallbacks,r.async_retries,field,hash,r.menu_active,
        video.resolution_enabled ? video.resolution_scale : 1,video.widescreen,
        r.scene_identity,r.view_x,r.view_y,r.view_z,r.view_angle,
        {r.resolution_segments,r.side_segments[0],r.side_segments[1]},
        r.background_triplet,r.world_pose_age_ms,r.world_pose_lead_ms,
        r.world_pose_error_units,r.world_yaw_error_degrees,
        r.captured_field,r.snapshot_interval,r.native_x,r.native_y,r.native_z,r.native_angle,
        r.single_view_passes,r.single_view_fallbacks};
}
static void WriteCadence(void) {
    char path[2048]; Path(path,sizeof(path),"cadence.csv");
    FILE *f=fopen(path,"w"); if(!f)return;
    fputs("seconds,gap_ms,field,sampled_world_hash,changed,accepted,reused,captures,fallbacks,retries,menu,scale,widescreen,scene_id,view_x,view_y,view_z,view_angle,center_segments,left_segments,right_segments,background_triplet,world_pose_age_ms,world_pose_lead_ms,world_pose_error_units,world_yaw_error_degrees,captured_field,snapshot_interval,native_x,native_y,native_z,native_angle,single_view_passes,single_view_fallbacks\n",f);
    uint64_t count=picture_count<CADENCE_CAPACITY ? picture_count : CADENCE_CAPACITY;
    Cadence *first=&cadence[(picture_count-count)%CADENCE_CAPACITY], *prev=NULL;
    double max_gap=0; unsigned changes=0, gaps=0;
    for(uint64_t i=picture_count-count;i<picture_count;i++) {
        Cadence *v=&cadence[i%CADENCE_CAPACITY];
        double gap=prev ? (v->ns-prev->ns)/1e6 : 0;
        unsigned changed=prev && v->hash!=prev->hash;
        if(gap>max_gap)max_gap=gap; if(gap>50)gaps++; changes+=changed;
        fprintf(f,"%.6f,%.3f,%u,%08x,%u,%llu,%llu,%llu,%llu,%llu,%u,%u,%u,%08x,%d,%d,%d,%u,%u,%u,%u,%u,%.3f,%.3f,%.3f,%.3f,%u,%u,%d,%d,%d,%u,%llu,%llu\n",
            (v->ns-first->ns)/1e9,gap,v->field,v->hash,changed,
            (unsigned long long)v->accepted,(unsigned long long)v->reused,(unsigned long long)v->captures,
            (unsigned long long)v->fallbacks,(unsigned long long)v->retries,v->menu,v->scale,v->wide,
            v->scene,v->view_x,v->view_y,v->view_z,v->view_angle,
            v->segments[0],v->segments[1],v->segments[2],v->background_triplet,v->world_pose_age_ms,
            v->world_pose_lead_ms,v->world_pose_error_units,v->world_yaw_error_degrees,
            v->captured_field,v->snapshot_interval,v->native_x,v->native_y,v->native_z,v->native_angle,
            (unsigned long long)v->single_view_passes,(unsigned long long)v->single_view_fallbacks);
        prev=v;
    }
    fclose(f);
    fprintf(report,"\nCadence diagnostic: retained %llu of %llu composed pictures\nLongest composition gap: %.3f ms\nComposition gaps over 50 ms: %u\nSampled world changes: %u\n",
        (unsigned long long)count,(unsigned long long)picture_count,max_gap,gaps,changes);
    fputs("cadence.csv links sampled world changes to simulation fields and worker progress.\nStationary views/menus can repeat legitimately. These are composition times, not monitor delivery times.\n",report);
    fputs("Scene identifiers, presented-camera coordinates and per-view segment counts locate slow areas in cadence.csv.\n",report);
    fprintf(report,"\nInput timing: %llu timestamped events, %llu composed batches\nMean event queue delay: %.3f ms\nLongest event queue delay: %.3f ms\nMean input-batch event-to-composition time: %.3f ms\nLongest input-batch event-to-composition time: %.3f ms\n",
        (unsigned long long)input_events,(unsigned long long)input_batches,
        input_events ? input_queue_ms/input_events : 0,input_queue_max_ms,
        input_batches ? input_picture_ms/input_batches : 0,input_picture_max_ms);
    fputs("Event timing includes menus and pauses. Composition does not prove the game reacted to an input or that a monitor displayed it. No key/button/motion values are recorded.\n",report);
}
static void SetEnv(const char *name, const char *value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}
void DoomDiagnosticSimulationWork(void) {
    if (!test_work_us) return;
    uint64_t end = SDL_GetTicksNS() + (uint64_t)test_work_us * 1000;
    while (SDL_GetTicksNS() < end) {}
}
static void Path(char *out, size_t size, const char *name) {
    snprintf(out, size, "%s/%s", directory, name);
}
static int MakeDirectory(const char *path) {
    return SDL_CreateDirectory(path);
}
static void Notice(const char *text, unsigned icon) {
    if (!silent) SDL_ShowSimpleMessageBox(icon, "DoomSNESRecomp diagnostic build", text, NULL);
}

int DoomDiagnosticBegin(void) {
    char root[1536], path[2048];
    silent = getenv("DOOM_DIAGNOSTIC_NO_UI") && atoi(getenv("DOOM_DIAGNOSTIC_NO_UI"));
    /* Hide only a console allocated for a double-click launch, never the
     * user's existing terminal. All diagnostic output goes to report files. */
 #ifdef _WIN32
    DWORD console_processes[2];
    if (!silent && GetConsoleProcessList(console_processes, 2) == 1) {
        HWND console = GetConsoleWindow();
        if (console) ShowWindow(console, SW_HIDE);
    }
 #endif
    const char *override = getenv("DOOM_DIAGNOSTIC_REPORT_ROOT");
    if (override) {
        if (strlen(override) >= sizeof(root)) return 0;
        strcpy(root, override);
    } else {
#ifdef _WIN32
        DWORD length=GetEnvironmentVariableA("LOCALAPPDATA",root,sizeof(root));
        if(!length || length>=sizeof(root)-64)return 0;
        strcat(root,"/DoomSNESRecomp/Diagnostics");
#else
        char *pref = SDL_GetPrefPath("DoomSNESRecomp", "Diagnostics");
        if (!pref || strlen(pref) >= sizeof(root)) { SDL_free(pref); return 0; }
        strcpy(root, pref); SDL_free(pref);
#endif
    }
    if (!MakeDirectory(root)) return 0;
    strcpy(report_root, root);
    time_t stamp = time(NULL); struct tm now = *localtime(&stamp);
    snprintf(directory, sizeof(directory), "%s/report-%04d%02d%02d-%02d%02d%02d-%llu",
        root, now.tm_year+1900, now.tm_mon+1, now.tm_mday, now.tm_hour, now.tm_min, now.tm_sec,
        (unsigned long long)SDL_GetTicksNS());
    if (!MakeDirectory(directory)) return 0;
    snprintf(archive, sizeof(archive), "%s.zip", directory);
    Path(path, sizeof(path), "report.txt");
    report = fopen(path, "w");
    if (!report) return 0;
    const char *work = getenv("DOOM_DIAGNOSTIC_TEST_WORK_US");
    if (work) {
        char *end; unsigned long value = strtoul(work, &end, 10);
        if (end != work && !*end && value <= 12000)
            test_work_us = (unsigned)value;
    }
    if (test_work_us) fprintf(report, "Developer injected CPU work: %u us/console field (synthetic workload)\n", test_work_us);
    fprintf(report, "DoomSNESRecomp diagnostic build\nStarted: %04u-%02u-%02u %02u:%02u:%02u (local)\n",
        now.tm_year+1900, now.tm_mon+1, now.tm_mday, now.tm_hour, now.tm_min, now.tm_sec);
#ifdef _WIN32
    char executable[2048];
    DWORD exe_length = GetModuleFileNameA(NULL, executable, sizeof(executable));
    if (exe_length && exe_length < sizeof(executable)) {
        FILE *file = fopen(executable, "rb");
        if (file) {
            if (!fseek(file, 0, SEEK_END)) {
                long size = ftell(file);
                if (size > 0 && size <= 64 * 1024 * 1024 && !fseek(file, 0, SEEK_SET)) {
                    uint8_t *data = malloc((size_t)size);
                    if (data) {
                        if (fread(data, 1, (size_t)size, file) == (size_t)size) {
                            uint8_t hash[32]; sha256_compute(data, (size_t)size, hash);
                            fputs("Executable SHA256: ", report);
                            for (unsigned i = 0; i < sizeof(hash); i++) fprintf(report, "%02x", hash[i]);
                            fputc('\n', report);
                        }
                        free(data);
                    }
                }
            }
            fclose(file);
        }
    }
    char os[256] = {0}; DWORD os_size = sizeof(os);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
        "CurrentBuildNumber", RRF_RT_REG_SZ, NULL, os, &os_size) == ERROR_SUCCESS)
        fprintf(report, "Windows build: %s\n", os);
    SYSTEM_INFO info; GetNativeSystemInfo(&info);
    MEMORYSTATUSEX memory = {0}; memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory))
        fprintf(report, "RAM: %.2f GiB physical, %.2f GiB available\n",
            memory.ullTotalPhys / 1073741824.0, memory.ullAvailPhys / 1073741824.0);
    fprintf(report, "Logical processors: %lu\n", (unsigned long)info.dwNumberOfProcessors);
    char cpu[256] = {0}; DWORD bytes = sizeof(cpu);
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
        "ProcessorNameString", RRF_RT_REG_SZ, NULL, cpu, &bytes) == ERROR_SUCCESS)
        fprintf(report, "CPU: %s\n", cpu);
    DISPLAY_DEVICEA device;
    for (DWORD i = 0; ; i++) {
        memset(&device, 0, sizeof(device)); device.cb = sizeof(device);
        if (!EnumDisplayDevicesA(NULL, i, &device, 0)) break;
        if (device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) {
            fprintf(report, "Display GPU: %s\n", device.DeviceString);
            const char *prefix = "\\Registry\\Machine\\";
            if (!strncmp(device.DeviceKey, prefix, strlen(prefix))) {
                char driver[256] = {0}; DWORD driver_size = sizeof(driver);
                if (RegGetValueA(HKEY_LOCAL_MACHINE, device.DeviceKey + strlen(prefix),
                    "DriverVersion", RRF_RT_REG_SZ, NULL, driver, &driver_size) == ERROR_SUCCESS)
                    fprintf(report, "Display driver version: %s\n", driver);
            }
        }
    }
#else
    struct utsname os;
    if (!uname(&os)) fprintf(report, "OS: %s %s %s\n", os.sysname, os.release, os.machine);
    fprintf(report, "Logical processors: %d\nRAM: %d MiB\n", SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM());
    FILE *cpu = fopen("/proc/cpuinfo", "r");
    if (cpu) { char line[512]; while (fgets(line,sizeof(line),cpu)) {
        if (!strncmp(line,"model name",10)) { fputs(line,report); break; }
    } fclose(cpu); }
#endif
    fflush(report);
    Path(path, sizeof(path), "stdout.log");
    if (!freopen(path, "w", stdout)) return 0;
    Path(path, sizeof(path), "stderr.log");
    if (!freopen(path, "w", stderr)) return 0;
    Path(path, sizeof(path), "timing.csv");
    SetEnv("SNESRECOMP_FRAME_TIMING", path);
    SetEnv("SNESRECOMP_HOST_PROFILE", "1");
    SetEnv("SNESRECOMP_HOST_PROFILE_START_FRAME", "120");
    SetEnv("DOOM_RENDER_STATS", "1");
    Notice("Play normally with the settings that cause lag for at least one minute.\n\n"
        "Close the game when finished. A report ZIP will be created automatically and its folder will open.\n\n"
        "Please send that ZIP back. It includes performance timings and hardware details, without your ROM or saves.", MB_ICONINFORMATION);
    return 1;
}

void DoomDiagnosticVideo(const DoomVideoSettings *settings) {
    video = *settings; have_video = 1;
    DoomInputStats stats; DoomInputGetStats(&stats);
    modern_controls = stats.enabled; vertical_look = DoomInputLookEnabled();
    rotations_active = DoomRotationsEnabled();
    infighting_enabled = snes_mod_runtime_feature_enabled_c("doom.infighting","monster-infighting");
    crosshair_enabled = snes_mod_runtime_feature_enabled_c("doom.crosshair","autoaim-crosshair");
}

static int ComparePresentationGap(const void *a,const void *b) {
    double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);
}
static void SummarizeTimings(void) {
    char path[2048], line[2048]; Path(path, sizeof(path), "timing.csv");
    FILE *file = fopen(path, "r");
    if (!file) { fputs("No timing data collected. Play for at least one minute and close normally.\n", report); return; }
    unsigned first_frame = 0, last_frame = 0, samples = 0;
    unsigned raw_first_frame = 0, raw_last_frame = 0, raw_samples = 0;
    double raw_first_time = 0, raw_last_time = 0;
    double first_time = 0, last_time = 0, guest_sum = 0, compose_sum = 0, present_sum = 0;
    double raster_sum = 0, first_guest = 0, first_raster = 0;
    double first_audio[3] = {0}, last_audio[3] = {0};
    unsigned first_scene=0,gap_count=0;double gap_sum=0,gap_squares=0;
    uint64_t retained=picture_count<CADENCE_CAPACITY?picture_count:CADENCE_CAPACITY;
    for(uint64_t i=picture_count-retained;i<picture_count;i++) {
        const Cadence *v=&cadence[i%CADENCE_CAPACITY];
        if(v->scene && !v->menu) {first_scene=v->field;break;}
    }
    double *gaps=malloc(CADENCE_CAPACITY*sizeof(*gaps));
    /* Ignore boot/menus by default: retain all raw rows, summarize the late
     * window only. Short sessions receive a clear insufficient-data result. */
    fgets(line, sizeof(line), file);
    while (fgets(line, sizeof(line), file)) {
        double fields[16]; unsigned count = 0; char *cursor = line;
        while (count < 16) {
            char *end; fields[count] = strtod(cursor, &end);
            if (end == cursor) break;
            count++;
            if (*end != ',') break;
            cursor = end + 1;
        }
        if (count != 16) continue;
        if(gaps && raw_samples && first_scene && fields[0]>=first_scene &&
           fields[0]<first_scene+600 && gap_count<CADENCE_CAPACITY) {
            double gap=(fields[1]-raw_last_time)*1000;
            if(isfinite(gap) && gap>0) {gaps[gap_count++]=gap;gap_sum+=gap;gap_squares+=gap*gap;}
        }
        if (!raw_samples) { raw_first_frame = (unsigned)fields[0]; raw_first_time = fields[1]; }
        raw_last_frame = (unsigned)fields[0]; raw_last_time = fields[1]; raw_samples++;
        if (fields[0] < 1400) continue;
        if (!samples) {
            first_frame = (unsigned)fields[0]; first_time = fields[1];
            first_guest = fields[3]; first_raster = fields[4];
            for (unsigned i = 0; i < 3; i++) first_audio[i] = fields[12+i];
        }
        last_frame = (unsigned)fields[0]; last_time = fields[1];
        guest_sum += fields[3]; raster_sum += fields[4]; compose_sum += fields[6]; present_sum += fields[7];
        for (unsigned i = 0; i < 3; i++) last_audio[i] = fields[12+i];
        samples++;
    }
    fclose(file);
    if(gap_count>2) {
        qsort(gaps,gap_count,sizeof(*gaps),ComparePresentationGap);
        double mean=gap_sum/gap_count;
        fprintf(report,"\nFirst-scene completed-presentation spacing (600 console fields; menus may be included)\n"
            "Gap samples: %u\nMean gap: %.3f ms\nGap p05: %.3f ms\nGap median: %.3f ms\nGap p95: %.3f ms\n"
            "Gap variation (standard deviation): %.3f ms\n"
            "An average FPS value can hide alternating short/long gaps; these are application presentation times, not monitor scanout.\n",
            gap_count,mean,gaps[(unsigned)((gap_count-1)*.05+.5)],gaps[gap_count/2],
            gaps[(unsigned)((gap_count-1)*.95+.5)],sqrt(fmax(0,gap_squares/gap_count-mean*mean)));
    }
    free(gaps);
    if (raw_samples) fprintf(report,
        "\nRaw timing coverage: fields %u..%u, %.3f seconds, %u pictures\n"
        "Long sessions retain the latest pictures in bounded memory; this window may omit the start.\n",
        raw_first_frame, raw_last_frame, raw_last_time - raw_first_time, raw_samples);
    if (samples < 2 || last_time <= first_time) {
        fputs("Session too short for the late-window summary; raw timings remain in timing.csv.\n", report);
        return;
    }
    fprintf(report, "\nLate-window summary (console fields >= 1400; menus/pauses may still be included)\n"
        "Samples: %u\nGuest fields/second: %.3f\nPresented frames/second: %.3f\n"
        "Mean guest work: %.3f ms/presentation\nMean composition: %.3f ms/presentation\n"
        "Mean driver presentation: %.3f ms/presentation\n"
        "Audio underflows added: %.0f\nAudio missing frames added: %.0f\nAudible dropped samples added: %.0f\n",
        samples, (last_frame-first_frame)/(last_time-first_time), (samples-1)/(last_time-first_time),
        guest_sum/samples, compose_sum/samples, present_sum/samples,
        last_audio[0]-first_audio[0], last_audio[1]-first_audio[1], last_audio[2]-first_audio[2]);
    if (last_frame > first_frame) fprintf(report,
        "Normalized simulation work: %.3f ms/console field\n"
        "Normalized raster capture: %.3f ms/console field\n",
        (guest_sum - first_guest)/(last_frame - first_frame),
        (raster_sum - first_raster)/(last_frame - first_frame));
    fprintf(report, "Cumulative audio at last summarized picture: %.0f underflows, %.0f missing frames\n",
        last_audio[0], last_audio[1]);
}

/* Standard ZIP with stored entries: no PowerShell, external compressor or
 * additional runtime dependency. Files are streamed with bounded memory. */
static void U16(FILE *f, uint16_t n) { fputc(n & 255, f); fputc(n >> 8, f); }
static void U32(FILE *f, uint32_t n) { U16(f, n & 65535); U16(f, n >> 16); }
typedef struct ZipEntry { const char *name; uint32_t crc, size, offset; } ZipEntry;
static int WriteZip(void) {
    const char *names[] = {"report.txt", "timing.csv", "stdout.log", "stderr.log", "cadence.csv"};
    ZipEntry entries[5]; unsigned count = 0;
    FILE *zip = fopen(archive, "wb");
    if (!zip) return 0;
    unsigned char buffer[32768]; char path[2048];
    for (unsigned i = 0; i < 5; i++) {
        Path(path, sizeof(path), names[i]); FILE *file = fopen(path, "rb");
        if (!file) continue;
        ZipEntry entry = {names[i], 0, 0, (uint32_t)ftell(zip)};
        uint32_t crc = CRC32_INIT; size_t length;
        while ((length = fread(buffer, 1, sizeof(buffer), file))) {
            if (length > UINT32_MAX - entry.size) { fclose(file); fclose(zip); return 0; }
            entry.size += (uint32_t)length; crc = crc32_update(crc, buffer, length);
        }
        if (ferror(file) || fseek(file, 0, SEEK_SET)) { fclose(file); fclose(zip); return 0; }
        entry.crc = crc32_final(crc);
        U32(zip, 0x04034b50); U16(zip, 20); U16(zip, 0); U16(zip, 0);
        U16(zip, 0); U16(zip, 0x0021); U32(zip, entry.crc);
        U32(zip, entry.size); U32(zip, entry.size); U16(zip, (uint16_t)strlen(entry.name)); U16(zip, 0);
        fwrite(entry.name, 1, strlen(entry.name), zip);
        while ((length = fread(buffer, 1, sizeof(buffer), file))) fwrite(buffer, 1, length, zip);
        int failed = ferror(file); fclose(file);
        if (failed || ferror(zip)) { fclose(zip); return 0; }
        entries[count++] = entry;
    }
    uint32_t start = (uint32_t)ftell(zip);
    for (unsigned i = 0; i < count; i++) {
        ZipEntry *entry = &entries[i];
        U32(zip, 0x02014b50); U16(zip, 20); U16(zip, 20); U16(zip, 0); U16(zip, 0);
        U16(zip, 0); U16(zip, 0x0021); U32(zip, entry->crc); U32(zip, entry->size); U32(zip, entry->size);
        U16(zip, (uint16_t)strlen(entry->name)); U16(zip, 0); U16(zip, 0); U16(zip, 0); U16(zip, 0);
        U32(zip, 0); U32(zip, entry->offset); fwrite(entry->name, 1, strlen(entry->name), zip);
    }
    uint32_t size = (uint32_t)ftell(zip) - start;
    U32(zip, 0x06054b50); U16(zip, 0); U16(zip, 0); U16(zip, count); U16(zip, count);
    U32(zip, size); U32(zip, start); U16(zip, 0);
    int failed = ferror(zip); if (fclose(zip)) failed = 1;
    return !failed;
}

void DoomDiagnosticFinish(int exit_code) {
    WriteCadence();
    fprintf(report, "Exit code: %d\nRenderer selection: %s\nRequested VSync: %u\n"
        "Frame delay disabled: %u\nShader enabled: %u\nAudio enabled: %u\nAudio frequency: %u\n",
        exit_code, g_config.renderer, g_config.vsync, g_config.disable_frame_delay,
        g_config.shader && g_config.shader[0], g_config.enable_audio, g_config.audio_freq);
    if (have_video) fprintf(report, "Interpolation enabled: %u\nRequested FPS: %u (0 = Auto)\n"
        "Widescreen: %u\nAspect: %s\nResolution enabled: %u\nResolution scale: %u\n",
        video.fps_enabled && video.interpolate, video.fps, video.widescreen,
        DoomAspectName(video.aspect), video.resolution_enabled, video.resolution_scale);
    else fputs("No gameplay settings sampled; game may have been closed before Play.\n", report);
    fprintf(report, "Modern controls: %d\nVertical look: %d\n", modern_controls, vertical_look);
    fprintf(report, "Enemy rotations active: %d\nMonster infighting enabled: %d\nAuto-aim crosshair enabled: %d\n",
        rotations_active, infighting_enabled, crosshair_enabled);
    SummarizeTimings();
    DoomRendererStats renderer; DoomRendererGetStats(&renderer);
    if (renderer.async_submitted || renderer.async_fallbacks) fprintf(report,
        "\nAsync camera pipeline: submitted=%llu accepted=%llu stale=%llu cancelled=%llu reused=%llu\n"
        "Worker equivalence checks: verified=%llu mismatches=%llu fallbacks=%llu\n"
        "Presented FPS includes reused pictures; worker replay overlaps simulation and is excluded from main composition time.\n",
        (unsigned long long)renderer.async_submitted, (unsigned long long)renderer.async_accepted,
        (unsigned long long)renderer.async_stale, (unsigned long long)renderer.async_cancelled,
        (unsigned long long)renderer.async_reused, (unsigned long long)renderer.async_verified,
        (unsigned long long)renderer.async_mismatches,(unsigned long long)renderer.async_fallbacks);
    if (renderer.async_submitted || renderer.async_fallbacks) fprintf(report,
        "Worker recovery: temporary_fallbacks=%llu retries=%llu\n",
        (unsigned long long)renderer.async_temporary_fallbacks,
        (unsigned long long)renderer.async_retries);
    if (renderer.profile_jobs) fprintf(report,
        "\nRenderer phase breakdown (wall time, cumulative; camera workers may overlap)\n"
        "Camera jobs: %llu\nMean camera job: %.3f ms/job\n"
        "Mean GSU geometry replay: %.3f ms/job\nMean GSU draw replay: %.3f ms/job\n"
        "Mean geometry/UV/sprite capture: %.3f ms/job\nMean native picture decode: %.3f ms/job\n",
        (unsigned long long)renderer.profile_jobs, renderer.profile_job_ms/renderer.profile_jobs,
        renderer.profile_build_ms/renderer.profile_jobs, renderer.profile_draw_ms/renderer.profile_jobs,
        renderer.profile_metadata_ms/renderer.profile_jobs, renderer.profile_decode_ms/renderer.profile_jobs);
    if (renderer.profile_raster_calls) fprintf(report,
        "Host raster calls: %llu\nMean host raster: %.3f ms/call\n",
        (unsigned long long)renderer.profile_raster_calls,
        renderer.profile_raster_ms/renderer.profile_raster_calls);
    fputs("Boot, menus and pauses may be included; the retained timing range is listed above.\n"
        "Interpolation honors requested VSync and limits synchronized pictures to monitor refresh.\n"
        "Raw phase timings and audio counters are in timing.csv; actual renderer details are in stdout.log.\n", report);
    fclose(report); report = NULL;
    fflush(stdout); fflush(stderr); fclose(stdout); fclose(stderr);
    if (WriteZip()) {
        char message[2300]; snprintf(message, sizeof(message), "Your report is ready:\n\n%s\n\n"
            "Send this ZIP back for diagnosis. Its folder will now open.", archive);
        Notice(message, MB_ICONINFORMATION);
        if (!silent) {
#ifdef _WIN32
            ShellExecuteA(NULL, "open", report_root, NULL, NULL, SW_SHOWNORMAL);
#else
            char url[2048]; snprintf(url,sizeof(url),"file://%s",report_root); SDL_OpenURL(url);
#endif
        }
    } else {
        char message[2300]; snprintf(message, sizeof(message), "Could not create the report ZIP.\n"
            "The report files are still here:\n\n%s", directory);
        Notice(message, MB_ICONERROR);
    }
}
