// Build-only Windows helper. Never execute the downloaded asset.
// WinHTTP uses the OS trust store; no TLS exceptions or credential prompts.
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

constexpr wchar_t assetUrl[] = L"https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.06/yt-dlp.exe";
constexpr char expectedSha256[] = "ac8abef21e2c2a6a341cff7969b05497aad40390b22beb5ab1bd1cdcf8792df5";
constexpr DWORD expectedLength = 23634477;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Internet {
    HINTERNET handle;
    Internet(HINTERNET h) : handle(h) { require(h != nullptr, "WinHTTP setup failed"); }
    Internet(const Internet&) = delete;
    Internet& operator=(const Internet&) = delete;
    ~Internet() { WinHttpCloseHandle(handle); }
    operator HINTERNET() const { return handle; }
};

std::wstring RedirectLocation(HINTERNET response) {
    DWORD length = 0;
    WinHttpQueryHeaders(response, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                        WINHTTP_NO_OUTPUT_BUFFER, &length, WINHTTP_NO_HEADER_INDEX);
    require(GetLastError()==ERROR_INSUFFICIENT_BUFFER && length>2 && length<32768, "Bad redirect");
    std::wstring target(length/sizeof(wchar_t), L'\0');
    require(WinHttpQueryHeaders(response, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                target.data(), &length, WINHTTP_NO_HEADER_INDEX), "Redirect read failed");
    target.resize(length/sizeof(wchar_t));
    require(!target.empty() && target.find(L'\0')==std::wstring::npos, "Empty redirect");
    return target;
}

std::vector<unsigned char> DownloadPinned() {
    Internet session(WinHttpOpen(L"BeatSling Setup/0.1.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    require(WinHttpSetTimeouts(session, 15000, 20000, 20000, 30000), "Could not set timeouts");
    std::wstring url(assetUrl);
    const auto start = GetTickCount64();
    for (int hop=0; hop<5; ++hop) {
        URL_COMPONENTS parts{};
        parts.dwStructSize=sizeof(parts);
        parts.dwSchemeLength=parts.dwHostNameLength=parts.dwUrlPathLength=
            parts.dwExtraInfoLength=parts.dwUserNameLength=parts.dwPasswordLength=DWORD(-1);
        require(WinHttpCrackUrl(url.data(), static_cast<DWORD>(url.size()), 0, &parts), "Invalid URL");
        require(parts.nScheme==INTERNET_SCHEME_HTTPS && parts.nPort==443 &&
                !parts.dwUserNameLength && !parts.dwPasswordLength, "Rejected non-HTTPS redirect");
        const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        require(host==L"github.com" || host==L"release-assets.githubusercontent.com" ||
                host==L"objects.githubusercontent.com", "Redirect outside GitHub release hosts");
        std::wstring requestPath(parts.lpszUrlPath, parts.dwUrlPathLength);
        if (parts.dwExtraInfoLength>0) requestPath.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
        Internet connection(WinHttpConnect(session, host.c_str(), 443, 0));
        Internet request(WinHttpOpenRequest(connection, L"GET", requestPath.c_str(), nullptr,
                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        DWORD never=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        require(WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never)),
                "Could not disable automatic redirects");
        DWORD disabled=WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES;
        require(WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)),
                "Could not disable authentication and cookies");
        require(WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0), "GitHub connection failed");
        require(WinHttpReceiveResponse(request, nullptr), "Could not receive GitHub response");
        DWORD status=0, size=sizeof(status);
        require(WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX),
                "Unknown HTTP status");
        if (status==301 || status==302 || status==303 || status==307 || status==308) {
            url=RedirectLocation(request);
            continue;
        }
        require(status==200, "GitHub asset returned a non-success status");
        DWORD advertised=0;
        size=sizeof(advertised);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &advertised, &size, WINHTTP_NO_HEADER_INDEX))
            require(advertised==expectedLength, "Incorrect advertised asset length");
        std::vector<unsigned char> bytes;
        bytes.reserve(expectedLength);
        std::array<unsigned char,65536> buffer{};
        for (;;) {
            require(GetTickCount64()-start<180000, "GitHub download timed out");
            DWORD read=0;
            require(WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &read),
                    "GitHub asset read failed");
            if (!read) break;
            require(bytes.size()+read<=expectedLength, "GitHub asset exceeded pinned length");
            bytes.insert(bytes.end(), buffer.data(), buffer.data()+read);
        }
        require(bytes.size()==expectedLength, "Downloaded asset has wrong size");
        return bytes;
    }
    throw std::runtime_error("Too many GitHub redirects");
}

int hex(char c) {
    return c>='0'&&c<='9' ? c-'0' : c-'a'+10;
}

bool HasPinnedHash(const std::vector<unsigned char>& bytes) {
    BCRYPT_ALG_HANDLE alg=nullptr;
    BCRYPT_HASH_HANDLE hash=nullptr;
    std::array<unsigned char,32> digest{};
    if (BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    bool ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
    ok=ok && BCryptHashData(hash,const_cast<PUCHAR>(bytes.data()),static_cast<ULONG>(bytes.size()),0)>=0;
    ok=ok && BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0)>=0;
    if(hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg,0);
    if(!ok) return false;
    for(std::size_t i=0;i<digest.size();++i)
        if(digest[i]!=16*hex(expectedSha256[2*i])+hex(expectedSha256[2*i+1])) return false;
    return true;
}

void WriteVerified(const std::vector<unsigned char>& bytes) {
    auto h=CreateFileW(L"yt-dlp.ready",GENERIC_WRITE,0,nullptr,CREATE_NEW,
                       FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH,nullptr);
    require(h!=INVALID_HANDLE_VALUE,"Temporary output could not be created");
    DWORD wrote=0;
    const bool ok=WriteFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&wrote,nullptr) &&
                  wrote==bytes.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if(!ok) DeleteFileW(L"yt-dlp.ready");
    require(ok,"Could not write verified asset to temporary storage");
}

int wmain(int argc, wchar_t**) {
    if (argc!=1) return 2;
    try {
        const auto bytes = DownloadPinned();
        require(HasPinnedHash(bytes), "GitHub asset SHA-256 did not match");
        WriteVerified(bytes);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}
