// Yalnizca bu bilgisayardan erisilen (127.0.0.1) kucuk HTTP/1.1 sunucusu.
#pragma once
#include <functional>
#include <map>
#include <string>

namespace pf {
struct Request { std::string method, path, body; std::map<std::string, std::string> query; 
    std::string get(const std::string& k, const std::string& d = "") const { auto i = query.find(k); return i == query.end() ? d : i->second; }
    int num(const std::string& k, int d = 0) const;
};
struct Response { int status = 200; std::string type = "application/json; charset=utf-8", body; };
using Handler = std::function<Response(const Request&)>;

// /api/ istekleri handler'a, digerleri webRoot altindaki dosyalara gider. Basariliysa donmez.
// onReady, dinlenen adresle bir kez cagrilir. Port doluysa sonraki 10 port denenir.
int serve(int port, const std::string& webRoot, const Handler& api, const std::function<void(const std::string&)>& onReady);
}  // namespace pf
