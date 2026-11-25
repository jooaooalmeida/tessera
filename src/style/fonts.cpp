// Tessera fonts: the embedded Inter and Lucide (stored as base85 text), the system UI font when an app
// asks for it, and system fonts merged in for scripts the text font lacks (Chinese, Japanese, Korean,
// Arabic, Hebrew...). System font files are memory-mapped, so a 20 MB CJK font costs address space,
// not memory, until glyphs from it are drawn.
#include "internal.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#ifdef IMGUI_ENABLE_FREETYPE
#include "misc/freetype/imgui_freetype.h"
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// windows.h defines these as macros; the single-header build compiles every file after this one
#undef near
#undef far
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ts {

namespace fonts {
#include "fonts/inter_medium.inc"
#include "fonts/inter_semibold.inc"
#include "fonts/lucide.inc"
} // namespace fonts

namespace {

// The embedded fonts are base85 text in chunks (tools/font_inc.py): 5 characters per 4 bytes.
std::vector<unsigned char> font_decode85(const char* const* chunks, unsigned int n, unsigned int bytes) {
    std::vector<unsigned char> out;
    out.reserve(bytes + 4);
    uint32_t digits[5];
    int k = 0;
    for (unsigned int i = 0; i < n; i++)
        for (const char* p = chunks[i]; *p; p++) {
            unsigned char ch = (unsigned char)*p;
            digits[k++] = ch >= '\\' ? ch - 36u : ch - 35u;
            if (k == 5) {
                uint32_t v = digits[0] + 85u * (digits[1] + 85u * (digits[2] + 85u * (digits[3] + 85u * digits[4])));
                for (int b = 0; b < 4; b++) out.push_back((unsigned char)(v >> (8 * b)));
                k = 0;
            }
        }
    out.resize(std::min<size_t>(out.size(), bytes));
    return out;
}

// A system font file mapped into memory for the rest of the process: ImGui's atlas reads glyphs from
// it on demand and may outlive Tessera (an app that shuts Tessera down keeps its ImGui context), so
// mappings are never undone. The same file is mapped once however often init() runs.
struct MappedFont { std::string path; const void* data = nullptr; size_t size = 0; };
std::vector<MappedFont>& mapped_fonts() { static std::vector<MappedFont> v; return v; }

const MappedFont* map_font(const std::string& path) {
    for (const MappedFont& m : mapped_fonts()) if (m.path == path) return m.data ? &m : nullptr;
    MappedFont m;
    m.path = path;
#if defined(_WIN32)
    std::wstring w = std::filesystem::path(path).wstring();
    HANDLE f = CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER sz;
        if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < (1ll << 30)) {
            HANDLE map = CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
            if (map) {
                m.data = MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0);
                m.size = (size_t)sz.QuadPart;
                CloseHandle(map);   // the view keeps the mapping alive
            }
        }
        CloseHandle(f);
    }
#else
    int fd = open(path.c_str(), O_RDONLY);
    if (fd >= 0) {
        struct stat st;
        if (fstat(fd, &st) == 0 && st.st_size > 0 && st.st_size < (1ll << 30)) {
            void* p = mmap(nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
            if (p != MAP_FAILED) { m.data = p; m.size = (size_t)st.st_size; }
        }
        close(fd);
    }
#endif
    mapped_fonts().push_back(m);
    return m.data ? &mapped_fonts().back() : nullptr;
}

struct FontFile { std::string path; int face = 0; };

