// Kucuk JSON yazici (yalnizca uretim; uygulama girdileri sorgu parametreleriyle alir).
#pragma once
#include <cmath>
#include <cstdio>
#include <string>
#include <type_traits>

namespace pf {
class Json {
public:
    Json& obj() { return open('{'); }
    Json& arr() { return open('['); }
    Json& end() { s_ += stack_.back() == '{' ? '}' : ']'; stack_.pop_back(); comma_ = true; return *this; }
    Json& key(const std::string& k) { sep(); quote(k); s_ += ':'; comma_ = false; return *this; }
    Json& val(const std::string& v) { sep(); quote(v); comma_ = true; return *this; }
    Json& val(const char* v) { return val(std::string(v)); }
    Json& val(bool v) { return raw(v ? "true" : "false"); }
    Json& val(double v) {
        if (!std::isfinite(v)) return raw("null");
        char b[40]; std::snprintf(b, sizeof b, "%.6g", v); 
        if (std::fabs(v) >= 1e6 && std::fabs(v) < 1e15) std::snprintf(b, sizeof b, "%.1f", v);
        return raw(b);
    }
    template <class T, std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool>, int> = 0>
    Json& val(T v) { return raw(std::to_string(v)); }
    Json& raw(const std::string& v) { sep(); s_ += v; comma_ = true; return *this; }
    template <class T> Json& kv(const std::string& k, const T& v) { return key(k).val(v); }
    const std::string& str() const { return s_; }
private:
    Json& open(char c) { sep(); s_ += c; stack_ += c; comma_ = false; return *this; }
    void sep() { if (comma_) s_ += ','; comma_ = false; }
    void quote(const std::string& v) {
        s_ += '"';
        for (unsigned char c : v) {
            if (c == '"' || c == '\\') { s_ += '\\'; s_ += char(c); }
            else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); s_ += b; }
            else s_ += char(c);
        }
        s_ += '"';
    }
    std::string s_, stack_;
    bool comma_ = false;
};
}  // namespace pf
