// The online recording database (fetch.dudiebug.net), the pure part: reading the server's JSON, its cards and limits, the
// name a downloaded recording gets in Clones/, and the text the menu shows. The host (Fetch/src/online.cpp) does the HTTP,
// the files and the threads. Server side: services/fetchdb (service.py card(), server.py /v1/info).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "util/hsm_sha256.h"

namespace hsm::clone::online {

// The four letters shown in game while a browser sign-in waits; Steam's return page shows the same ones and asks the player
// to confirm only if they match, so a sign-in link someone else made cannot hand them the account (service.py sign_in_code).
inline std::string SignInCode(const std::string& nonce) {
    static const char kLetters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    const Sha256Digest d = Sha256Of(reinterpret_cast<const uint8_t*>(nonce.data()), nonce.size());
    std::string s;
    for (int i = 0; i < 4; ++i) s.push_back(kLetters[d[i] % 32]);
    return s;
}

// ---- a small JSON reader: what the server sends (json.dumps, ASCII with \u escapes), nothing more ----
struct Json {
    enum Type : uint8_t { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json* get(const std::string& k) const {
        if (type != Obj) return nullptr;
        for (const auto& [key, v] : obj) if (key == k) return &v;
        return nullptr;
    }
    std::string text(const std::string& k, const std::string& def = "") const {
        const Json* v = get(k);
        return v && v->type == Str ? v->str : def;
    }
    double number(const std::string& k, double def = 0) const {
        const Json* v = get(k);
        return v && v->type == Num ? v->num : def;
    }
    bool flag(const std::string& k) const {
        const Json* v = get(k);
        return v && v->type == Bool && v->b;
    }
    std::vector<std::string> texts(const std::string& k) const {
        std::vector<std::string> out;
        if (const Json* v = get(k); v && v->type == Arr)
            for (const Json& e : v->arr) if (e.type == Str) out.push_back(e.str);
        return out;
    }
};

namespace json_detail {
constexpr int kMaxDepth = 32;
struct Reader {
    const char* p;
    const char* e;
    void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p; }
    bool lit(const char* s) {
        const char* q = p;
        for (; *s; ++s, ++q) if (q >= e || *q != *s) return false;
        p = q;
        return true;
    }
    static void utf8(std::string& o, uint32_t c) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | (c >> 6)); o += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { o += char(0xE0 | (c >> 12)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
        else { o += char(0xF0 | (c >> 18)); o += char(0x80 | ((c >> 12) & 0x3F)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
    }
    bool hex4(uint32_t& v) {
        if (e - p < 4) return false;
        v = 0;
        for (int i = 0; i < 4; ++i, ++p) {
            const char c = *p;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool string(std::string& o) {
        if (p >= e || *p != '"') return false;
        ++p;
        while (p < e) {
            const char c = *p++;
            if (c == '"') return true;
            if (uint8_t(c) < 0x20) return false;
            if (c != '\\') { o += c; continue; }
            if (p >= e) return false;
            switch (*p++) {
                case '"': o += '"'; break;
                case '\\': o += '\\'; break;
                case '/': o += '/'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'n': o += '\n'; break;
                case 'r': o += '\r'; break;
                case 't': o += '\t'; break;
                case 'u': {
                    uint32_t c1;
                    if (!hex4(c1)) return false;
                    if (c1 >= 0xD800 && c1 < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                        const char* back = p;
                        p += 2;
                        uint32_t c2;
                        if (hex4(c2) && c2 >= 0xDC00 && c2 < 0xE000) c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                        else p = back;
                    }
                    if (c1 >= 0xD800 && c1 < 0xE000) c1 = 0xFFFD;   // a lone surrogate
                    utf8(o, c1);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool number(double& v) {
        const char* s = p;
        if (p < e && *p == '-') ++p;
        bool digits = false;
        while (p < e && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-')) { digits = true; ++p; }
        if (!digits) return false;
        const std::string t(s, p);
        char* end = nullptr;
        v = std::strtod(t.c_str(), &end);
        return end && *end == 0;
    }
    bool value(Json& j, int depth) {
        if (depth > kMaxDepth) return false;
        ws();
        if (p >= e) return false;
        const char c = *p;
        if (c == '{') {
            j.type = Json::Obj;
            ++p; ws();
            if (p < e && *p == '}') { ++p; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!string(k)) return false;
                ws();
                if (p >= e || *p++ != ':') return false;
                Json v;
                if (!value(v, depth + 1)) return false;
                j.obj.emplace_back(std::move(k), std::move(v));
                ws();
                if (p >= e) return false;
                if (*p == ',') { ++p; continue; }
                if (*p == '}') { ++p; return true; }
                return false;
            }
        }
        if (c == '[') {
            j.type = Json::Arr;
            ++p; ws();
            if (p < e && *p == ']') { ++p; return true; }
            for (;;) {
                Json v;
                if (!value(v, depth + 1)) return false;
                j.arr.push_back(std::move(v));
                ws();
                if (p >= e) return false;
                if (*p == ',') { ++p; continue; }
                if (*p == ']') { ++p; return true; }
                return false;
            }
        }
        if (c == '"') { j.type = Json::Str; return string(j.str); }
        if (lit("true")) { j.type = Json::Bool; j.b = true; return true; }
        if (lit("false")) { j.type = Json::Bool; j.b = false; return true; }
        if (lit("null")) { j.type = Json::Null; return true; }
        if (lit("NaN") || lit("Infinity") || lit("-Infinity")) { j.type = Json::Num; return true; }   // json.dumps allows them
        j.type = Json::Num;
        return number(j.num);
    }
};
}  // namespace json_detail

inline bool ParseJson(const std::string& s, Json& out) {
    out = Json{};
    json_detail::Reader r{s.data(), s.data() + s.size()};
    if (!r.value(out, 0)) { out = Json{}; return false; }
    r.ws();
    if (r.p != r.e) { out = Json{}; return false; }
    return true;
}

// For a JSON body the mod sends.
inline std::string JsonQuote(const std::string& s) {
    std::string o = "\"";
    for (const char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (uint8_t(c) < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", unsigned(uint8_t(c))); o += b; }
                else o += c;
        }
    }
    return o + "\"";
}

// For a query string value (UTF-8 in, %XX out).
inline std::string UrlEncode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (const char ch : s) {
        const uint8_t c = uint8_t(ch);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') o += char(c);
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}

// ---- what the server sends ----
struct Card {
    std::string id, name, description, uploader, weapon, sha256, fileName;
    std::vector<std::string> tags;
    double minutes = 0, hitsPerMin = 0;
    uint32_t kills = 0, deaths = 0, downloads = 0, likes = 0;
    uint64_t size = 0;
    int64_t created = 0, updated = 0;
    bool liked = false, mine = false, hidden = false;
    bool photo = false;   // the uploader set a photo of their fighter (GET /v1/recordings/<id>/photo)
    std::vector<std::string> mods;   // the mods its armour and weapons come from (the server reads the recording's kit); empty: none seen
};

inline uint64_t Count(double v) { return v > 0 && v < 1e15 ? uint64_t(v) : 0; }

// A card is usable when it has an id, a name and a sha256 to check the download against.
inline bool ParseCard(const Json& j, Card& c) {
    if (j.type != Json::Obj) return false;
    c = Card{};
    c.id = j.text("id");
    c.name = j.text("name");
    c.description = j.text("description");
    c.uploader = j.text("uploader", "Player");
    c.weapon = j.text("weapon");
    c.sha256 = j.text("sha256");
    c.fileName = j.text("file_name");
    c.tags = j.texts("tags");
    c.minutes = j.number("minutes");
    c.hitsPerMin = j.number("hits_per_min");
    c.kills = uint32_t(Count(j.number("kills")));
    c.deaths = uint32_t(Count(j.number("deaths")));
    c.downloads = uint32_t(Count(j.number("downloads")));
    c.likes = uint32_t(Count(j.number("likes")));
    c.size = Count(j.number("size"));
    c.created = int64_t(Count(j.number("created")));
    c.updated = int64_t(Count(j.number("updated")));
    c.liked = j.flag("liked");
    c.mine = j.flag("mine");
    c.hidden = j.flag("hidden");
    c.photo = j.flag("photo");
    c.mods = j.texts("mods");
    if (c.mods.size() > 16) c.mods.resize(16);
    if (c.id.empty() || c.id.size() > 64 || c.name.empty() || c.sha256.size() != 64) return false;
    for (const char ch : c.id)
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) return false;
    return true;
}

// GET /v1/recordings and /v1/me: {"recordings": [...], "more": bool}. Cards that do not read are left out.
inline bool ParseCards(const Json& j, std::vector<Card>& out, bool* more = nullptr) {
    out.clear();
    const Json* list = j.get("recordings");
    if (!list || list->type != Json::Arr) return false;
    for (const Json& e : list->arr) {
        Card c;
        if (ParseCard(e, c)) out.push_back(std::move(c));
    }
    if (more) *more = j.flag("more");
    return true;
}

struct Info {
    std::vector<std::string> tags, reasons;
    uint32_t maxTags = 3, maxName = 32, maxDescription = 200;
    uint64_t maxUpload = 100ull << 20, piece = 8ull << 20, maxPhoto = 1ull << 20;
};

// GET /v1/info. What it leaves out keeps the default.
inline bool ParseInfo(const Json& j, Info& i) {
    if (j.type != Json::Obj) return false;
    i = Info{};
    i.tags = j.texts("tags");
    i.reasons = j.texts("reasons");
    if (const uint64_t v = Count(j.number("max_tags")); v && v <= 16) i.maxTags = uint32_t(v);
    if (const uint64_t v = Count(j.number("max_name")); v && v <= 256) i.maxName = uint32_t(v);
    if (const uint64_t v = Count(j.number("max_description")); v && v <= 4096) i.maxDescription = uint32_t(v);
    if (const uint64_t v = Count(j.number("max_upload")); v) i.maxUpload = v;
    if (const uint64_t v = Count(j.number("max_photo")); v >= 4096 && v <= (16ull << 20)) i.maxPhoto = v;
    if (const uint64_t v = Count(j.number("piece")); v >= 4096 && v <= (64ull << 20)) i.piece = v;
    return !i.tags.empty();
}

struct Me {
    std::string steamid, persona;
    uint32_t uploadsLeft = 0;
    uint64_t bytesLeft = 0;
    uint64_t stored = 0, storedMax = 0;   // what their listings take on the server, of what they may (5 GB)
    std::vector<Card> recordings;
};
inline bool ParseMe(const Json& j, Me& m) {
    if (j.type != Json::Obj) return false;
    m = Me{};
    m.steamid = j.text("steamid");
    m.persona = j.text("persona", "Player");
    m.uploadsLeft = uint32_t(Count(j.number("uploads_left")));
    m.bytesLeft = Count(j.number("bytes_left"));
    m.stored = Count(j.number("stored"));
    m.storedMax = Count(j.number("stored_max"));
    ParseCards(j, m.recordings);
    return !m.steamid.empty();
}

// The player's message for a refused call: the server's {"error"} word for word, else a plain one for the status.
inline std::string ErrorOf(int status, const std::string& body) {
    Json j;
    if (ParseJson(body, j)) {
        const std::string e = j.text("error");
        if (!e.empty()) return e.size() > 200 ? e.substr(0, 200) : e;
    }
    if (status == 401) return "Sign in again";
    if (status == 404) return "It is not there any more";
    if (status == 413) return "It is too big";
    if (status == 429) return "Too many tries; wait a bit";
    if (status >= 500) return "The server had a problem; try again later";
    if (status == 0) return "fetch.dudiebug.net cannot be reached";
    return "The server said no (" + std::to_string(status) + ")";
}

// ---- files ----
// What a downloaded recording is called in Clones/: the card's name, in the characters a clone name may hold (the menu's
// Rename takes the same), at most kMaxName. Taken already: "<name>_<uploader>", then "<name>_2", "_3"...
inline std::string SafeName(const std::string& s, size_t max = 32) {
    std::string o;
    for (const char c : s) {
        if (o.size() >= max) break;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') o += c;
        else if (c == ' ' && !o.empty() && o.back() != ' ') o += c;
    }
    while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
    static const char* reserved[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "LPT1", "LPT2", "LPT3"};
    for (const char* r : reserved) {
        std::string u = o;
        for (char& c : u) if (c >= 'a' && c <= 'z') c = char(c - 32);
        if (u == r) { o += "_"; break; }
    }
    return o;
}
inline std::string DownloadName(const Card& c, const std::function<bool(const std::string&)>& taken, size_t max = 32) {
    std::string base = SafeName(c.name, max);
    if (base.empty()) base = "Online";
    if (!taken(base)) return base;
    const std::string who = SafeName(c.uploader, max);
    if (!who.empty()) {
        const std::string n = SafeName(base.substr(0, max > who.size() + 1 ? max - who.size() - 1 : 0) + "_" + who, max);
        if (!n.empty() && !taken(n)) return n;
    }
    for (int i = 2; i < 1000; ++i) {
        const std::string tail = "_" + std::to_string(i);
        const std::string n = base.substr(0, max - tail.size()) + tail;
        if (!taken(n)) return n;
    }
    return "";
}

// The upload's pieces: [offset, offset+length) from `received` on.
inline uint64_t PieceLength(uint64_t size, uint64_t received, uint64_t piece) {
    return received >= size ? 0 : (size - received < piece ? size - received : piece);
}

// ---- text ----
inline std::string Megabytes(uint64_t b) {
    char t[32];
    if (b < (1ull << 20)) std::snprintf(t, sizeof t, "%llu KB", (unsigned long long)((b + 1023) >> 10));
    else std::snprintf(t, sizeof t, "%.1f MB", double(b) / double(1 << 20));
    return t;
}
// A card's line in the list: "Name - uploader".
inline std::string CardTitle(const Card& c) { return c.name + " - " + c.uploader; }
// Under it: "Two-handed sword, 12.5 min, 4 kills / 2 deaths, 3.1 hits/min, Aggressive Kicker, 5 likes, 10 gets".
inline std::string CardDetail(const Card& c) {
    char t[160];
    std::snprintf(t, sizeof t, "%s, %.1f min, %u kills / %u deaths, %.1f hits/min", c.weapon.empty() ? "Fists" : c.weapon.c_str(),
                  c.minutes, c.kills, c.deaths, c.hitsPerMin);
    std::string s = t;
    if (!c.tags.empty()) {
        s += ",";
        for (const std::string& g : c.tags) s += " " + g;
    }
    s += ", " + std::to_string(c.likes) + (c.likes == 1 ? " like" : " likes");
    s += ", " + std::to_string(c.downloads) + (c.downloads == 1 ? " get" : " gets");
    return s;
}
// Asked before a recording over the limit is shared.
inline std::string TrimQuestion(uint64_t size, uint32_t dropped, uint32_t plays, uint64_t limit) {
    return "This recording is " + Megabytes(size) + "; the most it takes is " + Megabytes(limit) + ". Share it without its " +
           std::to_string(dropped) + " oldest of " + std::to_string(plays) + (plays == 1 ? " fight" : " fights") +
           "? Your own file stays as it is.";
}

// ---- what the player has shared: Clones/online/shared.txt, one JSON object a line ----
// Kept so Fetch knows which listing a recording in Clones/ went to. With autoUpdate (the Share page's "Keep it updated"), a
// recording that has grown since it was shared is shared again over the same listing (finish?replace=<id>), with the same
// name, description and tags, without its oldest fights when it is over the limit (the player said yes to that when they
// ticked the box). Their own file is never changed.
struct Shared {
    std::string id, recording;            // the listing; the recording's name in Clones/ (no .hsmclone)
    std::string name, description;
    std::vector<std::string> tags;
    bool autoUpdate = false;
    uint64_t size = 0;                    // the local file's size when last shared
    int64_t at = 0;                       // when (unix seconds)
};
constexpr int64_t kAutoUpdateGap = 6 * 3600;   // at most once every 6 hours a listing: the server allows 10 uploads a day

inline std::string FormatShared(const Shared& e) {
    std::string t = "[";
    for (size_t i = 0; i < e.tags.size(); ++i) t += (i ? ", " : "") + JsonQuote(e.tags[i]);
    t += "]";
    return "{\"id\": " + JsonQuote(e.id) + ", \"recording\": " + JsonQuote(e.recording) + ", \"name\": " + JsonQuote(e.name) +
           ", \"description\": " + JsonQuote(e.description) + ", \"tags\": " + t + ", \"auto\": " + (e.autoUpdate ? "true" : "false") +
           ", \"size\": " + std::to_string(e.size) + ", \"at\": " + std::to_string(e.at) + "}";
}
inline bool ParseShared(const std::string& line, Shared& e) {
    Json j;
    if (!ParseJson(line, j) || j.type != Json::Obj) return false;
    e = Shared{};
    e.id = j.text("id");
    e.recording = j.text("recording");
    e.name = j.text("name");
    e.description = j.text("description");
    e.tags = j.texts("tags");
    e.autoUpdate = j.flag("auto");
    e.size = Count(j.number("size"));
    e.at = int64_t(Count(j.number("at")));
    if (e.id.empty() || e.id.size() > 64 || e.recording.empty() || SafeName(e.recording, 64) != e.recording || e.name.empty()) return false;
    for (const char ch : e.id)
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) return false;
    return true;
}
// The whole file: bad lines are left out, a later line for the same listing wins.
inline std::vector<Shared> ParseSharedFile(const std::string& text) {
    std::vector<Shared> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t nl = text.find('\n', at);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(at, nl - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        Shared e;
        if (ParseShared(line, e)) {
            bool seen = false;
            for (Shared& o : out) if (o.id == e.id) { o = e; seen = true; }
            if (!seen) out.push_back(e);
        }
        at = nl + 1;
    }
    return out;
}
inline std::string FormatSharedFile(const std::vector<Shared>& list) {
    std::string s;
    for (const Shared& e : list) s += FormatShared(e) + "\n";
    return s;
}
// Shared or shared again: the entry for that listing replaced (a recording shared twice keeps both listings).
inline void PutShared(std::vector<Shared>& list, const Shared& e) {
    for (Shared& o : list) if (o.id == e.id) { o = e; return; }
    list.push_back(e);
}
inline bool DropShared(std::vector<Shared>& list, const std::string& id) {
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].id == id) { list.erase(list.begin() + std::ptrdiff_t(i)); return true; }
    return false;
}
inline const Shared* SharedFor(const std::vector<Shared>& list, const std::string& recording) {
    for (const Shared& e : list) if (e.recording == recording) return &e;
    return nullptr;
}
// Share it again now? Only with the box ticked, once the file has grown (more fighting in it), and not within the gap.
inline bool UpdateDue(const Shared& e, uint64_t fileSize, int64_t now, int64_t gap = kAutoUpdateGap) {
    return e.autoUpdate && fileSize > e.size && now - e.at >= gap;
}

}  // namespace hsm::clone::online
