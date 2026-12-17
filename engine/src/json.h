// Small JSON value: state, settings, storcli output and the web API (same as UPS Insight).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

class Json {
public:
    enum Type { Null, Bool, Num, Str, Arr, Obj };

    Json() : t_(Null) {}
    Json(bool b) : t_(Bool), n_(b ? 1 : 0) {}
    Json(int v) : t_(Num), n_(v), isInt_(true) {}
    Json(unsigned v) : t_(Num), n_(v), isInt_(true) {}
    Json(long v) : t_(Num), n_((double)v), isInt_(true) {}
    Json(long long v) : t_(Num), n_((double)v), isInt_(true) {}
    Json(unsigned long v) : t_(Num), n_((double)v), isInt_(true) {}
    Json(unsigned long long v) : t_(Num), n_((double)v), isInt_(true) {}
    Json(double v) : t_(Num), n_(v), isInt_(false) {}
    Json(const char* s) : t_(Str), s_(s ? s : "") {}
    Json(const std::string& s) : t_(Str), s_(s) {}

    static Json array() { Json j; j.t_ = Arr; return j; }
    static Json object() { Json j; j.t_ = Obj; return j; }

    Type type() const { return t_; }
    bool isNull() const { return t_ == Null; }
    bool isObject() const { return t_ == Obj; }
    bool isArray() const { return t_ == Arr; }
    bool isString() const { return t_ == Str; }
    bool isNumber() const { return t_ == Num; }
    bool isBool() const { return t_ == Bool; }

    // typed getters with defaults
    bool b(bool d = false) const { return t_ == Bool ? n_ != 0 : (t_ == Num ? n_ != 0 : d); }
    double num(double d = 0) const { return t_ == Num ? n_ : (t_ == Bool ? n_ : d); }
    long long i(long long d = 0) const { return (t_ == Num || t_ == Bool) ? (long long)n_ : d; }
    const std::string& str() const { static const std::string e; return t_ == Str ? s_ : e; }
    std::string str(const std::string& d) const { return t_ == Str ? s_ : d; }

    // object access
    Json& operator[](const std::string& k) {
        if (t_ != Obj) { *this = object(); }
        for (auto& kv : o_) if (kv.first == k) return kv.second;
        o_.emplace_back(k, Json());
        return o_.back().second;
    }
    const Json& get(const std::string& k) const {
        static const Json nul;
        if (t_ == Obj) for (auto& kv : o_) if (kv.first == k) return kv.second;
        return nul;
    }
    void erase(const std::string& k) {
        if (t_ != Obj) return;
        for (auto it = o_.begin(); it != o_.end(); ++it) if (it->first == k) { o_.erase(it); return; }
    }
    bool has(const std::string& k) const {
        if (t_ == Obj) for (auto& kv : o_) if (kv.first == k) return true;
        return false;
    }
    const std::deque<std::pair<std::string, Json>>& items() const { return o_; }

    // array access
    void push(const Json& v) { if (t_ != Arr) *this = array(); a_.push_back(v); }
    size_t size() const { return t_ == Arr ? a_.size() : (t_ == Obj ? o_.size() : 0); }
    const Json& at(size_t i) const { static const Json nul; return (t_ == Arr && i < a_.size()) ? a_[i] : nul; }
    Json& at(size_t i) { return a_[i]; }
    const std::vector<Json>& elems() const { return a_; }

    std::string dump(int indent = -1) const { std::string out; write(out, indent, 0); return out; }

    static Json parse(const std::string& text, bool* ok = nullptr) {
        const char* p = text.c_str();
        const char* e = p + text.size();
        bool good = true;
        Json v = parseValue(p, e, good, 0);
        skipWs(p, e);
        if (p != e) good = false;
        if (ok) *ok = good;
        return good ? v : Json();
    }

    static void escape(std::string& out, const std::string& s) {
        out += '"';
        for (unsigned char c : s) {
            switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
                else out += (char)c;
            }
        }
        out += '"';
    }

