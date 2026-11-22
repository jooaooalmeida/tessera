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
        case Kind::Text: case Kind::List: case Kind::Curve: return t == 7;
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

static bool write_file(const fs::path& p, const std::vector<uint8_t>& b) {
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

static bool read_file(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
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
        i.modified = std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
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

bool config::save(std::string_view name) {
    std::string n = clean_name(name);
    if (n.empty()) { notify(ui_text("ui.cant_save"), ui_text("ui.cant_save_body"), Toast::Warning); return false; }
    if (!write_file(dir() / (n + kExt), encode(false))) { notify(ui_text("ui.save_failed"), dir().string(), Toast::Error); return false; }
    ctx().config_name = n;
    snapshot();
    notify(ui_text("ui.config_saved"), n, Toast::Success, 2.5f);
    return true;
}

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
    if (!ec && ctx().config_name == a) ctx().config_name = b;
    ctx().files_epoch++;
    return !ec;
}

std::vector<config::Info> config::list() { return list_dir(dir(), kExt); }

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
static fs::path local_path() { return dir() / ".interface"; }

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
    std::vector<uint8_t> local = config::encode(true);
    if (local != c.local_snapshot && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        write_file(local_path(), local);
        c.local_snapshot = local;
    }
}

// ---------------------------------------------------------------------------------------------
// Settings tab: configs, theme, interface (overlays are added by overlay.cpp)
// ---------------------------------------------------------------------------------------------
static std::string ago(int64_t t) {
    int64_t now = std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now().time_since_epoch()).count();
    int64_t d = std::max<int64_t>(0, now - t);
    char b[48];
    if (d < 60) return ui_text("ui.just_now");
    if (d < 3600) snprintf(b, sizeof b, ui_text("ui.minutes_ago"), (long long)(d / 60));
    else if (d < 86400) snprintf(b, sizeof b, ui_text("ui.hours_ago"), (long long)(d / 3600));
    else snprintf(b, sizeof b, ui_text("ui.days_ago"), (long long)(d / 86400));
    return b;
}

// A list of saved files; returns the index double-clicked (or -1).
static int file_list(const char* id, std::vector<config::Info>& list, int& selected, const std::string& loaded, bool dirty, float w, int max_rows, const char* empty_msg, const char* icon) {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float row = 40_dp;
    int n = (int)list.size();
    float h = std::max(1, std::min(n, max_rows)) * (row + 2_dp) + 6_dp;
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(p, p + ImVec2(w, h), col(t.raised), 8_dp);
    dl->AddRect(p, p + ImVec2(w, h), col(t.border), 8_dp);
    int dbl_index = -1;
    if (n == 0) {
        text_in(dl, c.body, c.fs - 1_dp, Box::at(p, ImVec2(w, h)), col(t.faint), empty_msg, AlignCenter);
        ImGui::Dummy(ImVec2(w, h));
        return -1;
    }
    ImGui::SetCursorScreenPos(p + ImVec2(3_dp, 3_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2_dp));
    ImGui::BeginChild(id, ImVec2(w - 6_dp, h - 6_dp), 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    float rw = w - 6_dp - (n > max_rows ? 10_dp : 0.f);
    for (int i = 0; i < n; i++) {
        const config::Info& info = list[i];
        ImGui::PushID(i);
        ImVec2 ra = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##r", ImVec2(rw, row))) { selected = i; c.delete_armed = c.theme_delete_armed = 0.f; }
        bool dbl = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        bool sel = selected == i;
        bool is_loaded = info.name == loaded;
        float rh = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
        float rs = anim(ImGui::GetID("s"), sel ? 1.f : 0.f, 18.f);
        if (rs > 0.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, row), col(t.accent, 0.13f * rs), 6_dp);
        if (rh > 0.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, row), col(t.hover, 0.5f * rh * (1.f - rs)), 6_dp);
        icon_centered(cdl, ra + ImVec2(18_dp, row * 0.5f), 16_dp, col(is_loaded ? t.accent_text : t.muted), is_loaded ? TS_ICON_FILE_CHECK : icon);
        Box lines = Box::at(ra + ImVec2(36_dp, 5_dp), ImVec2(rw - 60_dp, 30_dp));
        text_in(cdl, c.body, c.fs - 0.5_dp, lines.take_top(16_dp, 1_dp), col(mix(t.text, t.accent_text, rs)), info.name.c_str());
        char meta[96];
        snprintf(meta, sizeof meta, ui_text("ui.file_meta"), ago(info.modified).c_str(), info.bytes);
        text_in(cdl, c.body, c.fs - 2.5_dp, lines, col(t.faint), meta);
        if (is_loaded && dirty) cdl->AddCircleFilled(ImVec2(ra.x + rw - 14_dp, ra.y + row * 0.5f), 3_dp, col(t.warning));
        if (dbl) dbl_index = i;
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
    return dbl_index;
}

