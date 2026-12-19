#include "web_server.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using Sock = SOCKET;
static void closeSock(Sock s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <csignal>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using Sock = int;
constexpr Sock INVALID_SOCKET = -1;
static void closeSock(Sock s) { close(s); }
#endif

namespace pf {
namespace {
std::string urlDecode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && std::isxdigit((unsigned char)s[i + 1]) && std::isxdigit((unsigned char)s[i + 2])) {
            o += char(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2;
        } else o += s[i];
    }
    return o;
}
std::string header(const std::string& head, const std::string& name) {       // name kucuk harf
    for (size_t p = head.find("\r\n"); p != std::string::npos && p + 2 < head.size(); p = head.find("\r\n", p + 2)) {
        const size_t a = p + 2, c = head.find(':', a), e = head.find("\r\n", a);
        if (c == std::string::npos || c > e) continue;
        std::string k = head.substr(a, c - a);
        for (char& ch : k) ch = char(std::tolower((unsigned char)ch));
        if (k == name) { const size_t v = head.find_first_not_of(' ', c + 1); return v < e ? head.substr(v, e - v) : ""; }
    }
    return "";
}
bool isLocal(std::string h) {          // "localhost:8090", "http://127.0.0.1:8090"
    if (h.rfind("http://", 0) == 0) h = h.substr(7);
    h = h.substr(0, h.find(':'));
    return h == "localhost" || h == "127.0.0.1";
}
const char* mime(const std::string& p) {
    auto ends = [&](const char* e) { const size_t n = std::strlen(e); return p.size() >= n && p.compare(p.size() - n, n, e) == 0; };
    return ends(".html") ? "text/html; charset=utf-8" : ends(".css") ? "text/css; charset=utf-8" : ends(".js") ? "text/javascript; charset=utf-8"
         : ends(".svg") ? "image/svg+xml" : ends(".json") ? "application/json; charset=utf-8" : "application/octet-stream";
}
void sendAll(Sock s, const std::string& d) {
    for (size_t o = 0; o < d.size();) {
        const int n = int(::send(s, d.data() + o, int(d.size() - o), 0));
        if (n <= 0) return;
        o += size_t(n);
    }
}
Response staticFile(const std::string& root, std::string path) {
    if (path == "/") path = "/index.html";
    if (path.find("..") != std::string::npos || path.find('\\') != std::string::npos || path.find(':') != std::string::npos) return {400, "text/plain", "gecersiz yol"};
    std::ifstream f(root + path, std::ios::binary);
    if (!f) return {404, "text/plain; charset=utf-8", "bulunamadı: " + path};
    return {200, mime(path), std::string(std::istreambuf_iterator<char>(f), {})};
}
void handle(Sock s, const std::string& root, const Handler& api) {
    std::string in; char buf[8192]; size_t he = std::string::npos;
    while ((he = in.find("\r\n\r\n")) == std::string::npos && in.size() < 32768) {
        const int n = int(::recv(s, buf, sizeof buf, 0));
        if (n <= 0) { closeSock(s); return; }
        in.append(buf, size_t(n));
    }
    Response r;
    if (he == std::string::npos) r = {400, "text/plain", "istek cok buyuk"};
    else {
        const std::string head = in.substr(0, he + 2);
        Request q; const size_t a = head.find(' '), b = head.find(' ', a + 1);
        const size_t len = size_t(std::atol(header(head, "content-length").c_str()));
        if (a == std::string::npos || b == std::string::npos || len > 262144) r = {400, "text/plain", "gecersiz istek"};
        else {
            q.method = head.substr(0, a);
            const std::string url = head.substr(a + 1, b - a - 1);
            const size_t qm = url.find('?');
            q.path = urlDecode(url.substr(0, qm));
            if (qm != std::string::npos) for (size_t p = qm + 1; p < url.size();) {
                size_t e = url.find('&', p); if (e == std::string::npos) e = url.size();
                const std::string kv = url.substr(p, e - p); const size_t eq = kv.find('=');
                q.query[urlDecode(kv.substr(0, eq))] = eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
                p = e + 1;
            }
            q.body = in.substr(he + 4);
            while (q.body.size() < len) { const int n = int(::recv(s, buf, sizeof buf, 0)); if (n <= 0) break; q.body.append(buf, size_t(n)); }
            // Baska sitelerin tarayici uzerinden bu sunucuya komut gondermesini engeller.
            const std::string origin = header(head, "origin");
            if (!isLocal(header(head, "host")) || (!origin.empty() && !isLocal(origin))) r = {403, "text/plain", "yalnizca yerel erisim"};
            else if (q.path.rfind("/api/", 0) == 0) r = api(q);
            else r = staticFile(root, q.path);
        }
    }
    const char* st = r.status == 200 ? "OK" : r.status == 404 ? "Not Found" : r.status == 403 ? "Forbidden" : "Bad Request";
    sendAll(s, "HTTP/1.1 " + std::to_string(r.status) + " " + st + "\r\nContent-Type: " + r.type + "\r\nContent-Length: " + std::to_string(r.body.size()) +
               "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + r.body);
#ifdef _WIN32
    shutdown(s, SD_SEND);
#else
    shutdown(s, SHUT_WR);
#endif
    closeSock(s);
}
}  // namespace

int Request::num(const std::string& k, int d) const { auto i = query.find(k); return i == query.end() || i->second.empty() ? d : std::atoi(i->second.c_str()); }

int serve(int port, const std::string& root, const Handler& api, const std::function<void(const std::string&)>& onReady) {
#ifdef _WIN32
    WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return 1;
#else
    std::signal(SIGPIPE, SIG_IGN);
#endif
    Sock ls = INVALID_SOCKET; int p = port;
    for (; p < port + 10; ++p) {
        ls = ::socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
#ifdef _WIN32
        setsockopt(ls, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&one), sizeof one);
#else
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(uint16_t(p)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::bind(ls, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && ::listen(ls, 32) == 0) break;
        closeSock(ls); ls = INVALID_SOCKET;
    }
    if (ls == INVALID_SOCKET) { std::cerr << "Bos port bulunamadi (" << port << "-" << port + 9 << ")\n"; return 1; }
    onReady("http://127.0.0.1:" + std::to_string(p));
    static std::mutex mu;
    const Handler guarded = [&api](const Request& q) { std::lock_guard<std::mutex> g(mu); return api(q); };
    for (;;) {
        const Sock c = ::accept(ls, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
#ifdef _WIN32
        DWORD to = 5000;
#else
        timeval to{5, 0};
#endif
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&to), sizeof to);
        std::thread([c, root, guarded] { handle(c, root, guarded); }).detach();
    }
}
}  // namespace pf
