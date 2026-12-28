#include "Http.h"
#include <windows.h>
#include <wininet.h>
#include <mutex>
#include <set>

namespace {

std::mutex          s_mu;
std::set<HINTERNET> s_active;          // open sessions; whoever removes one closes it
bool                s_stopped = false;

HINTERNET OpenSession() {
    std::lock_guard<std::mutex> lk(s_mu);
    if (s_stopped) return nullptr;
    HINTERNET h = InternetOpenA("CastAway/1.0", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (h) s_active.insert(h);
    return h;
}

// Returns true if we still own the session, false if Shutdown() closed it.
bool ReleaseSession(HINTERNET h) {
    std::lock_guard<std::mutex> lk(s_mu);
    return s_active.erase(h) > 0;
}

} // namespace

void Http::Init() {
    std::lock_guard<std::mutex> lk(s_mu);
    s_stopped = false;
}

bool Http::IsStopped() {
    std::lock_guard<std::mutex> lk(s_mu);
    return s_stopped;
}

void Http::Shutdown() {
    std::set<HINTERNET> toClose;
    {
        std::lock_guard<std::mutex> lk(s_mu);
        s_stopped = true;
        toClose.swap(s_active);
    }
    // Closing the session makes any blocked call on it fail immediately.
    for (HINTERNET h : toClose) InternetCloseHandle(h);
}

Http::Response Http::Get(const std::string& url) {
    Response r;
    HINTERNET session = OpenSession();
    if (!session) return r;

    DWORD timeoutMs = 15000;
    InternetSetOptionA(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeoutMs, sizeof(timeoutMs));
    InternetSetOptionA(session, INTERNET_OPTION_SEND_TIMEOUT,    &timeoutMs, sizeof(timeoutMs));
    InternetSetOptionA(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof(timeoutMs));

    HINTERNET req = InternetOpenUrlA(session, url.c_str(), nullptr, 0,
        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_SECURE, 0);
    bool complete = false;
    if (req) {
        DWORD status = 0, len = sizeof(status);
        HttpQueryInfoA(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &len, nullptr);
        char  buf[8192];
        DWORD read = 0;
        BOOL  ok;
        while ((ok = InternetReadFile(req, buf, sizeof(buf), &read)) && read > 0)
            r.body.append(buf, read);
        complete = ok != FALSE;
        r.status = (int)status;
    }

    if (ReleaseSession(session)) {
        if (req) InternetCloseHandle(req);
        InternetCloseHandle(session);
    } else {
        complete = false;             // cancelled; handles are already closed
    }
    if (!complete) return Response{}; // never hand back a truncated body
    return r;
}