static void config_list_ui(float w) {
    Context& c = ctx();
    if (c.config_rescan.due(c.files_epoch)) c.config_list = config::list();
    int dbl = file_list("##cfgs", c.config_list, c.config_selected, c.config_name, c.config_dirty, w, 6, ui_text("ui.no_configs"), TS_ICON_FILE);
    if (dbl >= 0) config::load(c.config_list[dbl].name);
}

// name field + primary button on one row; returns true when submitted
static bool name_row(const char* id, std::string& name, const char* hint, const char* btn, float w) {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = 32_dp, bw = std::max(84_dp, text_w(c.body, c.fs - 0.5_dp, btn) + 44_dp);
    float fw = w - bw - 8_dp;
    bool act = ImGui::GetActiveID() == ImGui::GetID(id);
    dl->AddRectFilled(p, p + ImVec2(fw, h), col(t.raised), 8_dp);
    dl->AddRect(p, p + ImVec2(fw, h), col(act ? t.accent : t.border), 8_dp);
    char buf[64];
    snprintf(buf, sizeof buf, "%s", name.c_str());
    ImGui::SetCursorScreenPos(ImVec2(p.x + 1_dp, text_top_for(c.body, c.fs, p.y + h * 0.5f) - 7_dp));   // cap-centred
    ImGui::SetNextItemWidth(fw - 2_dp);
    push_text_colors(t.text, t.faint);
    bool enter = ImGui::InputTextWithHint(id, hint, buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopStyleColor(2);
    name = buf;
    ImGui::SetCursorScreenPos(p + ImVec2(fw + 8_dp, 0));
    ImGui::PushID(id);
    bool go = small_button("##go", TS_ICON_PLUS, btn, ImVec2(bw, h), true) || enter;
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
    return go && !name.empty();
}

static void new_config_ui(float w) {
    Context& c = ctx();
    if (name_row("##newname", c.new_config_name, ui_text("ui.new_config_hint"), ui_text("ui.create"), w)) {
        if (config::save(c.new_config_name)) { c.new_config_name.clear(); c.config_selected = 0; }
    }
}

static void actions_ui(float w) {
    Context& c = ctx();
    const Theme& t = c.theme;
    bool has_sel = c.config_selected >= 0 && c.config_selected < (int)c.config_list.size();
    std::string sel = has_sel ? c.config_list[c.config_selected].name : std::string();
    const float h = 34_dp, gap = 8_dp;
    float half = (w - gap) * 0.5f;
    ImVec2 p = ImGui::GetCursorScreenPos();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* target = has_sel ? sel.c_str() : ui_text("ui.select_config");
    Box sel_lines = Box::at(p, ImVec2(w, 36_dp));
    text_in(dl, c.body, c.fs - 1_dp, sel_lines.take_top(16_dp, 2_dp), col(t.faint), ui_text("ui.selected"));
    text_in(dl, c.bold, c.fs, sel_lines, col(has_sel ? t.text : t.faint), target);
    p.y += 46_dp;

    if (!has_sel) ImGui::BeginDisabled();
    ImGui::SetCursorScreenPos(p);
    if (small_button("##load", TS_ICON_FOLDER_OPEN, ui_text("ui.load"), ImVec2(half, h), true)) config::load(sel);
    ImGui::SetCursorScreenPos(p + ImVec2(half + gap, 0));
    if (small_button("##save", TS_ICON_SAVE, ui_text("ui.save"), ImVec2(half, h))) config::save(sel);
    p.y += h + gap;
    c.delete_armed = std::max(0.f, c.delete_armed - c.dt);
    bool armed = c.delete_armed > 0.f;
    ImGui::SetCursorScreenPos(p);
    if (small_button("##del", TS_ICON_TRASH_2, armed ? ui_text("ui.confirm_delete") : ui_text("ui.delete"), ImVec2(w, h), false, armed)) {
        if (armed) { config::remove(sel); c.config_selected = -1; c.delete_armed = 0.f; }
        else c.delete_armed = 3.f;
    }
    if (!has_sel) ImGui::EndDisabled();
    p.y += h + gap + 6_dp;

    dl->AddLine(ImVec2(p.x, p.y - 4_dp), ImVec2(p.x + w, p.y - 4_dp), col(t.border));
    p.y += 6_dp;
    ImGui::SetCursorScreenPos(p);
    if (small_button("##exp", TS_ICON_CLIPBOARD_COPY, ui_text("ui.copy"), ImVec2(half, h))) config::export_clipboard();
    tip(ImGui::IsItemHovered(), "##exp", ui_text("ui.copy_config_hint"));
    ImGui::SetCursorScreenPos(p + ImVec2(half + gap, 0));
    if (small_button("##imp", TS_ICON_CLIPBOARD_PASTE, ui_text("ui.paste"), ImVec2(half, h))) config::import_clipboard();
    tip(ImGui::IsItemHovered(), "##imp", ui_text("ui.paste_config_hint"));
    p.y += h + gap;
    ImGui::SetCursorScreenPos(p);
    if (small_button("##reset", TS_ICON_ROTATE_CCW, ui_text("ui.reset_all"), ImVec2(w, h))) { config::reset(); notify(ui_text("ui.settings_reset"), ui_text("ui.settings_reset_body")); }
    p.y += h;
    ImGui::SetCursorScreenPos(p - ImVec2(0, 1));
    ImGui::Dummy(ImVec2(w, 1));
}

// --- theme presets --------------------------------------------------------------------------
static ImVec4 rgb(uint32_t v, float a = 1.f) { return ImVec4(((v >> 16) & 0xFF) / 255.f, ((v >> 8) & 0xFF) / 255.f, (v & 0xFF) / 255.f, a); }

struct Preset { const char* key; bool dark; Palette pal; };
static const std::vector<Preset>& presets() {
    static std::vector<Preset> list;
    if (!list.empty()) return list;
    auto make = [](uint32_t sb, uint32_t bg, uint32_t sf, uint32_t rs, uint32_t hv, ImVec4 bd, uint32_t tx, uint32_t mu, uint32_t fa) {
        Palette p;
        p.c[PAL_Sidebar] = rgb(sb); p.c[PAL_Bg] = rgb(bg); p.c[PAL_Surface] = rgb(sf); p.c[PAL_Raised] = rgb(rs); p.c[PAL_Hover] = rgb(hv);
        p.c[PAL_Border] = bd; p.c[PAL_Text] = rgb(tx); p.c[PAL_Muted] = rgb(mu); p.c[PAL_Faint] = rgb(fa);
        return p;
    };
    list.push_back({"ui.preset_graphite", true, palette_default(true)});
    list.push_back({"ui.preset_midnight", true, make(0x0A0E17, 0x0D1220, 0x121A2B, 0x182235, 0x1F2B42, ImVec4(0.75f, 0.85f, 1.f, 0.08f), 0xE8ECF4, 0x8E9AB3, 0x56627A)});
    list.push_back({"ui.preset_carbon", true, make(0x000000, 0x050505, 0x0C0C0D, 0x141416, 0x1E1E21, ImVec4(1.f, 1.f, 1.f, 0.09f), 0xF2F2F2, 0x9A9A9F, 0x5C5C61)});
    list.push_back({"ui.preset_paper", false, palette_default(false)});
    list.push_back({"ui.preset_sand", false, make(0xF1EEE8, 0xF8F6F1, 0xFFFEFB, 0xF0EDE6, 0xE6E2D9, ImVec4(0.16f, 0.12f, 0.04f, 0.10f), 0x1C1A16, 0x6B655A, 0xA39D90)});
    list.push_back({"ui.preset_mist", false, make(0xE9EDF3, 0xF3F5F9, 0xFFFFFF, 0xEDF1F6, 0xE1E7EF, ImVec4(0.06f, 0.12f, 0.24f, 0.10f), 0x0F1726, 0x566178, 0x95A0B4)});
    return list;
}

static bool palette_is(const Preset& p) {
    Context& c = ctx();
    if (raw(c.dark) != p.dark) return false;
    for (int i = 0; i < PAL_Count; i++) {
        Setting* s = c.pal[p.dark ? 1 : 0][i];
        if (!s || ImGui::ColorConvertFloat4ToU32(*(ImVec4*)s->ptr()) != ImGui::ColorConvertFloat4ToU32(p.pal.c[i])) return false;
    }
    return true;
}

static void apply_preset(const Preset& p) {
    Context& c = ctx();
    for (int i = 0; i < PAL_Count; i++) {
        Setting* s = c.pal[p.dark ? 1 : 0][i];
        if (s) { *(ImVec4*)s->ptr() = p.pal.c[i]; fire_changed(s); }
    }
    if (raw(c.dark) != p.dark) c.dark.set(p.dark);
}

static void presets_ui(float w) {
    Context& c = ctx();
    const Theme& th = c.theme;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const auto& list = presets();
    const int cols = 3;
    const float gap = 10_dp, ph = 56_dp, lh = 22_dp;
    float cw = std::floor((w - gap * (cols - 1)) / cols);
    int rows = ((int)list.size() + cols - 1) / cols;
    ImVec4 acc = detail::live_color(c.accent.setting(), 0.f);
    for (size_t i = 0; i < list.size(); i++) {
        const Preset& pr = list[i];
        int r = (int)i / cols, ci = (int)i % cols;
        ImVec2 a(p.x + ci * (cw + gap), p.y + r * (ph + lh + gap));
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID((int)i);
        if (ImGui::InvisibleButton("##preset", ImVec2(cw, ph + lh))) apply_preset(pr);
        bool hov = ImGui::IsItemHovered();
        float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
        bool sel = palette_is(pr);
        float st = anim(ImGui::GetID("s"), sel ? 1.f : 0.f, 18.f);
        ImGui::PopID();
        // miniature: sidebar strip, page, a card with a line of text and an accent pill
        const Palette& pp = pr.pal;
        ImVec2 b = a + ImVec2(cw, ph);
        dl->AddRectFilled(a, b, col(pp.c[PAL_Bg]), 8_dp);
        dl->AddRectFilled(a, ImVec2(a.x + cw * 0.24f, b.y), col(pp.c[PAL_Sidebar]), 8_dp, TS_ROUND_LEFT);
        ImVec2 ca(a.x + cw * 0.24f + 7_dp, a.y + 9_dp), cb(b.x - 7_dp, b.y - 9_dp);
        dl->AddRectFilled(ca, cb, col(pp.c[PAL_Surface]), 5_dp);
        dl->AddRect(ca, cb, col(pp.c[PAL_Border]), 5_dp);
        dl->AddRectFilled(ca + ImVec2(6_dp, 7_dp), ImVec2(ca.x + (cb.x - ca.x) * 0.55f, ca.y + 11_dp), col(pp.c[PAL_Text], 0.85f), 2_dp);
        dl->AddRectFilled(ca + ImVec2(6_dp, 15_dp), ImVec2(ca.x + (cb.x - ca.x) * 0.4f, ca.y + 19_dp), col(pp.c[PAL_Muted], 0.8f), 2_dp);
        dl->AddRectFilled(ImVec2(cb.x - 22_dp, ca.y + 7_dp), ImVec2(cb.x - 6_dp, ca.y + 15_dp), col(acc), 4_dp);
        dl->AddCircleFilled(ImVec2(a.x + cw * 0.12f, a.y + 12_dp), 4_dp, col(acc));
        stroke_rect(dl, a - ImVec2(st * 2_dp, st * 2_dp), b + ImVec2(st * 2_dp, st * 2_dp), col(mix(mix(th.border, th.faint, hv), th.accent, st)), 8_dp + st * 2_dp, 1_dp + st * 0.5_dp);
        Box lb = Box::at(ImVec2(a.x, b.y + 4_dp), ImVec2(cw, lh - 4_dp));
        text_in(dl, c.body, c.fs - 1_dp, lb, col(mix(mix(th.muted, th.text, hv), th.text, st)), ui_text(pr.key), AlignCenter);
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, rows * (ph + lh) + (rows - 1) * gap));
}

