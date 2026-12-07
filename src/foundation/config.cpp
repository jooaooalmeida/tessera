// Tessera configs.
//
// Binary format (version 1), smallest-first by design:
//   varint  version
//   u8      crc8 of everything after this byte (catches truncated or mangled pastes)
//   entry*  only settings that differ from their defaults
// entry:
//   u24 LE  (hash21(path) << 3) | type
//   payload by type:
//     0 false, 1 true            (no payload)
//     2 number                   varint(zigzag(q) << 2 | d), value = q / 10^d, d in 0..3
//     3 f32                      4 bytes LE (numbers that don't fit the decimal form)
//     4 colour                   RGBA8, 4 bytes
//     5 keybind                  varint((key | mods << 16) << 2 | mode), mods = Ctrl 1, Shift 2, Alt 4, Super 8
//     6 vec2                     two numbers (type 2 payloads)
//     7 bytes                    varint length + UTF-8 (lists: entries joined by '\n')
// Types are self-describing, so unknown keys (settings removed in a later build) are skipped.
// Text form (clipboard) is base85 (Z85 alphabet) of the same bytes.
#include "internal.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace ts {

static const uint32_t kFormatVersion = 1;
static bool g_only_new = false;   // first-frame pass: only touch settings registered after init()
static const char* kExt = ".tcfg";
static const char* kThemeExt = ".ttheme";

// ---------------------------------------------------------------------------------------------
// Codec
// ---------------------------------------------------------------------------------------------
static uint8_t crc8(const uint8_t* d, size_t n) {
    uint8_t c = 0;
    for (size_t i = 0; i < n; i++) {
        c ^= d[i];
        for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x07) : (uint8_t)(c << 1);
    }
    return c;
}

static void put_varint(std::vector<uint8_t>& o, uint64_t v) {
    while (v >= 0x80) { o.push_back((uint8_t)(v | 0x80)); v >>= 7; }
    o.push_back((uint8_t)v);
}
static uint64_t zigzag(int64_t v) { return ((uint64_t)v << 1) ^ (uint64_t)(v >> 63); }
static int64_t unzigzag(uint64_t v) { return (int64_t)(v >> 1) ^ -(int64_t)(v & 1); }
static size_t varint_len(uint64_t v) { size_t n = 1; while (v >= 0x80) { v >>= 7; n++; } return n; }

// Smallest exact decimal form of a float, or false if it needs raw f32.
static bool decimal_form(float f, uint64_t& out) {
    if (!std::isfinite(f)) return false;
    double m = 1.0;
    for (int d = 0; d <= 3; d++, m *= 10.0) {
        double q = std::round((double)f * m);
        if (std::fabs(q) > 1e15) return false;
        if ((float)(q / m) == f) { out = (zigzag((int64_t)q) << 2) | (uint64_t)d; return true; }
    }
    return false;
}

static void put_number(std::vector<uint8_t>& o, float f) {
    uint64_t v;
    if (decimal_form(f, v)) put_varint(o, v);
    else put_varint(o, 0);   // unreachable for vec2 in practice; keeps the stream valid
}

static uint32_t mods_bits(int mods) {
    return ((mods & ImGuiMod_Ctrl) ? 1u : 0u) | ((mods & ImGuiMod_Shift) ? 2u : 0u) | ((mods & ImGuiMod_Alt) ? 4u : 0u) | ((mods & ImGuiMod_Super) ? 8u : 0u);
}
static int mods_from_bits(uint32_t b) {
    return ((b & 1) ? ImGuiMod_Ctrl : 0) | ((b & 2) ? ImGuiMod_Shift : 0) | ((b & 4) ? ImGuiMod_Alt : 0) | ((b & 8) ? ImGuiMod_Super : 0);
}

static void put_bytes(std::vector<uint8_t>& o, const std::string& t) { put_varint(o, t.size()); o.insert(o.end(), t.begin(), t.end()); }

