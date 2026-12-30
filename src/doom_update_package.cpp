#include "doom_update_package.h"
#include "sha256.h"
#include <zlib.h>
#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

// https://github.com/zserge/jsmn v1.1.0, MIT, see third_party/jsmn.h.
#define JSMN_STATIC
#define JSMN_STRICT
#define JSMN_PARENT_LINKS
#include "third_party/jsmn.h"

namespace doom_update {
using std::string;
using std::string_view;

static void require(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

static bool decimal(string_view text, size_t limit, size_t& value) {
    value = 0;
    for (char c : text) {
        if (c < '0' || c > '9' || value > (limit - (c - '0')) / 10) return false;
        value = value * 10 + c - '0';
    }
    return !text.empty();
}

using Version = std::array<size_t, 4>;
static bool numeric(string_view text, Version& parsed) {
    if (text.empty() || text.size() > 31) return false;
    parsed = {};
    for (size_t i = 0; i != parsed.size(); ++i) {
        auto sep = text.find('.');
        if (!decimal(text.substr(0, sep), 999999, parsed[i])) return false;
        if (sep == string_view::npos) return i >= 1;
        text.remove_prefix(sep + 1);
    }
    return false;
}

bool newer(const string& offered, const string& installed) {
    Version a, b;
    return numeric(offered, a) && numeric(installed, b) && a > b;
}

string Release::stem() const {
    return "DoomSNESRecomp-v" + version + "-" + platform;
}

string Release::downloadPath() const {
    return "/Cacodemontube/DoomSNESRecomp/releases/download/v" + version + "/" + stem() + ".zip";
}

string hash(const Bytes& data) {
    uint8_t digest[32];
    sha256_compute(data.data(), data.size(), digest);
    const char* digits = "0123456789abcdef";
    string result;
    for (auto v : digest) {
        result += digits[v >> 4];
        result += digits[v & 15];
    }
    return result;
}

static constexpr const char* invalid_json = "GitHub returned unexpected release information.";
class Json {
    const string& text;
public:
    std::vector<jsmntok_t> tokens;
    explicit Json(const string& source): text(source) {
        require(!text.empty() && text.size() <= max_metadata && text.find('\0') == string::npos, invalid_json);
        jsmn_parser parser;
        jsmn_init(&parser);
        tokens.resize(32768);
        int n = jsmn_parse(&parser, text.data(), text.size(), tokens.data(), (unsigned)tokens.size());
        require(n > 0 && tokens[0].type == JSMN_OBJECT, invalid_json);
        tokens.resize(n);
        for (int i = 1; i < n; ++i) require(tokens[i].parent >= 0, invalid_json);
    }
    string_view value(int i) const {
        return string_view(text).substr(tokens[i].start, tokens[i].end - tokens[i].start);
    }
    int field(int object, string_view key, jsmntype_t type) const {
        require(tokens[object].type == JSMN_OBJECT, invalid_json);
        int found = -1;
        for (size_t i = object + 1; i < tokens.size() && tokens[i].start < tokens[object].end; ++i) {
            if (tokens[i].parent != object) continue;
            require(tokens[i].type == JSMN_STRING && tokens[i].size == 1, invalid_json);
            if (value((int)i) != key) continue;
            require(found == -1 && i + 1 < tokens.size() && tokens[i+1].parent == (int)i &&
                    tokens[i+1].type == type, invalid_json);
            found = (int)i + 1;
        }
        require(found >= 0, invalid_json);
        return found;
    }
    string_view get(int obj, string_view key, jsmntype_t type = JSMN_STRING) const {
        return value(field(obj, key, type));
    }
};

Release latest(const string& metadata, const string& installed) {
    Json json(metadata);
    const auto tag = json.get(0, "tag_name");
    if (json.get(0, "draft", JSMN_PRIMITIVE) != "false" ||
        json.get(0, "prerelease", JSMN_PRIMITIVE) != "false" ||
        tag.empty() || tag.front() != 'v' || !newer(string(tag.substr(1)), installed))
        return {};
    Release out;
    out.version = tag.substr(1);
    const int array = json.field(0, "assets", JSMN_ARRAY);
    for (int i = array + 1; i < (int)json.tokens.size() && json.tokens[i].start < json.tokens[array].end; ++i) {
        if (json.tokens[i].parent != array) continue;
        if (json.get(i, "name") != out.stem() + ".zip") continue;
        require(!out.size && json.get(i, "state") == "uploaded" &&
                json.get(i, "browser_download_url") == "https://github.com" + out.downloadPath(), invalid_json);
        require(decimal(json.get(i, "size", JSMN_PRIMITIVE), max_download, out.size) && out.size, invalid_json);
        auto digest = json.get(i, "digest");
        require(digest.size() == 71 && digest.substr(0,7) == "sha256:" &&
                digest.find_first_not_of("0123456789abcdef", 7) == string_view::npos,
                "This release has no usable SHA-256 checksum.");
        out.sha256 = digest.substr(7);
    }
    require(out.size != 0, "The latest release has no matching Windows build yet.");
    return out;
}

static string lower(string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

static bool safePath(string_view path) {
    if (path.size() > 200) return false;
    for (;;) {
        auto slash = path.find('/');
        auto leaf = path.substr(0, slash);
        if (leaf.empty() || leaf.back() == '.' || leaf.back() == ' ' || leaf.front() == ' ' ||
            leaf.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-+ ()") != string_view::npos)
            return false;
        auto name = lower(string(leaf.substr(0, leaf.find('.'))));
        if (!name.empty() && name.back() == ' ') return false;
        if (name == "con" || name == "prn" || name == "aux" || name == "nul" ||
            (name.size() == 4 && (name.substr(0,3) == "com" || name.substr(0,3) == "lpt") &&
             name[3] >= '0' && name[3] <= '9')) return false;
        if (slash == string_view::npos) return true;
        path.remove_prefix(slash + 1);
    }
}

// Release-owned files only. The installer cannot target a ROM, save, settings,
// a downloaded mod, a tool executable, or a user's custom launcher profile.
static bool owned(const string& name) {
    if (!safePath(name)) return false;
    static const std::set<string> names = {
        app,"VERSION","LICENSE","LICENSE.txt","LICENSE.md","CHANGELOG.md","README.txt",
        "SOURCE_REVISIONS","START HERE.txt","BUILD_INFO.json","mods/preloaded/packages/.gitkeep",
        "launcher_assets/dread.xm","launcher_assets/MUSIC.txt","launcher_assets/PLAYER-LICENSE.txt",
        "launcher_assets/CLICK.wav","launcher_assets/SELECT.wav","launcher_assets/RETURN.wav",
        "launcher_assets/GOOD.wav","launcher_assets/WRONG.wav","launcher_assets/CHATRECEIVE.wav",
        "launcher_assets/CHATSEND.wav"
    };
    if (names.count(name)) return true;
    const auto slash = name.rfind('/');
    if (slash == string::npos) return false;
    const auto leaf = name.substr(slash + 1);
    auto dot = leaf.rfind('.');
    const auto ext = dot == string::npos ? "" : lower(leaf.substr(dot));
    if (name.rfind("assets/",0) == 0)
        return ext == ".ttf" || ext == ".otf" || ext == ".png" || ext == ".tga" || ext == ".txt";
    if (name.rfind("licenses/",0) == 0)
        return ext == ".md" || ext == ".txt" || ext.empty() || ext == ".rst" || ext == ".license";
    if (name.rfind("mods/preloaded/packages/doom.",0) == 0 && leaf == "manifest.toml") {
        const auto parent = name.substr(0, slash);
        const auto v = parent.rfind('/');
        Version version;
        return std::count(name.begin(), name.end(), '/') == 5 && numeric(parent.substr(v+1), version);
    }
    return false;
}

static constexpr const char* bad_zip = "This ZIP is damaged or is not a compatible DoomSNESRecomp release.";
static uint16_t u16(const Bytes& b, size_t p) {
    require(p <= b.size() && b.size() - p >= 2, bad_zip);
    return uint16_t(b[p] | (uint16_t(b[p + 1]) << 8));
}
static uint32_t u32(const Bytes& b, size_t p) {
    return u16(b,p) | (uint32_t(u16(b,p+2)) << 16);
}

static void checkExe(const Bytes& image) {
    require(image.size() > 1024 && u16(image,0) == 0x5a4d, bad_zip);
    size_t pe = u32(image,60);
    require(pe < image.size() - 96 && u32(image,pe) == 0x4550 &&
            u16(image,pe+4) == (sizeof(void*) == 8 ? 0x8664 : 0x14c) &&
            u16(image,pe+24) == (sizeof(void*) == 8 ? 0x20b : 0x10b) &&
            u16(image,pe+92) == 2, "The update does not match your Windows architecture.");
}

static Bytes inflateEntry(const uint8_t* src, unsigned packed, unsigned size, unsigned method) {
    if (method == 0) {
        require(size == packed, bad_zip);
        return Bytes(src, src + size);
    }
    require(method == 8, bad_zip);
    Bytes dst(size + 1);
    z_stream z{};
    z.next_in = const_cast<Bytef*>(src);
    z.avail_in = packed;
    z.next_out = dst.data();
    z.avail_out = size + 1;
    require(inflateInit2(&z, -MAX_WBITS) == Z_OK, bad_zip);
    const int result = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    require(result == Z_STREAM_END && z.total_out == size && z.total_in == packed, bad_zip);
    dst.resize(size);
    return dst;
}

static void validateRelease(const Release& release, std::vector<File>& files) {
    bool exe = false, version = false, music = false, assets = false;
    for (const auto& file : files) {
        const auto& name = file.name;
        const auto& data = file.data;
        if (name == app) { checkExe(data); exe=true; }
        if (name == "VERSION") {
            string s(data.begin(),data.end());
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
            require(s == release.version, "The downloaded package version does not match the release.");
            version=true;
        }
        if (name == "launcher_assets/dread.xm") music = data.size() >= 80 &&
            string_view((const char*)data.data(),17) == "Extended Module: ";
        if (name == "assets/img/logo1.png") assets = data.size() > 8;
    }
    require(exe && version && music && assets, bad_zip);
    // Leave the original program in place until the other files are ready.
    std::stable_partition(files.begin(), files.end(), [](const File& file){return file.name != app;});
}

std::vector<File> readInstalledRelease(const Release& release, Bytes catalog,
                                       const ReadFileData& readFile) {
    // The V1.0 helper already validated the GitHub digest and ZIP. Verify the
    // individual files again before copying them out of its new directory.
    const string text(catalog.begin(),catalog.end());
    Json manifest(text);
    const int list = manifest.field(0,"files",JSMN_ARRAY);
    require(manifest.get(0,"release") == release.stem() &&
            manifest.tokens[list].size > 0 && manifest.tokens[list].size < 4096,bad_zip);
    std::vector<File> files;
    files.push_back({inventory,std::move(catalog)});
    std::set<string> seen{lower(inventory)};
    size_t budget = 256 * 1024 * 1024 - text.size();
    for (size_t i = list+1; i < manifest.tokens.size() &&
         manifest.tokens[i].start < manifest.tokens[list].end; ++i) {
        if (manifest.tokens[i].parent != list) continue;
        string name(manifest.get(int(i),"path"));
        require(owned(name) && seen.insert(lower(name)).second,bad_zip);
        const auto limit = std::min<size_t>(budget,80 * 1024 * 1024);
        auto data = readFile(name,limit);
        require(data.size() <= limit && hash(data) == manifest.get(int(i),"sha256"),
                "A release file changed after extraction. Your original installation was kept.");
        budget -= data.size();
        files.push_back({std::move(name),std::move(data)});
    }
    validateRelease(release,files);
    return files;
}

// Accept the single-root, ordinary (non-ZIP64) archives produced by the
// release scripts. Never pass an archive path to an OS extraction command.
std::vector<File> unpack(const Release& release, const Bytes& b) {
    require(release.size == b.size() && b.size() <= max_download && b.size() >= 22 &&
            hash(b) == release.sha256, "The update failed its SHA-256 or size check. No files were replaced.");
    Version v;
    require(numeric(release.version, v), bad_zip);
    const auto root = release.stem() + "/";
    const size_t end = b.size() - 22;
    require(u32(b,end) == 0x06054b50 && !u16(b,end+20) && !u32(b,end+4), bad_zip);
    const unsigned count = u16(b,end+10);
    require(count >= 2 && count <= 4096 && u16(b,end+8) == count, bad_zip);
    const size_t central = u32(b,end+16);
    require(central <= end && u32(b,end+12) == end - central, bad_zip);
    size_t cursor = central;
    size_t budget = 256 * 1024 * 1024;
    std::set<string> seen;
    std::vector<File> files;
    for (unsigned i = 0; i < count; ++i) {
        const size_t c = cursor;
        require(c <= end && end-c >= 46 && u32(b,c) == 0x02014b50, bad_zip);
        const unsigned n = u16(b,c+28), method = u16(b,c+10), flags = u16(b,c+8);
        const uint32_t attrs = u32(b,c+38), mode = (attrs >> 16) & 0170000;
        require(!u16(b,c+34) && !(flags & ~0x080e) && !(attrs & 0x400) &&
                (!mode || mode == 0100000 || mode == 0040000), bad_zip);
        cursor += 46 + n + u16(b,c+30) + u16(b,c+32);
        require(cursor <= end && n > 0 && n <= 256, bad_zip);
        string name((const char*)b.data()+c+46,n);
        const size_t local = u32(b,c+42);
        require(local <= central && central-local >= 30 && u32(b,local) == 0x04034b50 &&
                u16(b,local+6) == flags && u16(b,local+8) == method && u16(b,local+26) == n, bad_zip);
        const size_t start = local + 30 + n + u16(b,local+28);
        const unsigned packed = u32(b,c+20), size = u32(b,c+24);
        require(start <= central && packed <= central - start &&
                name.compare(0, n, (const char*)b.data()+local+30,n) == 0, bad_zip);
        if (!(flags & 8))
            require(u32(b,local+14) == u32(b,c+16) && u32(b,local+18) == packed && u32(b,local+22) == size, bad_zip);
        std::replace(name.begin(), name.end(), '\\', '/');
        require(name.rfind(root,0) == 0, bad_zip);
        name.erase(0,root.size());
        if (name.empty()) { require(!size, bad_zip); continue; }
        if (name.back() == '/') {
            name.pop_back();
            require(!size && safePath(name), bad_zip);
            continue;
        }
        require(mode != 0040000 && owned(name) && seen.insert(lower(name)).second,
                "The release contains an unexpected file or duplicate path. Nothing was installed.");
        require(size <= budget && size <= 80 * 1024 * 1024, bad_zip);
        budget -= size;
        auto data = inflateEntry(b.data()+start,packed,size,method);
        require(crc32(0, data.data(), size) == u32(b,c+16), bad_zip);
        files.push_back({name, std::move(data)});
    }
    require(cursor == end,bad_zip);
    auto info = std::find_if(files.begin(),files.end(),[](const File& f){return f.name == inventory;});
    if (info != files.end()) {
        std::map<string,Bytes> contents;
        for (auto& f : files) if (f.name != inventory) contents.emplace(f.name,std::move(f.data));
        auto checked = readInstalledRelease(release,std::move(info->data),[&](const string& name,size_t){
            auto it = contents.find(name);
            require(it != contents.end(),bad_zip);
            Bytes bytes = std::move(it->second);
            contents.erase(it);
            return bytes;
        });
        require(contents.empty(),bad_zip);
        return checked;
    }
    validateRelease(release,files);
    return files;
}
} // namespace doom_update