static void accent_presets_ui(float w) {
    Context& c = ctx();
    static const ImVec4 colors[] = {
        ImVec4(0.063f, 0.725f, 0.506f, 1), ImVec4(0.078f, 0.722f, 0.651f, 1), ImVec4(0.055f, 0.647f, 0.914f, 1), ImVec4(0.231f, 0.510f, 0.965f, 1),
        ImVec4(0.961f, 0.620f, 0.043f, 1), ImVec4(0.976f, 0.451f, 0.086f, 1), ImVec4(0.957f, 0.247f, 0.369f, 1), ImVec4(0.518f, 0.800f, 0.086f, 1)};
    static const char* names[] = {"ui.accent_emerald", "ui.accent_teal", "ui.accent_sky", "ui.accent_blue", "ui.accent_amber", "ui.accent_orange", "ui.accent_rose", "ui.accent_lime"};
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const int n = 8;
    const float d = 22_dp;
    float step = (w - d) / (n - 1);
    ImU32 cur = ImGui::ColorConvertFloat4ToU32(raw(c.accent));
    for (int i = 0; i < n; i++) {
        ImVec2 cc(std::round(p.x + d * 0.5f + step * i), p.y + d * 0.5f + 2_dp);
        ImGui::SetCursorScreenPos(cc - ImVec2(d * 0.5f, d * 0.5f));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##acc", ImVec2(d, d))) c.accent.set(colors[i]);
        bool hov = ImGui::IsItemHovered();
        float h = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 20.f);
        tip(hov, &colors[i], ui_text(names[i]));
        ImGui::PopID();
        bool sel = ImGui::ColorConvertFloat4ToU32(colors[i]) == cur;
        if (sel) dl->AddCircle(cc, d * 0.5f + 1_dp, col(colors[i]), 0, 2_dp);
        dl->AddCircleFilled(cc, d * 0.5f - (sel ? 3.5_dp : 1_dp) + h * 1_dp, col(colors[i]));
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, d + 4_dp));
}

