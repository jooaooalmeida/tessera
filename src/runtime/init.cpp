// Tessera setup: init, shutdown, fonts, navigation.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

#ifdef IMGUI_ENABLE_FREETYPE
#include "misc/freetype/imgui_freetype.h"
#endif

namespace ts {

namespace fonts {
#include "fonts/inter_medium.inc"
#include "fonts/inter_semibold.inc"
#include "fonts/lucide.inc"
} // namespace fonts

// ---------------------------------------------------------------------------------------------
// Init / fonts
// ---------------------------------------------------------------------------------------------
void font::set(ImFont* b, ImFont* bd) { ctx().body = b; ctx().bold = bd ? bd : b; }
ImFont* font::get(style::Weight w) { return w == style::Weight::Bold ? ctx().bold : ctx().body; }
void font::set_mono(ImFont* f) { ctx().mono = f; }
ImFont* font::mono() { return ctx().mono ? ctx().mono : ctx().body; }

static ImFont* add_font(const unsigned char* data, unsigned int size, float px) {
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
#ifdef IMGUI_ENABLE_FREETYPE
    cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
#endif
    ImFont* f = io.Fonts->AddFontFromMemoryCompressedTTF(data, (int)size, px, &cfg);
    ImFontConfig icfg;
    icfg.MergeMode = true;
    icfg.GlyphMinAdvanceX = px * 1.1f;
    icfg.GlyphOffset = ImVec2(0.f, 1.5f);
#ifdef IMGUI_ENABLE_FREETYPE
    icfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
#endif
    static const ImWchar icon_ranges[] = {TS_ICON_MIN, TS_ICON_MAX, 0};
    io.Fonts->AddFontFromMemoryCompressedTTF(fonts::font_lucide_compressed_data, (int)fonts::font_lucide_compressed_size, px, &icfg, icon_ranges);
    return f;
}

void shell::init(const Options& o) {
    IM_ASSERT(ImGui::GetCurrentContext() && "create the ImGui context first");
    if (g_ctx) shutdown();
    g_ctx = new Context();
    Context& c = *g_ctx;
    c.opt = o;
    c.open = o.start_open;
    c.open_t = 0.f;
    c.scale = o.scale;
    g_dp = o.scale;
    detail::g_round = o.scale;
    detail::g_dense = 1.f;
    c.fs = o.font_size * o.scale;
    c.user_name = o.user_name;
    c.user_status = o.user_status;
    c.avatar = o.avatar;
    if (o.load_fonts) {
        c.body = add_font(fonts::font_inter_medium_compressed_data, fonts::font_inter_medium_compressed_size, o.font_size);
        c.bold = add_font(fonts::font_inter_semibold_compressed_data, fonts::font_inter_semibold_compressed_size, o.font_size);
        c.mono = ImGui::GetIO().Fonts->AddFontDefaultVector();   // ImGui's embedded monospace font, for code
        ImGui::GetIO().FontDefault = c.body;
        c.fonts_loaded = true;
    }
    build_settings_tab();          // configs are core: always present, always last
    apply_palettes_to_theme();
    c.theme = c.target;
    overlays_init();
}

const Options& shell::options() { return ctx().opt; }
const std::string& shell::user_name() { return ctx().user_name; }

void shell::shutdown() {
    shell_ui_reset();
    if (!g_ctx) return;
    // fonts we added go with us, so init() again doesn't stack a second copy in the atlas
    if (g_ctx->fonts_loaded && ImGui::GetCurrentContext()) {
        ImGuiIO& io = ImGui::GetIO();
        for (ImFont* f : {g_ctx->body, g_ctx->bold, g_ctx->mono}) {
            // another ImGui context may be current (multi-context hosts, a recreated context):
            // only touch fonts that live in this atlas
            if (!f || f->OwnerAtlas != io.Fonts || !io.Fonts->Fonts.contains(f)) continue;
            if (io.FontDefault == f) io.FontDefault = nullptr;
            io.Fonts->RemoveFont(f);
        }
    }
    delete g_ctx;
    g_ctx = nullptr;
    g_dp = 1.f;
}
bool shell::is_open() { return ctx().open; }
void shell::set_open(bool o) { ctx().open = o; }
void shell::toggle() { ctx().open = !ctx().open; }
bool shell::select(std::string_view name, int sub) {
    Context& c = ctx();
    for (auto& t : c.tabs)
        if (t->name_ == name || t->slug_ == name || t->label_ == name) {
            c.active_tab = t.get();
            t->active_ = std::max(0, std::min(sub, (int)t->subs_.size() - 1));
            c.search[0] = 0;
            return true;
        }
    return false;
}
void shell::set_search(std::string_view text) { snprintf(ctx().search, sizeof ctx().search, "%.*s", (int)text.size(), text.data()); }
void shell::set_user(std::string_view name, std::string_view status, ImTextureID avatar) {
    Context& c = ctx();
    c.user_name = std::string(name);
    c.user_status = std::string(status);
    c.user_status_text = Text();
    c.avatar = avatar;
}
void shell::set_user(std::string_view name, const Text& status, ImTextureID avatar) {
    set_user(name, std::string_view(), avatar);
    ctx().user_status_text = status;
    ctx().app_strings[status.key] = status.fallback;
}
void theme::set_dark(bool d) { ctx().dark.set(d); }
void theme::set_accent(ImVec4 a) { ctx().accent.set(a); }
void theme::set_density(style::Density d) { ctx().density.set((int)d); }
void theme::set_roundness(float r) { ctx().roundness.set((int)std::lround(std::clamp(r, 0.f, 2.f) * 100.f)); }
void shell::set_scale(float s) { ctx().scale_pct.set((int)std::lround(clampf(s, 0.75f, 2.f) * 100.f)); }
float shell::scale() { return ctx().scale; }

} // namespace ts