private:
    void write(std::string& out, int indent, int depth) const {
        auto nl = [&](int d) { if (indent >= 0) { out += '\n'; out.append((size_t)(indent * d), ' '); } };
        switch (t_) {
        case Null: out += "null"; break;
        case Bool: out += n_ != 0 ? "true" : "false"; break;
        case Num: {
            char b[40];
            if (isInt_ || (n_ == (double)(long long)n_ && n_ > -9e15 && n_ < 9e15)) snprintf(b, sizeof b, "%lld", (long long)n_);
            else snprintf(b, sizeof b, "%.6g", n_);
            out += b;
            break;
        }
        case Str: escape(out, s_); break;
        case Arr:
            out += '[';
            for (size_t i = 0; i < a_.size(); i++) { if (i) out += ','; nl(depth + 1); a_[i].write(out, indent, depth + 1); }
            if (!a_.empty()) nl(depth);
            out += ']';
            break;
        case Obj:
            out += '{';
            for (size_t i = 0; i < o_.size(); i++) {
                if (i) out += ',';
                nl(depth + 1);
                escape(out, o_[i].first);
                out += indent >= 0 ? ": " : ":";
                o_[i].second.write(out, indent, depth + 1);
            }
            if (!o_.empty()) nl(depth);
            out += '}';
            break;
        }
    }

    static void skipWs(const char*& p, const char* e) { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }

    static void appendUtf8(std::string& s, unsigned cp) {
        if (cp < 0x80) s += (char)cp;
        else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
        else { s += (char)(0xF0 | (cp >> 18)); s += (char)(0x80 | ((cp >> 12) & 0x3F)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    }

    static bool parseString(const char*& p, const char* e, std::string& out) {
        if (p >= e || *p != '"') return false;
        p++;
        while (p < e && *p != '"') {
            if (*p == '\\') {
                if (++p >= e) return false;
                switch (*p) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    if (e - p < 5) return false;
                    char h[5] = {p[1], p[2], p[3], p[4], 0};
                    unsigned cp = (unsigned)strtoul(h, nullptr, 16);
                    p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && e - p >= 7 && p[1] == '\\' && p[2] == 'u') {
                        char l[5] = {p[3], p[4], p[5], p[6], 0};
                        unsigned lo = (unsigned)strtoul(l, nullptr, 16);
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        p += 6;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: out += *p;
                }
                p++;
            } else {
                out += *p++;
            }
        }
        if (p >= e) return false;
        p++;
        return true;
    }

    static Json parseValue(const char*& p, const char* e, bool& ok, int depth) {
        skipWs(p, e);
        if (p >= e || depth > 32) { ok = false; return Json(); }
        if (*p == '{') {
            Json o = object();
            p++;
            skipWs(p, e);
            if (p < e && *p == '}') { p++; return o; }
            while (ok) {
                skipWs(p, e);
                std::string k;
                if (!parseString(p, e, k)) { ok = false; break; }
                skipWs(p, e);
                if (p >= e || *p != ':') { ok = false; break; }
                p++;
                o[k] = parseValue(p, e, ok, depth + 1);
                skipWs(p, e);
                if (p < e && *p == ',') { p++; continue; }
                if (p < e && *p == '}') { p++; break; }
                ok = false;
            }
            return o;
        }
        if (*p == '[') {
            Json a = array();
            p++;
            skipWs(p, e);
            if (p < e && *p == ']') { p++; return a; }
            while (ok) {
                a.push(parseValue(p, e, ok, depth + 1));
                skipWs(p, e);
                if (p < e && *p == ',') { p++; continue; }
                if (p < e && *p == ']') { p++; break; }
                ok = false;
            }
            return a;
        }
        if (*p == '"') {
            std::string s;
            if (!parseString(p, e, s)) ok = false;
            return Json(s);
        }
        if (e - p >= 4 && !strncmp(p, "true", 4)) { p += 4; return Json(true); }
        if (e - p >= 5 && !strncmp(p, "false", 5)) { p += 5; return Json(false); }
        if (e - p >= 4 && !strncmp(p, "null", 4)) { p += 4; return Json(); }
        char* end = nullptr;
        double d = strtod(p, &end);
        if (end == p || end > e) { ok = false; return Json(); }
        bool isInt = true;
        for (const char* q = p; q < end; q++) if (*q == '.' || *q == 'e' || *q == 'E') isInt = false;
        p = end;
        Json n(d);
        n.isInt_ = isInt;
        return n;
    }

    Type t_;
    double n_ = 0;
    bool isInt_ = false;
    std::string s_;
    std::vector<Json> a_;
    // a deque: a reference to a member stays valid when another member is added (x["a"] = x.get("b"))
    std::deque<std::pair<std::string, Json>> o_;
};
