#ifdef DOOM_UPDATE_CURL
#define CURL_STATICLIB
#include <curl/curl.h>
#include "doom_update_http.h"
#include <memory>
#include <stdexcept>

namespace doom_update {
namespace {
struct Sink {
    size_t limit;
    std::atomic<int>* progress;
    Bytes data;
    static size_t write(char* block, size_t unit, size_t count, void* context) noexcept {
        auto& sink = *static_cast<Sink*>(context);
        if (!unit || count > (sink.limit - sink.data.size()) / unit) return 0;
        const size_t size = unit * count;
        try {
            sink.data.insert(sink.data.end(), block, block + size);
            if (sink.progress) sink.progress->store(int(sink.data.size() * 100ULL / sink.limit));
            return size;
        } catch (...) { return 0; }
    }
};

static void check(CURLcode code) {
    if (code != CURLE_OK)
        throw std::runtime_error(std::string("Could not retrieve the release from GitHub. ") +
                                 curl_easy_strerror(code));
}
static Bytes get(std::string url, size_t limit, std::atomic<int>* progress) {
    static const CURLcode init = curl_global_init(CURL_GLOBAL_DEFAULT);
    check(init);
    for (unsigned hop = 0; hop <= 3; ++hop) {
        // Only the asset request may redirect. Re-check the actual resolved
        // origin before every hop and never send a login token or cookies.
        const bool trusted = progress ?
            url.rfind("https://github.com/", 0) == 0 ||
            url.rfind("https://release-assets.githubusercontent.com/", 0) == 0 ||
            url.rfind("https://objects.githubusercontent.com/", 0) == 0 ||
            url.rfind("https://github-releases.githubusercontent.com/", 0) == 0 :
            url.rfind("https://api.github.com/", 0) == 0;
        if (!trusted || url.size() > 8192)
            throw std::runtime_error("GitHub redirected the request to an unexpected address.");
        std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> request(curl_easy_init(),curl_easy_cleanup);
        if (!request) throw std::runtime_error("Could not initialize the release check.");
        CURL* h = request.get();
        Sink sink{limit, progress, {}};
        if (progress) sink.data.reserve(limit);
        check(curl_easy_setopt(h,CURLOPT_URL,url.c_str()));
        check(curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"https"));
        check(curl_easy_setopt(h,CURLOPT_DISALLOW_USERNAME_IN_URL,1L));
        check(curl_easy_setopt(h,CURLOPT_USERAGENT,"DoomSNESRecomp-Update/1"));
        check(curl_easy_setopt(h,CURLOPT_SSL_OPTIONS,long(CURLSSLOPT_NATIVE_CA)));
        check(curl_easy_setopt(h,CURLOPT_SSL_VERIFYPEER,1L));
        check(curl_easy_setopt(h,CURLOPT_SSL_VERIFYHOST,2L));
        check(curl_easy_setopt(h,CURLOPT_SSLVERSION,long(CURL_SSLVERSION_TLSv1_2)));
        check(curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,8L));
        check(curl_easy_setopt(h,CURLOPT_TIMEOUT,progress ? 180L : 18L));
        check(curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,64L));
        check(curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,15L));
        check(curl_easy_setopt(h,CURLOPT_MAXFILESIZE_LARGE,curl_off_t(limit)));
        check(curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,&Sink::write));
        check(curl_easy_setopt(h,CURLOPT_WRITEDATA,&sink));
        check(curl_easy_perform(h));
        long status = 0;
        check(curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status));
        if (status == 200) return std::move(sink.data);
        if (progress && (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)) {
            char* next = nullptr;
            check(curl_easy_getinfo(h,CURLINFO_REDIRECT_URL,&next));
            if (!next) break;
            url = next;
            continue;
        }
        if (status == 403 || status == 429)
            throw std::runtime_error("GitHub is limiting requests. Please try again later.");
        throw std::runtime_error("GitHub could not provide this release. (HTTP "+std::to_string(status)+")");
    }
    throw std::runtime_error("GitHub redirected the download too many times.");
}
#else
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include "doom_update_http.h"
#include <algorithm>
#include <memory>
#include <stdexcept>