static void put_entry(std::vector<uint8_t>& o, Setting& s, const Value& v) {
    auto head = [&](uint32_t type) {
        uint32_t k = (s.key << 3) | type;
        o.push_back((uint8_t)k); o.push_back((uint8_t)(k >> 8)); o.push_back((uint8_t)(k >> 16));
    };
    switch (s.kind) {
    case Kind::Bool: head(v.b ? 1 : 0); break;
    case Kind::Int: head(2); put_varint(o, zigzag(v.i) << 2); break;
    case Kind::Mask: head(2); put_varint(o, zigzag((int64_t)v.m) << 2); break;
    case Kind::Float: {
        uint64_t d;
        if (decimal_form(v.f, d) && varint_len(d) < 4) { head(2); put_varint(o, d); }
        else { head(3); uint32_t u; memcpy(&u, &v.f, 4); for (int i = 0; i < 4; i++) o.push_back((uint8_t)(u >> (8 * i))); }
        break;
    }
    case Kind::Color: {
        head(4);
        ImU32 u = ImGui::ColorConvertFloat4ToU32(v.c);   // ABGR in memory order RGBA
        for (int i = 0; i < 4; i++) o.push_back((uint8_t)(u >> (8 * i)));
        break;
    }
    case Kind::Key: {
        head(5);
        uint64_t code = ((uint64_t)v.k.key & 0xFFFF) | ((uint64_t)mods_bits(v.k.mods) << 16);
        put_varint(o, (code << 2) | (uint64_t)v.k.mode);
        break;
    }
    case Kind::Vec2: {
        ImVec2 p(std::round(v.v.x * 10.f) / 10.f, std::round(v.v.y * 10.f) / 10.f);
        head(6); put_number(o, p.x); put_number(o, p.y);
        break;
    }
    case Kind::Text: head(7); put_bytes(o, v.s); break;
    case Kind::List: head(7); put_bytes(o, value_to_text(v)); break;
    case Kind::Curve: {   // bytes: varint(x * 1000), varint(y * 1000) per point
        std::vector<uint8_t> b;
        for (const ImVec2& p : v.cv.points) { put_varint(b, (uint64_t)std::lround(saturate(p.x) * 1000.f)); put_varint(b, (uint64_t)std::lround(saturate(p.y) * 1000.f)); }
        head(7); put_bytes(o, std::string(b.begin(), b.end()));
        break;
    }
    case Kind::Gradient: {   // bytes: varint(pos * 1000), then RGBA, per stop
        std::vector<uint8_t> b;
        for (const Gradient::Stop& s : v.gr.stops) {
            put_varint(b, (uint64_t)std::lround(saturate(s.pos) * 1000.f));
            ImU32 u = ImGui::ColorConvertFloat4ToU32(s.color);
            for (int i = 0; i < 4; i++) b.push_back((uint8_t)(u >> (8 * i)));
        }
        head(7); put_bytes(o, std::string(b.begin(), b.end()));
        break;
    }
    }
}

std::vector<uint8_t> encode_filtered(const SettingFilter& f, bool with_defaults) {
    std::vector<uint8_t> o;
    put_varint(o, kFormatVersion);
    o.push_back(0);   // crc placeholder
    size_t crc_at = o.size() - 1;
    for (Setting& s : ctx().settings) {
        if (s.transient || !f(s) || (!with_defaults && s.is_default())) continue;
        put_entry(o, s, s.stored());   // a value bind's temporary value is never saved
    }
    o[crc_at] = crc8(o.data() + crc_at + 1, o.size() - crc_at - 1);
    return o;
}

std::vector<uint8_t> config::encode(bool local) {
    return encode_filtered([local](Setting& s) { return s.local == local; });
}

struct Reader {
    const uint8_t* p; const uint8_t* e; bool ok = true;
    uint8_t u8() { if (p >= e) { ok = false; return 0; } return *p++; }
    uint64_t varint() {
        uint64_t v = 0; int shift = 0;
        while (ok) {
            uint8_t b = u8();
            v |= (uint64_t)(b & 0x7F) << shift;
            if (!(b & 0x80)) break;
            shift += 7;
            if (shift > 63) ok = false;
        }
        return v;
    }
    double number() { return number_of(varint()); }
    static double number_of(uint64_t v) {
        static const double pow10[] = {1, 10, 100, 1000};
        return (double)unzigzag(v >> 2) / pow10[v & 3];
    }
};

