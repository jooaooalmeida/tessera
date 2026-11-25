// Tessera image fetching: pictures from the web on background threads. Windows uses WinHTTP; other
// systems run curl directly (posix_spawn with an argument list, never a shell, so nothing in a URL
// can become a command). An app can bring its own fetcher (image::set_fetcher). Only URLs that pass
// check_image_url() get this far: https (or http when allowed), no spaces or control characters.
#include "internal.h"

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// the single-header build undefined these after an earlier windows.h (style/fonts.cpp); winhttp.h needs them
#ifndef near
#define near
#endif
#ifndef far
#define far
#endif
#include <winhttp.h>
#undef near
#undef far
#if defined(_MSC_VER)
#pragma comment(lib, "winhttp.lib")
#endif
#else
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace ts {

bool check_image_url(const std::string& url, bool allow_http, std::string* error) {
    auto fail = [&](const char* why) { if (error) *error = why; return false; };
    if (url.size() > 2048) return fail("the URL is too long");
    bool https = url.rfind("https://", 0) == 0, http = url.rfind("http://", 0) == 0;
    if (!https && !(allow_http && http)) return fail(allow_http ? "only http and https URLs are fetched" : "only https URLs are fetched");
    size_t host = url.find("://") + 3;
    if (host >= url.size() || url[host] == '/' || url[host] == '?' || url[host] == '#') return fail("the URL has no host");
    for (unsigned char ch : url)
        if (ch <= 0x20 || ch == 0x7F || ch == '"' || ch == '\\' || ch == '<' || ch == '>' || ch == '`') return fail("the URL has characters that aren't allowed in one");
    return true;
}

namespace {

struct FetchJob { std::string url; std::function<void(std::vector<uint8_t>, std::string)> done; };

// The queue of fetches, shared by the worker threads: global (not in the Tessera context), since a
// fetch may finish after Tessera shuts down; its result is then simply dropped by the receiver.
struct FetchQueue {
    std::mutex m;
    std::deque<FetchJob> jobs;
    int running = 0;
};
FetchQueue& fetch_queue() { static FetchQueue* q = new FetchQueue(); return *q; }   // never destroyed: threads may outlive statics

std::vector<uint8_t> fetch_builtin(const std::string& url, const image::Options& o, std::string& error) {
    std::vector<uint8_t> out;
#if defined(_WIN32)
    std::wstring wurl(url.begin(), url.end());   // the URL is ASCII (checked)
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256], path[2048];
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    uc.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { error = "the URL can't be read"; return out; }
    std::wstring object(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.lpszExtraInfo && uc.dwExtraInfoLength) object.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    bool secure = uc.nScheme == INTERNET_SCHEME_HTTPS;
    HINTERNET s = WinHttpOpen(L"Tessera", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = s ? WinHttpConnect(s, std::wstring(uc.lpszHostName, uc.dwHostNameLength).c_str(), uc.nPort, 0) : nullptr;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", object.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (r) {
        WinHttpSetTimeouts(r, o.timeout_ms, o.timeout_ms, o.timeout_ms, o.timeout_ms);
        if (!o.allow_http) {   // no redirect from https to http
            DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
            WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy);
        }
    }
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD status = 0, len = sizeof status;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX);
        if (status != 200) error = "the server answered " + std::to_string(status);
        else {
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(r, &avail) && avail > 0) {
                size_t at = out.size();
                if (at + avail > o.max_bytes) { error = "the picture is larger than the download limit"; out.clear(); break; }
                out.resize(at + avail);
                DWORD got = 0;
                if (!WinHttpReadData(r, out.data() + at, avail, &got)) { error = "the download broke off"; out.clear(); break; }
                out.resize(at + got);
            }
        }
    } else error = "can't reach the server";
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
#else
    // curl, run directly with an argument list (no shell). Its own limits back up ours.
    const char* curl = access("/usr/bin/curl", X_OK) == 0 ? "/usr/bin/curl" : access("/usr/local/bin/curl", X_OK) == 0 ? "/usr/local/bin/curl" : nullptr;
    if (!curl) { error = "curl isn't installed (set your own fetcher with ts::image::set_fetcher)"; return out; }
    std::string secs = std::to_string(std::max(1, o.timeout_ms / 1000)), maxb = std::to_string(o.max_bytes);
    const char* proto = o.allow_http ? "=https,http" : "=https";
    std::vector<const char*> argv = {"curl", "-sS", "-f", "-L", "--max-redirs", "5", "--proto", proto, "--proto-redir", proto,
                                     "--max-time", secs.c_str(), "--max-filesize", maxb.c_str(), "-A", "Tessera", url.c_str(), nullptr};
    int fds[2];
    if (pipe(fds) != 0) { error = "can't start curl"; return out; }
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
    posix_spawn_file_actions_addclose(&fa, fds[0]);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", 1 /* O_WRONLY */, 0);
    pid_t pid = 0;
    int rc = posix_spawn(&pid, curl, &fa, nullptr, (char* const*)argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    close(fds[1]);
    if (rc != 0) { close(fds[0]); error = "can't start curl"; return out; }
    unsigned char buf[16384];
    for (;;) {
        ssize_t n = read(fds[0], buf, sizeof buf);
        if (n <= 0) break;
        if (out.size() + (size_t)n > o.max_bytes) { error = "the picture is larger than the download limit"; out.clear(); kill(pid, SIGTERM); break; }
        out.insert(out.end(), buf, buf + n);
    }
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (error.empty() && (!WIFEXITED(st) || WEXITSTATUS(st) != 0)) { error = "the download failed"; out.clear(); }
#endif
    if (error.empty() && out.empty()) error = "the server sent nothing";
    return out;
}

void fetch_worker() {
    FetchQueue& q = fetch_queue();
    for (;;) {
        FetchJob job;
        {
            std::lock_guard<std::mutex> lock(q.m);
            if (q.jobs.empty()) { q.running--; return; }
            job = std::move(q.jobs.front());
            q.jobs.pop_front();
        }
        image::Options o = image_fetch_options();
        image::Fetcher custom = image_fetcher();
        if (custom) {
            // the app's fetcher may answer later, from any thread; the size limit still applies
            size_t max_bytes = o.max_bytes;
            auto done = job.done;
            custom(job.url, [done, max_bytes](std::vector<uint8_t> bytes, std::string error) {
                if (error.empty() && bytes.size() > max_bytes) { bytes.clear(); error = "the picture is larger than the download limit"; }
                done(std::move(bytes), std::move(error));
            });
        } else {
            std::string error;
            std::vector<uint8_t> bytes = fetch_builtin(job.url, o, error);
            job.done(std::move(bytes), std::move(error));
        }
    }
}

} // namespace

void fetch_image_bytes(const std::string& url, std::function<void(std::vector<uint8_t>, std::string)> done) {
    FetchQueue& q = fetch_queue();
    bool start = false;
    {
        std::lock_guard<std::mutex> lock(q.m);
        q.jobs.push_back({url, std::move(done)});
        if (q.running < std::max(1, image_fetch_options().max_parallel)) { q.running++; start = true; }
    }
    if (start) std::thread(fetch_worker).detach();
}

} // namespace ts