std::string windows_fonts_dir() {
#if defined(_WIN32)
    wchar_t buf[MAX_PATH];
    UINT n = GetWindowsDirectoryW(buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return (std::filesystem::path(buf) / "Fonts").string();
    return "C:\\Windows\\Fonts";
#else
    return {};
#endif
}

// The OS's own UI font, regular and bold ("" when there is none we know of).
FontFile system_ui_font(bool bold) {
    std::vector<FontFile> c;
#if defined(_WIN32)
    std::string d = windows_fonts_dir() + "\\";
    c = bold ? std::vector<FontFile>{{d + "seguisb.ttf"}, {d + "segoeuib.ttf"}} : std::vector<FontFile>{{d + "segoeui.ttf"}};
#elif defined(__APPLE__)
    c = {{"/System/Library/Fonts/SFNS.ttf"}, {"/System/Library/Fonts/HelveticaNeue.ttc"}};   // bold: emboldened by FreeType
#else
    c = bold ? std::vector<FontFile>{{"/usr/share/fonts/truetype/noto/NotoSans-SemiBold.ttf"}, {"/usr/share/fonts/noto/NotoSans-SemiBold.ttf"},
                                     {"/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"}, {"/usr/share/fonts/noto/NotoSans-Bold.ttf"},
                                     {"/usr/share/fonts/truetype/ubuntu/Ubuntu-M.ttf"}, {"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},
                                     {"/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"}}
             : std::vector<FontFile>{{"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf"}, {"/usr/share/fonts/noto/NotoSans-Regular.ttf"},
                                     {"/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf"}, {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"},
                                     {"/usr/share/fonts/TTF/DejaVuSans.ttf"}};
#endif
    std::error_code ec;
    for (const FontFile& f : c) if (std::filesystem::exists(f.path, ec)) return f;
    return {};
}

// Fonts the OS has for scripts Inter lacks, in the order they're tried: Chinese, Japanese, Korean,
// then Arabic and Hebrew. Whichever exist are merged in; a glyph comes from the first that has it.
std::vector<FontFile> system_fallback_fonts() {
    std::vector<FontFile> c;
#if defined(_WIN32)
    std::string d = windows_fonts_dir() + "\\";
    c = {{d + "msyh.ttc"}, {d + "YuGothM.ttc"}, {d + "meiryo.ttc"}, {d + "malgun.ttf"}, {d + "segoeui.ttf"}, {d + "tahoma.ttf"}};
#elif defined(__APPLE__)
    c = {{"/System/Library/Fonts/PingFang.ttc"}, {"/System/Library/Fonts/Hiragino Sans GB.ttc"}, {"/System/Library/Fonts/AppleSDGothicNeo.ttc"},
         {"/System/Library/Fonts/GeezaPro.ttc"}, {"/System/Library/Fonts/SFArabic.ttf"}, {"/System/Library/Fonts/SFHebrew.ttf"},
         {"/System/Library/Fonts/Supplemental/Arial Unicode.ttf"}};
#else
    c = {{"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"}, {"/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc"},
         {"/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc"}, {"/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf"},
         {"/usr/share/fonts/truetype/wqy/wqy-microhei.ttc"}, {"/usr/share/fonts/truetype/noto/NotoSansArabic-Regular.ttf"},
         {"/usr/share/fonts/noto/NotoSansArabic-Regular.ttf"}, {"/usr/share/fonts/truetype/noto/NotoSansHebrew-Regular.ttf"},
         {"/usr/share/fonts/noto/NotoSansHebrew-Regular.ttf"}, {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}, {"/usr/share/fonts/TTF/DejaVuSans.ttf"}};
#endif
    std::vector<FontFile> r;
    std::error_code ec;
    for (const FontFile& f : c) if (std::filesystem::exists(f.path, ec)) r.push_back(f);
    return r;
}

// The fallbacks in use: the app's own (font::add_fallback) first, then the system's.
std::vector<FontFile>& app_fallbacks() { static std::vector<FontFile> v; return v; }
std::vector<std::string>& fallbacks_in_use() { static std::vector<std::string> v; return v; }

const ImWchar kIconRange[] = {TS_ICON_MIN, TS_ICON_MAX, 0};

ImFontConfig base_config(bool bold, bool synthetic_bold) {
    ImFontConfig cfg;
    (void)bold; (void)synthetic_bold;
#ifdef IMGUI_ENABLE_FREETYPE
    cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting | (synthetic_bold ? ImGuiFreeTypeLoaderFlags_Bold : 0);
#endif
    return cfg;
}

// Merge a mapped system font into dst (a fallback, or the text font itself when dst is null).
ImFont* add_mapped(const FontFile& f, float px, ImFont* dst, bool synthetic_bold) {
    const MappedFont* m = map_font(f.path);
    if (!m) return nullptr;
    ImFontConfig cfg = base_config(false, synthetic_bold);
    cfg.FontDataOwnedByAtlas = false;   // the mapping outlives the atlas's use of it
    cfg.FontNo = f.face;
    cfg.GlyphExcludeRanges = kIconRange;   // icons always come from Lucide
    if (dst) { cfg.MergeMode = true; cfg.DstFont = dst; }
    snprintf(cfg.Name, sizeof cfg.Name, "%s", std::filesystem::path(f.path).filename().string().c_str());
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void*)m->data, (int)m->size, px, &cfg);
}

void add_lucide(ImFont* dst, float px) {
    static std::vector<unsigned char> lucide = font_decode85(fonts::font_lucide_b85, fonts::font_lucide_b85_chunks, fonts::font_lucide_compressed_size);
    ImFontConfig icfg = base_config(false, false);
    icfg.MergeMode = true;
    icfg.DstFont = dst;
    icfg.GlyphMinAdvanceX = px * 1.1f;
    icfg.GlyphOffset = ImVec2(0.f, 1.5f);
    snprintf(icfg.Name, sizeof icfg.Name, "Lucide");
    ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(lucide.data(), (int)lucide.size(), px, &icfg, kIconRange);
}

// One weight of the text font, with the icons and the fallbacks merged in.
ImFont* add_text_font(bool bold, font::Face face, bool fallback, float px) {
    ImGuiIO& io = ImGui::GetIO();
    ImFont* f = nullptr;
    if (face == font::Face::System) {
        FontFile ui = system_ui_font(bold);
        bool synthetic = false;
        if (bold && ui.path.empty()) { ui = system_ui_font(false); synthetic = true; }   // no bold file: embolden the regular one
#if defined(__APPLE__)
        synthetic = bold;
#endif
        if (!ui.path.empty()) f = add_mapped(ui, px, nullptr, synthetic);
    }
    if (!f) {   // Inter (the default, and where no system font was found)
        static std::vector<unsigned char> medium = font_decode85(fonts::font_inter_medium_b85, fonts::font_inter_medium_b85_chunks, fonts::font_inter_medium_compressed_size);
        static std::vector<unsigned char> semibold = font_decode85(fonts::font_inter_semibold_b85, fonts::font_inter_semibold_b85_chunks, fonts::font_inter_semibold_compressed_size);
        std::vector<unsigned char>& data = bold ? semibold : medium;
        ImFontConfig cfg = base_config(bold, false);
        snprintf(cfg.Name, sizeof cfg.Name, bold ? "Inter SemiBold" : "Inter Medium");
        f = io.Fonts->AddFontFromMemoryCompressedTTF(data.data(), (int)data.size(), px, &cfg);
    }
    add_lucide(f, px);
    for (const FontFile& ff : app_fallbacks()) add_mapped(ff, px, f, false);
    if (fallback) for (const FontFile& ff : system_fallback_fonts()) if (add_mapped(ff, px, f, false) && !bold) fallbacks_in_use().push_back(ff.path);
    return f;
}

} // namespace