bool decode_filtered(const uint8_t* data, size_t size, std::string* error, const SettingFilter& f, int* matched, int* dry_entries) {
    auto fail = [&](const char* m) { if (error) *error = m; return false; };
    Reader r{data, data + size};
    uint64_t version = r.varint();
    if (!r.ok || size < 2) return fail(ui_text("ui.err_not_config"));
    if (version > kFormatVersion) return fail(ui_text("ui.err_newer"));
    if (version < 1) return fail(ui_text("ui.err_not_config"));
    uint8_t crc = r.u8();
    if (crc8(r.p, (size_t)(r.e - r.p)) != crc) return fail(ui_text("ui.err_damaged"));

    // parse fully before touching any value, so a bad config never half-applies
    struct Val { Setting* s; uint32_t type; double num = 0; uint64_t raw = 0; uint32_t u = 0; uint64_t key = 0; float f = 0; ImVec2 v; std::string t; };
    std::vector<Val> vals;
    int entries = 0, hits = 0;
    while (r.ok && r.p < r.e) {
        uint32_t k = r.u8(); k |= (uint32_t)r.u8() << 8; k |= (uint32_t)r.u8() << 16;
        Val v;
        v.type = k & 7;
        auto it = ctx().by_key.find(k >> 3);
        v.s = it != ctx().by_key.end() ? it->second : nullptr;
        switch (v.type) {
        case 0: case 1: break;
        case 2: v.raw = r.varint(); v.num = Reader::number_of(v.raw); break;
        case 3: case 4: for (int i = 0; i < 4; i++) v.u |= (uint32_t)r.u8() << (8 * i); memcpy(&v.f, &v.u, 4); break;
        case 5: v.key = r.varint(); break;
        case 6: v.v.x = (float)r.number(); v.v.y = (float)r.number(); break;
        case 7: {
            uint64_t n = r.varint();
            if (n > (uint64_t)(r.e - r.p)) { r.ok = false; break; }
            v.t.assign((const char*)r.p, (size_t)n); r.p += n;
            break;
        }
        }
        if (!r.ok) return fail(ui_text("ui.err_damaged"));
        entries++;
        if (v.s && !v.s->transient && f(*v.s)) { hits++; vals.push_back(std::move(v)); }
    }
    if (matched) *matched = hits;
    if (dry_entries) { *dry_entries = entries; return true; }

    std::vector<Setting*> touched;
    for (Setting& s : ctx().settings) if (!s.transient && f(s)) { s.reset(); touched.push_back(&s); }
    // which stored types each kind reads (see the format at the top)
    auto readable = [](Kind k, uint32_t t) {
        switch (k) {
        case Kind::Bool: case Kind::Int: case Kind::Float: return t <= 3;
        case Kind::Mask: return t <= 2;
        case Kind::Color: return t == 4;
        case Kind::Key: return t == 5;
        case Kind::Vec2: return t == 6;
        case Kind::Text: case Kind::List: case Kind::Curve: case Kind::Gradient: return t == 7;
        }
        return false;
    };
    for (Val& v : vals) {
        Setting& s = *v.s;
        if (!readable(s.kind, v.type)) {
            // the setting changed type since this was saved: it keeps its default. Give a setting
            // a new id when its type changes, so old values are skipped instead of misread
            fprintf(stderr, "[tessera] config: '%s' was saved as another type; using its default\n", s.path.c_str());
            continue;
        }
        Value nv = s.stored();
        double num = v.type == 0 ? 0.0 : v.type == 1 ? 1.0 : v.type == 3 ? (double)v.f : v.num;
        bool numeric = v.type <= 3;
        switch (s.kind) {
        case Kind::Bool: if (numeric) nv.b = num != 0.0; break;
        case Kind::Int:
            if (v.type == 2 && (v.raw & 3) == 0) nv.i = (int)unzigzag(v.raw >> 2);   // exact, no float rounding
            else if (numeric) nv.i = (int)std::lround(num);
            break;
        case Kind::Float: if (numeric) nv.f = (float)num; break;
        case Kind::Mask:   // exact: a double only holds 53 bits, masks use up to 60
            if (v.type == 2 && (v.raw & 3) == 0) nv.m = (uint64_t)unzigzag(v.raw >> 2);
            else if (v.type <= 1) nv.m = v.type;
            break;
        case Kind::Color: if (v.type == 4) nv.c = ImGui::ColorConvertU32ToFloat4(v.u); break;
        case Kind::Key:
            if (v.type == 5) {
                uint64_t code = v.key >> 2;
                ImGuiKey key = (ImGuiKey)(code & 0xFFFF);
                // a crafted config could name any 16-bit code; ImGui indexes its key tables with it
                if (key != ImGuiKey_None && !ImGui::IsNamedKey(key)) key = ImGuiKey_None;
                nv.k = Keybind(key, (BindMode)std::min<uint64_t>(v.key & 3u, 2u), key == ImGuiKey_None ? 0 : mods_from_bits((uint32_t)(code >> 16) & 0xF));
            }
            break;
        case Kind::Vec2: if (v.type == 6) nv.v = v.v; break;
        case Kind::Text: if (v.type == 7) nv.s = v.t; break;
        case Kind::List: if (v.type == 7) value_from_text(Kind::List, v.t.c_str(), nv); break;
        case Kind::Curve:
            if (v.type == 7) {
                Reader cr{(const uint8_t*)v.t.data(), (const uint8_t*)v.t.data() + v.t.size()};
                Curve c;
                c.points.clear();
                while (cr.ok && cr.p < cr.e && (int)c.points.size() < Curve::kMaxPoints * 2) {
                    float x = (float)cr.varint() / 1000.f, y = (float)cr.varint() / 1000.f;
                    if (cr.ok) c.points.push_back(ImVec2(x, y));
                }
                if (cr.ok && c.points.size() >= 2) nv.cv = c;   // sanitize() below normalises it
            }
            break;
        case Kind::Gradient:
            if (v.type == 7) {
                Reader gr{(const uint8_t*)v.t.data(), (const uint8_t*)v.t.data() + v.t.size()};
                Gradient g;
                g.stops.clear();
                while (gr.ok && gr.p < gr.e && (int)g.stops.size() < Gradient::kMaxStops * 2) {
                    float pos = (float)gr.varint() / 1000.f;
                    if (gr.e - gr.p < 4) { gr.ok = false; break; }
                    ImU32 u = (ImU32)gr.p[0] | ((ImU32)gr.p[1] << 8) | ((ImU32)gr.p[2] << 16) | ((ImU32)gr.p[3] << 24);
                    gr.p += 4;
                    if (gr.ok) g.stops.push_back({pos, ImGui::ColorConvertU32ToFloat4(u)});
                }
                if (gr.ok && g.stops.size() >= 2) { g.normalize(); nv.gr = g; }
            }
            break;
        }
        store_value(&s, nv);
        // shared configs come from other people: keep what they set inside what the widget allows.
        // Only these: settings left at their default keep it, even one outside the range on purpose
        // (a combo at -1 for "nothing chosen")
        sanitize(&s);
    }
    for (Setting* s : touched) fire_changed(s);
    return true;
}