namespace doom_update {
namespace {
using Web = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
using std::wstring;
static void check(BOOL ok) {
    if (!ok) {
        const auto code = GetLastError();
        throw std::runtime_error("Could not reach GitHub securely. Check your connection and try again. (Windows error " +
                                 std::to_string(code) + ")");
    }
}

static Bytes get(const std::string& address, size_t limit, std::atomic<int>* progress) {
    Web session(WinHttpOpen(L"DoomSNESRecomp-Update/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                           WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    check(session != nullptr);
    check(WinHttpSetTimeouts(session.get(), 6000, 8000, 8000, 15000));
    // Ask for TLS 1.2 explicitly on systems whose WinHTTP defaults predate it.
    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
    protocols |= WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif
    if (!WinHttpSetOption(session.get(),WINHTTP_OPTION_SECURE_PROTOCOLS,&protocols,sizeof(protocols))) {
        protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        check(WinHttpSetOption(session.get(),WINHTTP_OPTION_SECURE_PROTOCOLS,&protocols,sizeof(protocols)));
    }
    const ULONGLONG deadline = GetTickCount64() + (progress ? 300000 : 30000);
    wstring url(address.begin(), address.end());
    for (unsigned hop = 0; hop <= 3; ++hop) {
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof(parts);
        parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
        parts.dwUserNameLength = parts.dwPasswordLength = DWORD(-1);
        check(WinHttpCrackUrl(url.c_str(), 0, 0, &parts));
        wstring host(parts.lpszHostName,parts.dwHostNameLength);
        bool trusted = progress
            ? host == L"github.com" || host == L"release-assets.githubusercontent.com" ||
              host == L"objects.githubusercontent.com" || host == L"github-releases.githubusercontent.com"
            : host == L"api.github.com";
        if (!trusted || parts.nScheme != INTERNET_SCHEME_HTTPS || parts.nPort != 443 ||
            parts.dwUserNameLength || parts.dwPasswordLength || !parts.dwUrlPathLength)
            throw std::runtime_error("GitHub redirected the request to an unexpected address.");
        wstring path(parts.lpszUrlPath,parts.dwUrlPathLength);
        if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo,parts.dwExtraInfoLength);
        Web connection(WinHttpConnect(session.get(),host.c_str(),443,0), WinHttpCloseHandle);
        check(connection != nullptr);
        Web request(WinHttpOpenRequest(connection.get(),L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE),
                    WinHttpCloseHandle);
        check(request != nullptr);
        // A public release request never uses a personal client certificate.
        check(WinHttpSetOption(request.get(),WINHTTP_OPTION_CLIENT_CERT_CONTEXT,
                               WINHTTP_NO_CLIENT_CERT_CONTEXT,0));
        DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        check(WinHttpSetOption(request.get(),WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects)));
        DWORD disable = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
        check(WinHttpSetOption(request.get(),WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable)));
        const wchar_t* headers = progress ? L"Accept: application/octet-stream\r\n"
                                          : L"Accept: application/vnd.github+json\r\n";
        check(WinHttpSendRequest(request.get(),headers,DWORD(-1),WINHTTP_NO_REQUEST_DATA,0,0,0));
        check(WinHttpReceiveResponse(request.get(),nullptr));
        DWORD status = 0, bytes = sizeof(status);
        check(WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                  WINHTTP_HEADER_NAME_BY_INDEX,&status,&bytes,WINHTTP_NO_HEADER_INDEX));
        if (progress && (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)) {
            wchar_t destination[8192];
            bytes = sizeof(destination);
            check(WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_LOCATION,WINHTTP_HEADER_NAME_BY_INDEX,
                                      destination,&bytes,WINHTTP_NO_HEADER_INDEX));
            url.assign(destination,bytes/sizeof(wchar_t));
            continue;
        }
        if (status != 200) {
            if (status == 403 || status == 429)
                throw std::runtime_error("GitHub is limiting requests. Please try again later.");
            throw std::runtime_error("GitHub could not provide this release. (HTTP "+std::to_string(status)+")");
        }
        Bytes data;
        if (progress) data.reserve(limit);
        uint8_t block[65536];
        for (;;) {
            if (GetTickCount64() > deadline) throw std::runtime_error("The GitHub request timed out.");
            DWORD read = 0;
            check(WinHttpReadData(request.get(),block,sizeof(block),&read));
            if (!read) return data;
            if (read > limit - data.size()) throw std::runtime_error("The GitHub response is larger than expected.");
            data.insert(data.end(), block, block + read);
            if (progress) progress->store(int(data.size() * 100ULL / limit));
        }
    }
    throw std::runtime_error("GitHub redirected the download too many times.");
}
#endif
} // namespace

Release checkGitHub(const std::string& installed) {
    auto data = get(std::string("https://api.github.com") + repo + "/releases/latest",max_metadata,nullptr);
    return latest(std::string(data.begin(),data.end()),installed);
}
Bytes downloadGitHub(const Release& release, std::atomic<int>& percent) {
    return get("https://github.com" + release.downloadPath(),release.size,&percent);
}
} // namespace doom_update