void load_fonts(const Options& o) {
    Context& c = ctx();
    fallbacks_in_use().clear();
    for (const FontFile& ff : app_fallbacks()) fallbacks_in_use().push_back(ff.path);
    c.body = add_text_font(false, o.text_font, o.system_fallback, o.font_size);
    c.bold = add_text_font(true, o.text_font, o.system_fallback, o.font_size);
    c.mono = ImGui::GetIO().Fonts->AddFontDefaultVector();   // ImGui's embedded monospace font, for code
    ImGui::GetIO().FontDefault = c.body;
    c.fonts_loaded = true;
}

// ---------------------------------------------------------------------------------------------
// ts::font
// ---------------------------------------------------------------------------------------------
void font::set(ImFont* b, ImFont* bd) { ctx().body = b; ctx().bold = bd ? bd : b; }
ImFont* font::get(style::Weight w) { return w == style::Weight::Bold ? ctx().bold : ctx().body; }
void font::set_mono(ImFont* f) { ctx().mono = f; }
ImFont* font::mono() { return ctx().mono ? ctx().mono : ctx().body; }

bool font::add_fallback(const char* path, int face_index) {
    std::error_code ec;
    if (!path || !std::filesystem::exists(path, ec)) return false;
    for (const FontFile& f : app_fallbacks()) if (f.path == path && f.face == face_index) return true;
    app_fallbacks().push_back({path, face_index});
    if (has_ctx() && ctx().fonts_loaded) {   // already running: merge it into the fonts now
        Context& c = ctx();
        if (!add_mapped(app_fallbacks().back(), c.opt.font_size, c.body, false)) return false;
        add_mapped(app_fallbacks().back(), c.opt.font_size, c.bold, false);
        fallbacks_in_use().insert(fallbacks_in_use().begin(), path);
    }
    return true;
}

std::vector<std::string> font::fallbacks() { return fallbacks_in_use(); }

} // namespace ts