bool config::decode(const uint8_t* data, size_t size, std::string* error, bool local) {
    bool only_new = g_only_new;
    bool ok = decode_filtered(data, size, error, [local, only_new](Setting& s) { return s.local == local && !(only_new && s.loaded); });
    if (ok && local) for (Setting& s : ctx().settings) if (s.local) s.loaded = true;
    return ok;
}

// Z85 alphabet: no quotes, backslashes or spaces, so it survives chat apps and JSON.
static const char kB85[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-:+=^!/*?&<>()[]{}@%$#";

std::string config::to_text(const std::vector<uint8_t>& b) {
    std::string out;
    out.reserve(b.size() * 5 / 4 + 5);
    for (size_t i = 0; i < b.size(); i += 4) {
        size_t n = std::min<size_t>(4, b.size() - i);
        uint32_t v = 0;
        for (size_t j = 0; j < 4; j++) v = (v << 8) | (j < n ? b[i + j] : 0);
        char chunk[5];
        for (int j = 4; j >= 0; j--) { chunk[j] = kB85[v % 85]; v /= 85; }
        out.append(chunk, n + 1);   // a partial group of n bytes needs n+1 characters
    }
    return out;
}

bool config::from_text(std::string_view text, std::vector<uint8_t>& out) {
    int8_t map[256];
    memset(map, -1, sizeof map);
    for (int i = 0; i < 85; i++) map[(uint8_t)kB85[i]] = (int8_t)i;
    std::string clean;
    for (char ch : text) {
        if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') continue;
        if (map[(uint8_t)ch] < 0) return false;
        clean += ch;
    }
    if (clean.size() % 5 == 1) return false;
    out.clear();
    for (size_t i = 0; i < clean.size(); i += 5) {
        size_t n = std::min<size_t>(5, clean.size() - i);
        uint64_t v = 0;
        for (size_t j = 0; j < 5; j++) v = v * 85 + (uint64_t)(j < n ? map[(uint8_t)clean[i + j]] : 84);
        if (v > 0xFFFFFFFFull) return false;
        for (size_t j = 0; j < n - 1; j++) out.push_back((uint8_t)(v >> (24 - 8 * j)));
    }
    return true;
}

// ---------------------------------------------------------------------------------------------
// Files, clipboard
// ---------------------------------------------------------------------------------------------
static fs::path dir() { return fs::path(ctx().opt.config_dir); }
static fs::path theme_dir() { return dir() / "themes"; }
static fs::path backup_dir(const std::string& n);                 // (below, with the backups)
static void keep_backup(const std::string& n, const fs::path& file);

static std::string clean_name(std::string_view n) {
    std::string r;
    for (char ch : n) {
        unsigned char u = (unsigned char)ch;
        if (std::isalnum(u) || ch == ' ' || ch == '-' || ch == '_' || ch == '.' || u >= 0x80) r += ch;
    }
    while (!r.empty() && (r.back() == ' ' || r.back() == '.')) r.pop_back();
    while (!r.empty() && (r.front() == ' ' || r.front() == '.')) r.erase(r.begin());
    return r.substr(0, 48);
}

bool write_file(const fs::path& p, const std::vector<uint8_t>& b) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p; tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write((const char*)b.data(), (std::streamsize)b.size());
        if (!f) return false;
    }
    fs::rename(tmp, p, ec);   // atomic replace: a crash never leaves half a config
    return !ec;
}

bool read_file(const std::filesystem::path& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

int64_t unix_seconds(std::filesystem::file_time_type t) {
    // the file clock's epoch is the platform's (1601 on Windows): measure from now on both clocks
    auto sys = std::chrono::system_clock::now() + std::chrono::duration_cast<std::chrono::system_clock::duration>(t - std::filesystem::file_time_type::clock::now());
    return std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count();
}

// The text value stored under `key` in a config blob, without applying anything ("" : none).
static std::string peek_text(const std::vector<uint8_t>& b, uint32_t key) {
    Reader r{b.data(), b.data() + b.size()};
    r.varint();
    r.u8();
    while (r.ok && r.p < r.e) {
        uint32_t k = r.u8(); k |= (uint32_t)r.u8() << 8; k |= (uint32_t)r.u8() << 16;
        uint32_t type = k & 7;
        switch (type) {
        case 0: case 1: break;
        case 2: case 5: r.varint(); break;
        case 3: case 4: for (int i = 0; i < 4; i++) r.u8(); break;
        case 6: r.varint(); r.varint(); break;
        case 7: {
            uint64_t n = r.varint();
            if (!r.ok || n > (uint64_t)(r.e - r.p)) return {};
            if ((k >> 3) == key) return std::string((const char*)r.p, (size_t)n);
            r.p += n;
            break;
        }
        default: return {};
        }
    }
    return {};
}

static std::vector<config::Info> list_dir(const fs::path& d, const char* ext) {
    std::vector<config::Info> r;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(d, ec)) {
        if (!e.is_regular_file() || e.path().extension() != ext) continue;
        config::Info i;
        i.name = e.path().stem().string();
        i.bytes = (size_t)e.file_size(ec);
        auto t = e.last_write_time(ec);
        i.modified = unix_seconds(t);
        r.push_back(i);
    }
    std::sort(r.begin(), r.end(), [](const config::Info& a, const config::Info& b) { return a.modified > b.modified; });
    return r;
}

static void snapshot() {
    Context& c = ctx();
    c.config_snapshot = config::encode(false);
    c.config_dirty = false;
    c.files_epoch++;
}

std::string config::export_text() { return to_text(encode(false)); }

bool config::import_text(std::string_view text, std::string* error) {
    std::vector<uint8_t> b;
    if (!from_text(text, b)) { if (error) *error = ui_text("ui.clipboard_no_config"); return false; }
    return decode(b.data(), b.size(), error, false);
}

void config::export_clipboard() {
    std::string t = export_text();
    ImGui::SetClipboardText(t.c_str());
    char body[96];
    snprintf(body, sizeof body, ui_text("ui.config_copied_body"), t.size());
    notify(ui_text("ui.config_copied"), body, Toast::Success);
}

bool config::import_clipboard() {
    const char* clip = ImGui::GetClipboardText();
    std::string err;
    if (!clip || !import_text(clip, &err)) {
        notify(ui_text("ui.import_failed"), err.empty() ? ui_text("ui.clipboard_empty") : err, Toast::Error);
        return false;
    }
    ctx().config_dirty = true;
    notify(ui_text("ui.config_imported"), ui_text("ui.config_imported_body"), Toast::Success);
    return true;
}

static bool save_config(std::string_view name, bool quiet) {
    Context& c = ctx();
    std::string n = clean_name(name);
    if (n.empty()) { notify(ui_text("ui.cant_save"), ui_text("ui.cant_save_body"), Toast::Warning); return false; }
    fs::path file = dir() / (n + kExt);
    std::error_code ec;
    bool existed = fs::exists(file, ec);
    // a new config is the current author's; saving over one keeps who made it
    if (c.config_author.setting() && (!existed || n != c.config_name || raw(c.config_author).empty())) raw(c.config_author) = c.author_id;
    keep_backup(n, file);
    if (!write_file(file, config::encode(false))) { notify(ui_text("ui.save_failed"), dir().string(), Toast::Error); return false; }
    c.config_name = n;
    snapshot();
    if (!quiet) notify(ui_text("ui.config_saved"), n, Toast::Success, 2.5f);
    return true;
}

bool config::save(std::string_view name) { return save_config(name, false); }

static bool load_config(std::string_view name, bool quiet) {
    std::string n = clean_name(name);
    std::vector<uint8_t> b;
    std::string err;
    if (!read_file(dir() / (n + kExt), b)) { notify(ui_text("ui.load_failed"), n, Toast::Error); return false; }
    if (!config::decode(b.data(), b.size(), &err, false)) { notify(ui_text("ui.load_failed"), err.empty() ? n : err, Toast::Error); return false; }
    ctx().config_name = n;
    snapshot();
    if (!quiet) notify(ui_text("ui.config_loaded"), n, Toast::Success, 2.5f);
    return true;
}

bool config::load(std::string_view name) { return load_config(name, false); }

bool config::remove(std::string_view name) {
    std::error_code ec;
    std::string n = clean_name(name);
    bool ok = fs::remove(dir() / (n + kExt), ec);
    if (ok) { fs::remove_all(backup_dir(n), ec); set_favourite(n, false); }
    if (ok && ctx().config_name == n) ctx().config_name.clear();
    ctx().files_epoch++;
    if (ok) notify(ui_text("ui.config_deleted"), n, Toast::Info, 2.5f);
    return ok;
}

bool config::rename(std::string_view from, std::string_view to) {
    std::error_code ec;
    std::string a = clean_name(from), b = clean_name(to);
    if (b.empty()) return false;
    fs::path src = dir() / (a + kExt), dst = dir() / (b + kExt);
    // never replace another config (a case-only rename of the same file is fine)
    if (fs::exists(dst, ec) && !fs::equivalent(src, dst, ec)) return false;
    fs::rename(src, dst, ec);
    if (!ec) {   // its backups and favourite go with it
        std::error_code ec2;
        if (fs::exists(backup_dir(a), ec2)) fs::rename(backup_dir(a), backup_dir(b), ec2);
        if (favourite(a)) { set_favourite(a, false); set_favourite(b, true); }
    }
    if (!ec && ctx().config_name == a) ctx().config_name = b;
    ctx().files_epoch++;
    return !ec;
}

std::vector<config::Info> config::list() {
    std::vector<Info> r = list_dir(dir(), kExt);
    Context& c = ctx();
    Setting* au = c.config_author.setting();
    for (Info& i : r) {
        std::vector<uint8_t> b;
        if (au && read_file(dir() / (i.name + kExt), b)) i.author = peek_text(b, au->key);
        i.favourite = favourite(i.name);
    }
    return r;
}

// ---------------------------------------------------------------------------------------------
// Authors, favourites, backups, autosave
void config::set_author(std::string id) { ctx().author_id = std::move(id); }
const std::string& config::author() { return ctx().author_id; }
void config::set_author_resolver(std::function<bool(const std::string&, Author&)> fn) {
    Context& c = ctx();
    c.author_resolver = std::move(fn);
    c.authors.clear();
}
const config::Author* config::find_author(std::string_view id) {
    Context& c = ctx();
    if (id.empty() || !c.author_resolver) return nullptr;
    Context::AuthorEntry& e = c.authors[std::string(id)];
    if (!e.known && c.time - e.asked > 4.0) {   // unknown: ask now, then again every few seconds
        e.asked = c.time;
        e.known = c.author_resolver(std::string(id), e.author);
    }
    return e.known ? &e.author : nullptr;
}
void config::refresh_authors() { ctx().authors.clear(); }

bool config::favourite(std::string_view name) {
    Context& c = ctx();
    if (!c.config_favourites.setting()) return false;
    const std::vector<std::string>& f = c.config_favourites.value();
    return std::find(f.begin(), f.end(), std::string(name)) != f.end();
}
void config::set_favourite(std::string_view name, bool on) {
    Context& c = ctx();
    if (!c.config_favourites.setting() || favourite(name) == on) return;
    std::vector<std::string> f = c.config_favourites.value();
    if (on) f.push_back(std::string(name));
    else f.erase(std::remove(f.begin(), f.end(), std::string(name)), f.end());
    c.config_favourites.set(f);
    c.files_epoch++;
}

static fs::path backup_dir(const std::string& n) { return dir() / ".backups" / n; }

// The file about to be replaced, kept (not more than one every five minutes; the ten newest stay).
static void keep_backup(const std::string& n, const fs::path& file) {
    std::error_code ec;
    if (!fs::exists(file, ec)) return;
    int64_t now = (int64_t)std::time(nullptr);
    std::vector<config::Info> old = config::backups(n);
    if (!old.empty() && now - old.front().modified < 300) return;
    fs::create_directories(backup_dir(n), ec);
    fs::copy_file(file, backup_dir(n) / (std::to_string(now) + kExt), fs::copy_options::overwrite_existing, ec);
    old = config::backups(n);
    for (size_t i = 10; i < old.size(); i++) fs::remove(backup_dir(n) / (std::to_string(old[i].modified) + kExt), ec);
}

std::vector<config::Info> config::backups(std::string_view name) {
    std::vector<Info> r = list_dir(backup_dir(clean_name(name)), kExt);
    for (Info& i : r) {   // the file name is when it was kept
        char* end = nullptr;
        long long t = std::strtoll(i.name.c_str(), &end, 10);
        if (end && !*end) i.modified = (int64_t)t;
        i.name = clean_name(name);
    }
    std::sort(r.begin(), r.end(), [](const Info& a, const Info& b) { return a.modified > b.modified; });
    return r;
}

bool config::restore_backup(std::string_view name, int64_t when) {
    std::string n = clean_name(name);
    std::vector<uint8_t> b;
    std::string err;
    if (!read_file(backup_dir(n) / (std::to_string(when) + kExt), b) || !decode(b.data(), b.size(), &err, false)) {
        notify(ui_text("ui.load_failed"), err.empty() ? n : err, Toast::Error);
        return false;
    }
    Context& c = ctx();
    c.config_name = n;   // it's this config, with changes not saved yet
    c.config_dirty = true;
    notify(ui_text("ui.backup_loaded"), ui_text("ui.backup_loaded_body"), Toast::Success);
    return true;
}

void config::set_autosave(bool on) { if (ctx().config_autosave.setting()) ctx().config_autosave.set(on); }
bool config::autosave() { return ctx().config_autosave.setting() && ctx().config_autosave.value(); }

void config::reset() {
    for (Setting& s : ctx().settings) if (!s.local && !s.transient && !s.is_default()) { s.reset(); fire_changed(&s); }
}

const std::string& config::current() { return ctx().config_name; }
bool config::dirty() { return ctx().config_dirty; }

// ---------------------------------------------------------------------------------------------
// Themes
// ---------------------------------------------------------------------------------------------
static bool is_theme(Setting& s) { return s.theme; }

std::string theme::export_text() { return config::to_text(encode_filtered(is_theme)); }

bool theme::import_text(std::string_view text, std::string* error) {
    std::vector<uint8_t> b;
    if (!config::from_text(text, b)) { if (error) *error = ui_text("ui.clipboard_no_theme"); return false; }
    int matched = 0, entries = 0;
    if (!decode_filtered(b.data(), b.size(), error, is_theme, &matched, &entries)) return false;
    if (entries > 0 && matched == 0) { if (error) *error = ui_text("ui.clipboard_no_theme"); return false; }
    return decode_filtered(b.data(), b.size(), error, is_theme);
}

bool theme::save(std::string_view name) {
    std::string n = clean_name(name);
    if (n.empty()) { notify(ui_text("ui.cant_save"), ui_text("ui.cant_save_body"), Toast::Warning); return false; }
    if (!write_file(theme_dir() / (n + kThemeExt), encode_filtered(is_theme))) { notify(ui_text("ui.save_failed"), theme_dir().string(), Toast::Error); return false; }
    ctx().files_epoch++;
    notify(ui_text("ui.theme_saved"), n, Toast::Success, 2.5f);
    return true;
}

bool theme::load(std::string_view name) {
    std::string n = clean_name(name);
    std::vector<uint8_t> b;
    std::string err;
    if (!read_file(theme_dir() / (n + kThemeExt), b) || !decode_filtered(b.data(), b.size(), &err, is_theme)) {
        notify(ui_text("ui.load_failed"), err.empty() ? n : err, Toast::Error);
        return false;
    }
    notify(ui_text("ui.theme_loaded"), n, Toast::Success, 2.5f);
    return true;
}

bool theme::remove(std::string_view name) {
    std::error_code ec;
    std::string n = clean_name(name);
    bool ok = fs::remove(theme_dir() / (n + kThemeExt), ec);
    ctx().files_epoch++;
    if (ok) notify(ui_text("ui.theme_deleted"), n, Toast::Info, 2.5f);
    return ok;
}

std::vector<config::Info> theme::list() { return list_dir(theme_dir(), kThemeExt); }

void theme::reset() {
    for (Setting& s : ctx().settings) if (s.theme && !s.is_default()) { s.reset(); fire_changed(&s); }
}

void apply_palettes_to_theme() {
    Context& c = ctx();
    bool dark = raw(c.dark);
    Palette p = palette_default(dark);
    for (int i = 0; i < PAL_Count; i++) if (Setting* s = c.pal[dark ? 1 : 0][i]) p.c[i] = *(ImVec4*)s->ptr();
    c.target = make_theme(p, dark, detail::live_color(c.accent.setting(), 0.f), raw(c.high_contrast));
}

// Per-machine values (theme, accent, menu key, overlay positions) save themselves.
std::filesystem::path local_path() { return dir() / ".interface"; }

void config_frame() {
    Context& c = ctx();
    c.dirty_timer += c.dt;
    // files may have been added or edited outside the app: rescan the lists when it comes back
    bool focused = !ImGui::GetIO().AppFocusLost;
    if (focused && !c.app_focused) c.files_epoch++;
    c.app_focused = focused;
    // remember the config as it changes (load, save, rename, delete), so it is kept while the
    // option is off and nothing has been loaded yet
    if (c.config_name != c.config_name_seen) { raw(c.last_config) = c.config_name; c.config_name_seen = c.config_name; }
    if (c.dirty_timer < 0.25f) return;
    c.dirty_timer = 0.f;
    c.config_dirty = config::encode(false) != c.config_snapshot;
    // autosave: the loaded config, a moment after the last change, not mid-drag or mid-typing
    if (c.config_dirty && !c.config_name.empty() && config::autosave() && c.time - c.last_change > 1.5 &&
        !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::GetIO().WantTextInput)
        save_config(c.config_name, true);
    std::vector<uint8_t> local = config::encode(true);
    if ((local != c.local_snapshot || c.local_stale) && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        write_file(local_path(), local);
        c.local_snapshot = local;
        c.local_stale = false;
    }
}

// First frame: everything the app registers after init() exists now (overlay positions, its own
// local values), so apply per-machine values again and take the "unsaved changes" baseline.
void config_first_frame() {
    Context& c = ctx();
    g_only_new = true;   // values the app set between init() and now win over the file
    if (!c.local_blob.empty()) config::decode(c.local_blob.data(), c.local_blob.size(), nullptr, true);
    g_only_new = false;
    if (!raw(c.language).empty()) apply_language_setting();   // the app's own tabs exist now
    // the config used last time, now that the app's own settings exist. A missing or damaged file
    // shows the usual warning and is forgotten, so it isn't tried again on every start
    if (raw(c.load_last) && !raw(c.last_config).empty() && !load_config(raw(c.last_config), true)) raw(c.last_config).clear();
    c.local_snapshot = config::encode(true);
    c.config_snapshot = config::encode(false);
}

// Settings that only appear later (the keybind list, once the app has binds) missed the loads
// above: give them their per-machine value and the one from the config in use. A config that had
// no unsaved changes still has none afterwards.
void config_load_late(const std::vector<Setting*>& fresh) {
    Context& c = ctx();
    if (fresh.empty()) return;
    bool was_clean = !c.config_dirty;
    auto in = [&fresh](Setting& s) { return std::find(fresh.begin(), fresh.end(), &s) != fresh.end(); };
    if (!c.local_blob.empty())
        decode_filtered(c.local_blob.data(), c.local_blob.size(), nullptr, [&](Setting& s) { return s.local && in(s); });
    std::vector<uint8_t> b;
    if (!c.config_name.empty() && read_file(dir() / (c.config_name + kExt), b))
        decode_filtered(b.data(), b.size(), nullptr, [&](Setting& s) { return !s.local && in(s); });
    for (Setting* s : fresh) if (s->local) s->loaded = true;
    if (was_clean) c.config_snapshot = config::encode(false);
}

} // namespace ts
