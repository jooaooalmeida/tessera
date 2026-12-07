// Headless smoke test, built from the single header: runs real frames (no GPU backend) with
// simulated input, and checks undo / redo, search, scale and languages end to end.
#define TESSERA_IMPLEMENTATION
#include "tessera.h"
#include "smoke.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

#ifdef _WIN32   // a crash prints a stack trace instead of exiting silently
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
static LONG WINAPI crash_trace(EXCEPTION_POINTERS* e) {
    HANDLE proc = GetCurrentProcess();
    SymInitialize(proc, nullptr, TRUE);
    void* frames[48];
    USHORT n = CaptureStackBackTrace(0, 48, frames, nullptr);
    printf("CRASH 0x%08lX at %p\n", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO* sym = (SYMBOL_INFO*)buf;
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    for (USHORT i = 0; i < n; i++) {
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD disp = 0;
        DWORD64 d64 = 0;
        bool have_sym = SymFromAddr(proc, (DWORD64)frames[i], &d64, sym);
        bool have_line = SymGetLineFromAddr64(proc, (DWORD64)frames[i], &disp, &line);
        printf("  %s  %s:%lu\n", have_sym ? sym->Name : "?", have_line ? line.FileName : "", have_line ? line.LineNumber : 0ul);
    }
    fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}
static const bool g_crash_trace = (SetUnhandledExceptionFilter(crash_trace), true);
#endif

int g_fail = 0;
ImVec2 g_display(1280, 800);

// the host's own ImGui code for the next frames (runs before ts::shell::render(), like a host's windows)
std::function<void()> g_host_ui;
std::function<void()> g_host_ui_after;   // after ts::shell::render()

void frame(int n, float dt) {
    for (int i = 0; i < n; i++) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = g_display;
        io.DeltaTime = dt;
        ImGui::NewFrame();
        if (g_host_ui) g_host_ui();
        ts::shell::render();
        if (g_host_ui_after) g_host_ui_after();
        ImGui::Render();
        // pretend to be a renderer: accept texture uploads
        ImDrawData* dd = ImGui::GetDrawData();
        if (!dd || !dd->Textures) continue;
        for (ImTextureData* t : *dd->Textures) {
            if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) { t->SetTexID((ImTextureID)1); t->SetStatus(ImTextureStatus_OK); }
            else if (t->Status == ImTextureStatus_WantDestroy) { t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
        }
    }
}

void click(ImVec2 p, int button) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(p.x, p.y); frame();
    io.AddMouseButtonEvent(button, true); frame();
    io.AddMouseButtonEvent(button, false); frame();
}