static void theme_files_ui(float w) {
    Context& c = ctx();
    if (c.theme_rescan.due(c.files_epoch)) c.theme_list = theme::list();
    int dbl = file_list("##themes", c.theme_list, c.theme_selected, std::string(), false, w, 4, ui_text("ui.no_themes"), TS_ICON_PALETTE);
    if (dbl >= 0) theme::load(c.theme_list[dbl].name);
    ImGui::Dummy(ImVec2(1, 2_dp));
    if (name_row("##newtheme", c.new_theme_name, ui_text("ui.new_theme_hint"), ui_text("ui.save"), w)) {
        if (theme::save(c.new_theme_name)) { c.new_theme_name.clear(); c.theme_selected = 0; }
    }
    ImGui::Dummy(ImVec2(1, 2_dp));
    const float h = 34_dp, gap = 8_dp;
    float third = std::floor((w - gap * 2.f) / 3.f);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool has_sel = c.theme_selected >= 0 && c.theme_selected < (int)c.theme_list.size();
    if (!has_sel) ImGui::BeginDisabled();
    if (small_button("##tload", TS_ICON_FOLDER_OPEN, ui_text("ui.load"), ImVec2(third, h))) theme::load(c.theme_list[c.theme_selected].name);
    ImGui::SetCursorScreenPos(p + ImVec2(third + gap, 0));
    c.theme_delete_armed = std::max(0.f, c.theme_delete_armed - c.dt);
    bool armed = c.theme_delete_armed > 0.f;
    if (small_button("##tdel", TS_ICON_TRASH_2, armed ? ui_text("ui.confirm_delete") : ui_text("ui.delete"), ImVec2(third, h), false, armed)) {
        if (armed) { theme::remove(c.theme_list[c.theme_selected].name); c.theme_selected = -1; c.theme_delete_armed = 0.f; }
        else c.theme_delete_armed = 3.f;
    }
    if (!has_sel) ImGui::EndDisabled();
    ImGui::SetCursorScreenPos(p + ImVec2((third + gap) * 2.f, 0));
    if (small_button("##treset", TS_ICON_ROTATE_CCW, ui_text("ui.reset"), ImVec2(w - (third + gap) * 2.f, h))) theme::reset();
    tip(ImGui::IsItemHovered(), "##treset", ui_text("ui.reset_theme_hint"));
    p.y += h + gap;
    float half = (w - gap) * 0.5f;
    ImGui::SetCursorScreenPos(p);
    if (small_button("##tcopy", TS_ICON_CLIPBOARD_COPY, ui_text("ui.copy"), ImVec2(half, h))) {
        std::string t = theme::export_text();
        ImGui::SetClipboardText(t.c_str());
        notify(ui_text("ui.theme_copied"), ui_text("ui.theme_copied_body"), Toast::Success, 2.5f);
    }
    ImGui::SetCursorScreenPos(p + ImVec2(half + gap, 0));
    if (small_button("##tpaste", TS_ICON_CLIPBOARD_PASTE, ui_text("ui.paste"), ImVec2(half, h))) {
        std::string err;
        const char* clip = ImGui::GetClipboardText();
        if (clip && theme::import_text(clip, &err)) notify(ui_text("ui.theme_applied"), "", Toast::Success, 2.5f);
        else notify(ui_text("ui.import_failed"), err.empty() ? ui_text("ui.clipboard_no_theme") : err, Toast::Error);
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
}

// a palette colour row: a plain colour setting, part of themes, no animation companion
static void palette_row(Group& g, bool dark, int idx, const char* id, const char* label) {
    Context& c = ctx();
    std::string full = std::string(dark ? "dark_" : "light_") + id;
    Item* it = g.add(IT_Color, full, label);
    it->s = make_setting(g.path(full), Kind::Color);
    it->s->cur.c = it->s->def.c = palette_default(dark).c[idx];
    it->s->owner = it;
    it->s->local = true;
    it->s->theme = true;
    it->alpha = idx == PAL_Border;
    it->visible = [dark] { return raw(ctx().dark) == dark; };
    c.pal[dark ? 1 : 0][idx] = it->s;
}

static std::vector<std::string> language_files(std::vector<std::string>* names) {
    std::vector<std::string> files;
    std::error_code ec;
    fs::path d(ctx().opt.language_dir);
    for (auto& e : fs::directory_iterator(d, ec)) {
        if (!e.is_regular_file()) continue;
        std::string ext = e.path().extension().string();
        if (ext != ".lang" && ext != ".json") continue;
        files.push_back(e.path().filename().string());
    }
    std::sort(files.begin(), files.end());
    if (names) {
        names->clear();
        for (auto& f : files) names->push_back(language_display_name((d / f).string()));
    }
    return files;
}

static void apply_language_setting() {
    Context& c = ctx();
    const std::string& v = raw(c.language);
    if (v.empty()) { reset_language(); return; }
    std::string err;
    std::string path = (fs::path(c.opt.language_dir) / v).string();
    if (!load_language(path.c_str(), &err)) notify(ui_text("ui.language_failed"), err, Toast::Error, 5.f);
    else if (!c.first_frame && ImGui::GetFrameCount() > 1) notify(language_display_name(path), ui_text("ui.language_loaded"), Toast::Success, 2.f);
}

void build_settings_tab() {
    Context& c = ctx();
    Tab& t = tab("Settings", TS_ICON_SETTINGS);
    t.builtin_ = true;
    c.settings_tab = &t;
    c.active_tab = nullptr;

    Subtab& cfg = t.subtab("Configs");
    Group& lib = cfg.group("Library", 0);
    lib.custom(config_list_ui);
    lib.custom(new_config_ui);
    lib.text("Double-click a config to load it. Files are stored in the configs folder.");
    Group& act = cfg.group("Actions", 1);
    act.custom(actions_ui);
    c.load_last = act.toggle("load_last", "Load last config on start", c.opt.load_last_config).local().tooltip("Opens with the config you used last time instead of the defaults.");
    c.load_last.setting()->history = false;

    // --- Theme ---
    Subtab& th = t.subtab("Theme");
    Group& pre = th.group("Presets", 0);
    pre.custom(presets_ui);
    Group& acc = th.group("Accent", 0);
    c.accent = acc.color("accent", "Accent colour", c.opt.accent, false).local().tooltip("Rainbow and pulse work here too: open the picker.");
    c.accent.setting()->theme = true;
    if (c.accent.setting()->fx) c.accent.setting()->fx->theme = true;
    acc.custom(accent_presets_ui);
    Group& files = th.group("Theme files", 0);
    files.custom(theme_files_ui);
    Group& colors = th.group("Colours", 1);
    struct { int idx; const char* id; const char* label; } rows[] = {
        {PAL_Bg, "bg", "Background"}, {PAL_Sidebar, "sidebar", "Sidebar"}, {PAL_Surface, "surface", "Cards"}, {PAL_Raised, "raised", "Controls"},
        {PAL_Hover, "hover", "Hover"}, {PAL_Border, "border", "Borders"}, {PAL_Text, "text", "Text"}, {PAL_Muted, "muted", "Secondary text"}, {PAL_Faint, "faint", "Faint text"}};
    for (bool dark : {true, false})
        for (auto& r : rows) palette_row(colors, dark, r.idx, r.id, r.label);
    colors.text("Edits apply to the current mode. Switch between dark and light to edit the other palette.");

    // --- Interface ---
    Subtab& uis = t.subtab("Interface");
    Group& look = uis.group("Appearance", 0);
    c.dark = look.toggle("dark", "Dark theme", c.opt.dark).local();
    c.dark.setting()->theme = true;
    c.scale_pct = look.slider("scale", "Interface scale", 75, 200, (int)std::lround(c.opt.scale * 100.f), "%d%%").local().tooltip("Applies when you let go of the slider. Text is redrawn at the new size, so it stays sharp.");
    c.anim_speed = look.slider("anim_speed", "Animation speed", 0.5f, 2.f, 1.f, "%.2fx").local();
    c.sidebar_collapsed = look.toggle("sidebar_collapsed", "Compact sidebar", false).local();
    {
        Item* li = look.add(IT_ComboText, "language", "Language");
        li->s = make_setting(look.path("language"), Kind::Text);
        li->s->owner = li;
        li->s->local = true;
        li->refresh = [](std::vector<std::string>& opts, std::vector<std::string>& vals) {
            std::vector<std::string> names;
            std::vector<std::string> files = language_files(&names);
            opts = {"English"};
            vals = {""};
            for (size_t i = 0; i < files.size(); i++) { opts.push_back(names[i]); vals.push_back(files[i]); }
        };
        li->refresh(li->options, li->values);
        li->s->on_change.push_back(apply_language_setting);
        c.language = Var<std::string>(li->s);
    }
    Group& a11y = uis.group("Accessibility", 1);
    c.reduced_motion = a11y.toggle("reduced_motion", "Reduce motion", false).local().tooltip("Fades instead of slides and zooms.");
    c.high_contrast = a11y.toggle("high_contrast", "High contrast", false).local().tooltip("Brighter text and visible edges.");
    c.high_contrast.setting()->theme = true;
    Group& in = uis.group("Input", 1);
    c.menu_key = in.keybind("menu_key", "Menu key", c.opt.menu_key, BindMode::Toggle).local();
    in.text("Shown and hidden with this key. Right-click a key to change how it triggers.");

    // the menu's size as a fraction of the display (x10000 per axis), like its position, so it keeps
    // its proportions across resolutions. (-1,-1) = Options::size at the current scale
    Setting* ms = make_setting("menu.extent", Kind::Vec2);
    ms->cur.v = ms->def.v = ImVec2(-1, -1);
    ms->local = true;
    ms->history = false;
    c.menu_size = Var<ImVec2>(ms);
    Setting* mp = make_setting("menu.pos", Kind::Vec2);
    mp->cur.v = mp->def.v = ImVec2(-1, -1);
    mp->local = true;
    mp->history = false;
    c.menu_pos = Var<ImVec2>(mp);
    Setting* lc = make_setting("configs.last", Kind::Text);
    lc->local = true;
    lc->history = false;
    c.last_config = Var<std::string>(lc);

    // load per-machine values now so the theme is right on the very first frame
    if (read_file(local_path(), c.local_blob)) config::decode(c.local_blob.data(), c.local_blob.size(), nullptr, true);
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
