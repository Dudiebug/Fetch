// One blocking HTTPS request over WinHTTP, loaded from System32 on the first call so the DLL imports nothing new
// (tools/check_dll.py). Fetch's own copy (it never refers to HSMMod), for the online database (online.cpp); call it from a
// worker thread, never the game thread. Added here: `sink`, which takes a 2xx answer's body as it comes (a download), and
// `complete`, so a body cut short is told from a whole one.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace hsm::net {
struct HttpRequest {
    std::wstring method = L"GET", host, path, headers;   // headers: "Name: value" lines joined by \r\n, or empty
    std::wstring agent;                                  // User-Agent
    std::string body;
    uint16_t port = 443;
    bool secure = true;                                  // false only for a local relay (127.0.0.1), for testing
    size_t maxBody = 65536;                              // the answer is read up to this many bytes, the rest dropped
    unsigned timeoutMs = 60000;                          // sending and receiving; resolving and connecting take 10 s
    bool followRedirects = true;                         // false: a 3xx comes back as it is, with its Location
    std::function<bool(const char*, size_t)> sink;       // set: a 2xx body goes here, not into body (maxBody not applied); false stops
};

struct HttpResponse {
    enum class Fail : uint8_t { None, Unavailable, NoConnection, Timeout, Certificate, Unreachable, Other } fail = Fail::None;
    unsigned status = 0;      // HTTP status when fail == None
    unsigned winError = 0;    // Other: GetLastError()
    bool sent = false;        // the request and its body went out (WinHttpSendRequest returned), so the server may have acted on it
    std::string location;     // followRedirects == false and a 3xx: the Location header when it is plain ASCII, else empty
    std::string body;
    bool complete = false;    // the body was read to its end (not cut short by the connection, maxBody or the sink)
};

HttpResponse Http(const HttpRequest& req);
std::wstring Wide(const std::string& utf8);
}  // namespace hsm::net