int main() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigMacOSXBehaviors = false;   // same modifier mapping on every platform
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

    ts::shell::Options o;
    o.config_dir = "/tmp/tessera-smoke";
    ts::shell::init(o);
    auto& g = ts::shell::tab("Aim", TS_ICON_CROSSHAIR).subtab("General").group("Targeting");
    auto on = g.toggle("enabled", "Enabled", true).color();
    auto fov = g.slider("fov", "Field of view", 1.f, 180.f, 90.f, "%.0f").hotkey(ImGuiKey_LeftAlt, 10.f);
    auto style = g.segmented("style", "Style", {"2D", "Corners", "3D"}, 1);
    auto curve = g.curve("curve", "Curve");
    auto names = g.list("names", "Names", {"a"});
    g.preview(120.f, [](ImDrawList* dl, ImVec2 a, ImVec2 b) { dl->AddRect(a, b, IM_COL32_WHITE); });
    auto& h = ts::shell::tab("Aim").subtab("General").group("Header");
    auto master = h.header_toggle("master", true);
    auto inner = h.slider("inner", "Inner", 0, 10, 3);
    ts::overlay::spectators([] { return std::vector<ts::overlay::Spectator>{{"kite", "Free cam"}}; });
    ts::overlay::watermark_ping([] { return 30.f; });
    frame(30);

    // undo / redo: one change = one step
    fov.set(42.f);
    frame(2);
    CHECK(ts::settings::can_undo());
    CHECK(ts::settings::undo() && fov.value() == 90.f);
    CHECK(ts::ctx().toasts.front().body == "Field of view: 42  \xE2\x86\x92  90");   // what changed, from -> to
    CHECK(ts::settings::redo() && fov.value() == 42.f);
    CHECK(ts::ctx().toasts.front().body == "Field of view: 90  \xE2\x86\x92  42");
    {   // key widgets show the chord
        auto panic = g.keybind("panic", "Panic");
        frame(2);
        panic.set(ts::Keybind(ImGuiMod_Ctrl | ImGuiKey_K, ts::BindMode::Hold));
        frame(2);
        CHECK(ts::settings::undo() && panic.value().key == ImGuiKey_None);
        CHECK(ts::ctx().toasts.front().body == "Panic: Ctrl+K  \xE2\x86\x92  None");
    }
    on.set(false);
    frame(2);
    CHECK(ts::settings::undo() && on.value() == true);
    CHECK(ts::ctx().toasts.front().body == "Enabled: Off  \xE2\x86\x92  On");
    // several settings changed in one go (like a config load) undo together
    ts::raw(style) = 2; ts::raw(inner) = 7; ts::raw(names).push_back("b");
    frame(2);
    CHECK(ts::settings::undo() && style.value() == 1 && inner.value() == 3 && names.value().size() == 1);
    CHECK(fov.value() == 42.f);

    // value binds: holding Alt shows 10 but configs and undo keep the real value
    io.AddKeyEvent(ImGuiKey_LeftAlt, true); io.AddKeyEvent(ImGuiMod_Alt, true);
    frame(2);
    CHECK(fov.value() == 10.f);
    CHECK(fov.setting()->stored().f == 42.f);
    io.AddKeyEvent(ImGuiKey_LeftAlt, false); io.AddKeyEvent(ImGuiMod_Alt, false);
    frame(2);
    CHECK(fov.value() == 42.f);
    CHECK(ts::settings::undo() && fov.value() == 90.f);   // the bind didn't leave history steps behind

    // an edit made while a bind holds its value is kept when the key is released
    fov.set(42.f);
    frame(2);
    io.AddKeyEvent(ImGuiKey_LeftAlt, true); io.AddKeyEvent(ImGuiMod_Alt, true);
    frame(2);
    CHECK(fov.value() == 10.f);
    ts::ctx().in_widget = true;   // what dragging the slider does
    fov.set(55.f);
    ts::ctx().in_widget = false;
    frame(2);
    CHECK(fov.value() == 55.f);    // the bind doesn't fight the drag
    io.AddKeyEvent(ImGuiKey_LeftAlt, false); io.AddKeyEvent(ImGuiMod_Alt, false);
    frame(2);
    CHECK(fov.value() == 55.f && fov.setting()->stored().f == 55.f);
    fov.set(42.f);
    frame(2);
    // the host writing the value (through bind(), Var::set) doesn't cancel the bind or lose the real value
    io.AddKeyEvent(ImGuiKey_LeftAlt, true); io.AddKeyEvent(ImGuiMod_Alt, true);
    frame(2);
    fov.set(70.f);
    frame(2);
    CHECK(fov.value() == 10.f);
    io.AddKeyEvent(ImGuiKey_LeftAlt, false); io.AddKeyEvent(ImGuiMod_Alt, false);
    frame(2);
    CHECK(fov.value() == 42.f);
    // two binds: an edit under a latched toggle doesn't switch off the other bind
    {
        auto twin = g.slider("twin", "Twin", 0.f, 100.f, 50.f, "%.0f").hotkey(ImGuiKey_T, 20.f, ts::BindMode::Toggle).hotkey(ImGuiKey_H, 90.f);
        frame(2);
        io.AddKeyEvent(ImGuiKey_T, true); frame(); io.AddKeyEvent(ImGuiKey_T, false); frame(2);
        CHECK(twin.value() == 20.f);
        ts::ctx().in_widget = true; twin.set(33.f); ts::ctx().in_widget = false;
        frame(2);
        CHECK(twin.value() == 33.f);
        io.AddKeyEvent(ImGuiKey_H, true); frame(2);
        CHECK(twin.value() == 90.f);     // the hold bind still applies
        io.AddKeyEvent(ImGuiKey_H, false); frame(2);
        io.AddKeyEvent(ImGuiKey_T, true); frame(); io.AddKeyEvent(ImGuiKey_T, false); frame(2);
        CHECK(twin.value() == 33.f);     // the user's edit is what's left once every bind lets go
    }

    // key chords: Ctrl+K toggles a keybind row
    auto chord = g.keybind("chord", "Chord", ImGuiMod_Ctrl | ImGuiKey_K, ts::BindMode::Toggle);
    frame();
    CHECK(!chord.active());
    io.AddKeyEvent(ImGuiMod_Ctrl, true); frame();
    io.AddKeyEvent(ImGuiKey_K, true); frame();
    io.AddKeyEvent(ImGuiKey_K, false); frame();
    io.AddKeyEvent(ImGuiMod_Ctrl, false); frame();
    CHECK(chord.active());

    // header toggle switches the whole group off (items still keep their values)
    master.set(false);
    frame(2);
    CHECK(inner.value() == 3);
    CHECK(!inner.active());        // greyed out by the header switch: not in effect
    CHECK(!master.active());
    master.set(true);
    CHECK(inner.active() && master.active());
    master.set(false);
    frame(2);

    // search: results and keyboard selection
    ts::shell::set_search("field");
    frame(3);
    CHECK(ts::shell_ui::state().search_items.size() == 1);
    ts::shell::set_search("");
    // search ignores case for accented letters too
    auto accent_item = g.toggle("acao", "A\xC3\xA7\xC3\xA3o r\xC3\xA1pida");
    ts::shell::set_search("A\xC3\x87\xC3\x83O R\xC3\x81PIDA");
    frame(3);
    CHECK(ts::shell_ui::state().search_items.size() == 1);
    ts::shell::set_search("");
    (void)accent_item;

    // animated colour
    ts::ColorFx fx; fx.mode = 1; fx.speed = 2.f;
    ts::set_color_fx(on.color_var().setting(), fx);
    ImVec4 a = on.color_var().live();
    frame(20);
    ImVec4 b = on.color_var().live();
    CHECK(a.x != b.x || a.y != b.y || a.z != b.z);   // rainbow moves

    // active() is the same on every handle; an attached colour follows its toggle
    auto on_by_path = ts::settings::get<bool>("aim.general.enabled");
    CHECK(on_by_path.valid() && on_by_path.active() == on.active());
    CHECK(on.color_var().active() == on.active());
    // enabled_if greys a row out, and a greyed-out row is not in effect
    auto gated = g.toggle("gated", "Gated", true).enabled_if([=] { return style.value() == 2; });
    CHECK(!gated.active());
    style.set(2);
    CHECK(gated.active());
    style.set(1);
    CHECK(ts::settings::get<float>("aim.general.fov").active());   // a slider in a usable row is in effect

    // scale: everything lays out again at 150%, and back
    ts::shell::set_scale(1.5f);
    frame(5);
    CHECK(ts::shell::scale() == 1.5f);
    ts::shell::set_scale(1.f);
    frame(5);

    // open every built-in page once (draw paths for all widgets)
    for (auto& t : ts::ctx().tabs)
        for (size_t i = 0; i < t->subs_.size(); i++) { ts::shell::select(t->name(), (int)i); frame(3); }

    // right-click a row opens its menu; a group menu via the header
    ts::shell::select("Aim");
    frame(10);
    click(ImVec2(640, 400), 1);
    frame(10);

    // languages: the template round-trips, and a translation renames things
    std::filesystem::create_directories("/tmp/tessera-smoke");
    CHECK(ts::i18n::export_template("/tmp/tessera-smoke/en.lang"));
    {   // components name their option lists (component::Strings)
        std::ifstream f("/tmp/tessera-smoke/en.lang");
        std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(t.find("aim.general.style.options = 2D | Corners | 3D") != std::string::npos);
    }
    CHECK(ts::i18n::load_text("aim = Mira\naim.general.fov = Campo de visão\naim.general.style.options = 2D | Cantos | 3D\nui.results = %d resultados\n"));
    frame(2);
    CHECK(ts::shell::tabs()[0]->label() == "Mira");
    CHECK(fov.row()->label == "Campo de visão");
    {
        ts::Value v;
        v.kind = ts::Kind::Int;
        v.i = 1;
        CHECK(ts::format_value(*style.row(), v) == "Cantos");
    }
    CHECK(!ts::i18n::load_text("ui.results = %s broken\n") || strcmp(ts::ui_text("ui.results"), "%d results") == 0);   // placeholder mismatch is ignored
    ts::i18n::reset();
    CHECK(fov.row()->label == "Field of view");
    // list rows that finished leaving are dropped (nothing piles up over a session)
    {
        ts::shell::select("Aim");
        frame(5);
        for (int i = 0; i < 20; i++) { ts::raw(names).push_back("n" + std::to_string(i)); frame(); ts::raw(names).pop_back(); frame(); }
        frame(90);
        CHECK(ts::detail::RowAccess::list_entries(*static_cast<ts::component::List*>(names.row()->comp.get())) == names.value().size());
    }

    // the curve editor: undo sees point edits
    curve.set(ts::Curve{{0.f, 0.f}, {0.5f, 0.7f}, {1.f, 1.f}});
    frame(2);
    CHECK(ts::settings::undo() && curve.value().points.size() == 5);

    // reduced motion and high contrast don't break anything
    ts::settings::get<bool>("settings.interface.reduced_motion").set(true);
    ts::settings::get<bool>("settings.interface.high_contrast").set(true);
    frame(10);

    // the menu's size is a share of the screen: it keeps its proportions at another resolution
    {
        ts::shell::set_open(true);
        ts::raw(ts::ctx().menu_size) = ImVec2(6000.f, 7000.f);   // 60% x 70%
        frame(30);
        ImGuiWindow* mw = ImGui::FindWindowByName("##tessera");
        CHECK(mw && mw->Size.x == 768.f && mw->Size.y == 560.f);
        g_display = ImVec2(2560, 1600);
        frame(5);
        CHECK(mw->Size.x == 1536.f && mw->Size.y == 1120.f);
        g_display = ImVec2(1280, 800);
        ts::raw(ts::ctx().menu_size) = ImVec2(100.f, 100.f);     // tiny: the layout's minimum wins
        frame(5);
        CHECK(mw->Size.x == 620.f && mw->Size.y == 440.f);
        ts::ctx().menu_size.set(ImVec2(-1, -1));
        frame(5);
    }

    // fades: colours that stand out from the background fade faster, so a panel fades as one;
    // disabled dimming stays plain
    {
        ImVec4 white(1, 1, 1, 1), surface = ts::ctx().theme.surface;
        ts::push_fade(0.5f);
        float text_a = ts::style_alpha_for(white), card_a = ts::style_alpha_for(surface);
        ts::pop_fade();
        CHECK(text_a < card_a && card_a > 0.45f && text_a < 0.3f);
        // a panel's base fades over the first half, its content over the second
        ts::push_panel_fade(0.25f);
        CHECK(((ts::panel_col(white) >> IM_COL32_A_SHIFT) & 0xFF) == 128);
        CHECK(((ts::col(white) >> IM_COL32_A_SHIFT) & 0xFF) == 0);
        ts::pop_fade();
        ts::push_panel_fade(0.75f);
        CHECK(((ts::panel_col(white) >> IM_COL32_A_SHIFT) & 0xFF) == 255);
        CHECK(((ts::col(surface) >> IM_COL32_A_SHIFT) & 0xFF) > 110);
        ts::pop_fade();
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.5f);   // what BeginDisabled does
        CHECK(std::fabs(ts::style_alpha_for(white) - 0.5f) < 1e-4f);
        ImGui::PopStyleVar();
    }

    // a toast's hover animation entry goes away with the toast
    {
        ts::shell::notify("Bye", "", ts::shell::Toast::Info, 0.05f);
        ImGuiID id = ImHashStr("tessera_toast") ^ ts::ctx().toast_counter;
        frame(2);
        CHECK(ts::ctx().anims.count(id) == 1);
        frame(120);
        CHECK(ts::ctx().anims.count(id) == 0);
    }

    // shutdown with another ImGui context current leaves that context's fonts alone
    {
        ImGuiContext* mine = ImGui::GetCurrentContext();
        ImGuiContext* other = ImGui::CreateContext();
        ImGui::SetCurrentContext(other);
        ImGui::GetIO().Fonts->AddFontDefault();
        int other_fonts = ImGui::GetIO().Fonts->Fonts.Size;
        ts::shell::shutdown();
        CHECK(ImGui::GetIO().Fonts->Fonts.Size == other_fonts);
        ImGui::DestroyContext(other);
        ImGui::SetCurrentContext(mine);
        ts::shell::init(o);
        frame(3);
    }

    // shutdown + init starts clean: no doubled fonts, no strings from the old context
    {
        CHECK(ts::i18n::load_text("ui.search_placeholder = Procurar\n"));
        frame(2);
        CHECK(strcmp(ts::ui_text("ui.search_placeholder"), "Procurar") == 0);
        int fonts = ImGui::GetIO().Fonts->Fonts.Size;
        // a saved interface scale and menu size come back as they were (no rescaling at startup)
        ts::shell::set_scale(1.5f);
        frame(5);
        ts::raw(ts::ctx().menu_size) = ImVec2(5000.f, 6000.f);
        ts::ctx().menu_size.set(ImVec2(5000.f, 6000.f));
        frame(30);   // the per-machine file saves itself
        ts::shell::shutdown();
        ts::shell::init(o);
        frame(3);
        CHECK(ts::shell::scale() == 1.5f);
        CHECK(ts::raw(ts::ctx().menu_size).x == 5000.f && ts::raw(ts::ctx().menu_size).y == 6000.f);
        ts::shell::set_scale(1.f);
        ts::ctx().menu_size.set(ImVec2(-1, -1));
        frame(30);
        CHECK(ImGui::GetIO().Fonts->Fonts.Size == fonts);
        CHECK(ts::i18n::load_text("ui.search_placeholder = Suchen\n"));   // same language counter as before
        CHECK(strcmp(ts::ui_text("ui.search_placeholder"), "Suchen") == 0);
        ts::shell::tab("Again").group("G").toggle("x", "X");
        frame(10);
    }

    // built-in overlays are opt-in: no watermark and no binds means no Settings > Overlays
    {
        auto overlays_sub = [] {
            for (auto& s : ts::ctx().settings_tab->subs_) if (s->slug_ == "overlays") return s.get();
            return (ts::detail::SubtabState*)nullptr;
        };
        std::error_code ec;
        std::filesystem::remove_all("/tmp/tessera-smoke-ov", ec);
        ts::shell::Options q = o;
        q.config_dir = "/tmp/tessera-smoke-ov";
        q.watermark = false;
        ts::shell::shutdown();
        ts::shell::init(q);
        auto vol = ts::shell::tab("App").group("Audio").slider("vol", "Volume", 0, 100, 50);
        frame(3);
        CHECK(!overlays_sub());
        CHECK(ts::ctx().overlays.empty());
        CHECK(!ts::ctx().by_path.count("overlays.watermark.enabled"));
        ts::overlay::watermark_ping([] { return 30.f; });   // harmless without the watermark
        ts::overlay::watermark_segments([] { return std::vector<std::string>{"x"}; });
        frame(2);
        // a value bind made at run time brings in the keybind list (and the subtab)
        vol.hotkey(ImGuiKey_F5, 10);
        vol.setting()->vb->def.s.clear();   // as if the user added it from the right-click menu: saved in configs
        frame(2);
        CHECK(overlays_sub() && ts::ctx().keybinds_registered);
        CHECK(ts::ctx().overlays.size() == 1);
        ts::settings::get<bool>("overlays.keybinds.enabled").set(true);
        ts::settings::get<ImVec2>("overlays.keybinds.anchor").set(ImVec2(1234, 5678));
        CHECK(ts::config::save("ov"));
        frame(30);   // the per-machine file saves itself

        // next start: the bind only comes with the config, so the list is registered late and
        // still gets its saved state (config) and position (per-machine)
        ts::shell::shutdown();
        ts::shell::init(q);
        auto vol2 = ts::shell::tab("App").group("Audio").slider("vol", "Volume", 0, 100, 50);
        (void)vol2;
        frame(3);
        CHECK(ts::ctx().keybinds_registered && overlays_sub());
        CHECK(ts::raw(ts::settings::get<bool>("overlays.keybinds.enabled")) == true);
        ImVec2 at = ts::raw(ts::settings::get<ImVec2>("overlays.keybinds.anchor"));
        CHECK(at.x == 1234 && at.y == 5678);
        frame(3);
        CHECK(!ts::ctx().config_dirty);

        // forced off: never registered. A custom overlay of the app's own brings the subtab back
        q.keybind_list = ts::shell::KeybindListMode::Never;
        ts::shell::shutdown();
        ts::shell::init(q);
        ts::shell::tab("App").group("Keys").keybind("panic", "Panic", ImGuiKey_F6);
        frame(3);
        CHECK(!ts::ctx().keybinds_registered && !overlays_sub());
        // a host-controlled overlay isn't listed: still no subtab, and its visibility is never saved
        ts::overlay::Opts host_opts;
        host_opts.listed = false;
        auto& hosted = ts::overlay::custom("bar", "Bar", [](ImDrawList*, ImVec2, float) { return ImVec2(10, 10); }, host_opts);
        frame(2);
        CHECK(!overlays_sub() && hosted.visible());
        std::vector<uint8_t> shown_blob = ts::config::encode();
        hosted.set_visible(false);
        CHECK(ts::config::encode() == shown_blob);                         // not written
        CHECK(ts::config::decode(shown_blob.data(), shown_blob.size()) && !hosted.visible());   // not reset by a load
        CHECK(!ts::ctx().by_path["overlays.bar.enabled"]->history);       // not undoable
        ts::overlay::custom("mine", "Mine", [](ImDrawList*, ImVec2, float) { return ImVec2(10, 10); });
        frame(2);
        ts::detail::SubtabState* sub = overlays_sub();
        CHECK(sub && !sub->groups_.empty() && sub->groups_[0]->items_.size() == 1 && sub->groups_[0]->items_[0]->id == "mine");

        // the default host: watermark first, the keybind list right after it, then the app's own
        ts::shell::shutdown();
        ts::shell::init(o);
        ts::overlay::custom("mine", "Mine", [](ImDrawList*, ImVec2, float) { return ImVec2(10, 10); });
        ts::shell::tab("App").group("Keys").keybind("panic", "Panic", ImGuiKey_F6);
        frame(3);
        sub = overlays_sub();
        CHECK(sub);
        if (sub) {
            auto& items = sub->groups_[0]->items_;
            CHECK(items.size() == 3 && items[0]->id == "watermark" && items[1]->id == "keybinds" && items[2]->id == "mine");
            // an overlay's own options sit in a group the page doesn't show (its right-click menu)
            bool found = false;
            for (auto& g : sub->groups_)
                for (auto& it : g->items_)
                    if (it->id == "keybinds_all") found = g->hidden_ && !it->searchable;
            CHECK(found);
        }
        CHECK(ts::ctx().overlays.size() == 3 && ts::ctx().overlays[1]->id() == "keybinds");
        std::filesystem::remove_all("/tmp/tessera-smoke-ov", ec);
    }

    // a host built only from the public UI toolkit (tests/toolkit_host.cpp sees just the public header)
    {   // an attachment on a slider: the swatch sits on the label line and the right-click menu acts on it
        auto gain = ts::shell::tab("Attach").group("Mixer").slider("gain", "Gain", 0.f, 10.f, 5.f).color(ImVec4(1, 0, 0, 1));
        ts::shell::set_open(true);
        CHECK(ts::shell::select("Attach"));
        io.AddMousePosEvent(-100.f, -100.f);
        frame(60);
        ts::Row* row = gain.row();
        CHECK(row->swatch_max.x > row->swatch_min.x && row->swatch_max.y - row->swatch_min.y > 1.f);
        gain.set(7.f);
        gain.color_var().set(ImVec4(0, 0, 1, 1));
        frame(5);
        ImVec2 at((row->swatch_min.x + row->swatch_max.x) * 0.5f, (row->swatch_min.y + row->swatch_max.y) * 0.5f);
        click(at, 1);
        frame(30);
        click(ImVec2(at.x + 30.f, at.y + ts::style::dp(2) + ts::style::dp(6) + ts::style::dp(15)));   // Reset to default
        frame(30);
        CHECK(gain.color_var().value().x == 1.f && gain.color_var().value().z == 0.f);   // the colour went back
        CHECK(gain.value() == 7.f);                                                        // the slider didn't
    }

    toolkit_host(o);
    // a user component gets undo, configs, clamping, value binds, the right-click menu and search
    component_test(o);
    // a user overlay gets its Settings rows, placement, fades, translations and typed lookup
    overlay_test(o);
    // the built-in components modelled on shadcn's catalogue
    library_test(o);
    shell_test(o);
    expansion_test(o);

    // a saved language whose file was deleted: one warning on start, then English
    {
        namespace fs = std::filesystem;
        ts::shell::Options lo = o;
        lo.config_dir = "/tmp/tessera-smoke-lang/configs";
        lo.language_dir = "/tmp/tessera-smoke-lang/lang";
        std::error_code ec;
        fs::remove_all("/tmp/tessera-smoke-lang", ec);
        fs::create_directories(lo.language_dir);
        { std::ofstream f(lo.language_dir + "/xx.lang"); f << "aim = Xx\n"; }
        ts::shell::shutdown();
        ts::shell::init(lo);
        frame(3);
        ts::settings::get<std::string>("settings.interface.language").set("xx.lang");
        frame(90);   // per-machine values save themselves shortly after a change
        ts::shell::shutdown();
        fs::remove(lo.language_dir + "/xx.lang", ec);
        ts::shell::init(lo);
        frame(5);
        CHECK(ts::ctx().toasts.size() == 1);
        CHECK(ts::settings::get<std::string>("settings.interface.language").value().empty());
        frame(30);   // closed without touching anything: the file must still forget the language
        ts::shell::shutdown();
        ts::shell::init(lo);
        frame(5);
        CHECK(ts::ctx().toasts.empty());   // the next start doesn't warn again
        ts::shell::shutdown();
        fs::remove_all("/tmp/tessera-smoke-lang", ec);
        ts::shell::init(o);
        frame(3);
    }

    ts::shell::shutdown();
    ImGui::DestroyContext();
    printf(g_fail ? "%d FAILED\n" : "smoke: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
