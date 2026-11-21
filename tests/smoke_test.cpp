// Headless smoke test, built from the single header: runs real frames (no GPU backend) with
// simulated input, and checks undo / redo, search, scale and languages end to end.
#define TESSERA_IMPLEMENTATION
#include "tessera.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

static int g_fail = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); g_fail++; } } while (0)

static void frame(int n = 1) {
    for (int i = 0; i < n; i++) {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1280, 800);
        io.DeltaTime = 1.f / 60.f;
        ImGui::NewFrame();
        ts::render();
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

static void click(ImVec2 p, int button = 0) {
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

    ts::Options o;
    o.config_dir = "/tmp/tessera-smoke";
    ts::init(o);
    auto& g = ts::tab("Aim", TS_ICON_CROSSHAIR).subtab("General").group("Targeting");
    auto on = g.toggle("enabled", "Enabled", true).keybind(ImGuiMod_Ctrl | ImGuiKey_K, ts::BindMode::Toggle).color();
    auto fov = g.slider("fov", "Field of view", 1.f, 180.f, 90.f, "%.0f").hotkey(ImGuiKey_LeftAlt, 10.f);
    auto style = g.segmented("style", "Style", {"2D", "Corners", "3D"}, 1);
    auto curve = g.curve("curve", "Curve");
    auto names = g.list("names", "Names", {"a"});
    g.preview(120.f, [](ImDrawList* dl, ImVec2 a, ImVec2 b) { dl->AddRect(a, b, IM_COL32_WHITE); });
    auto& h = ts::tab("Aim").subtab("General").group("Header");
    auto master = h.header_toggle("master", true);
    auto inner = h.slider("inner", "Inner", 0, 10, 3);
    ts::overlay::spectators([] { return std::vector<ts::Spectator>{{"kite", "Free cam"}}; });
    ts::overlay::watermark_ping([] { return 30.f; });
    frame(30);

    // undo / redo: one change = one step
    fov.set(42.f);
    frame(2);
    CHECK(ts::can_undo());
    CHECK(ts::undo() && *fov == 90.f);
    CHECK(ts::redo() && *fov == 42.f);
    // several settings changed in one go (like a config load) undo together
    *style = 2; *inner = 7; names->push_back("b");
    frame(2);
    CHECK(ts::undo() && *style == 1 && *inner == 3 && names->size() == 1);
    CHECK(*fov == 42.f);

    // value binds: holding Alt shows 10 but configs and undo keep the real value
    io.AddKeyEvent(ImGuiKey_LeftAlt, true); io.AddKeyEvent(ImGuiMod_Alt, true);
    frame(2);
    CHECK(*fov == 10.f);
    CHECK(fov.setting()->stored().f == 42.f);
    io.AddKeyEvent(ImGuiKey_LeftAlt, false); io.AddKeyEvent(ImGuiMod_Alt, false);
    frame(2);
    CHECK(*fov == 42.f);
    CHECK(ts::undo() && *fov == 90.f);   // the bind didn't leave history steps behind

    // an edit made while a bind holds its value is kept when the key is released
    fov.set(42.f);
    frame(2);
    io.AddKeyEvent(ImGuiKey_LeftAlt, true); io.AddKeyEvent(ImGuiMod_Alt, true);
    frame(2);
    CHECK(*fov == 10.f);
    ts::ctx().in_widget = true;   // what dragging the slider does
    fov.set(55.f);
    ts::ctx().in_widget = false;
    frame(2);
    CHECK(*fov == 55.f);    // the bind doesn't fight the drag
    io.AddKeyEvent(ImGuiKey_LeftAlt, false); io.AddKeyEvent(ImGuiMod_Alt, false);
    frame(2);
    CHECK(*fov == 55.f && fov.setting()->stored().f == 55.f);
    fov.set(42.f);
    frame(2);
    // the host writing the value (through bind(), Var::set) doesn't cancel the bind or lose the real value
    io.AddKeyEvent(ImGuiKey_LeftAlt, true); io.AddKeyEvent(ImGuiMod_Alt, true);
    frame(2);
    fov.set(70.f);
    frame(2);
    CHECK(*fov == 10.f);
    io.AddKeyEvent(ImGuiKey_LeftAlt, false); io.AddKeyEvent(ImGuiMod_Alt, false);
    frame(2);
    CHECK(*fov == 42.f);
    // two binds: an edit under a latched toggle doesn't switch off the other bind
    {
        auto twin = g.slider("twin", "Twin", 0.f, 100.f, 50.f, "%.0f").hotkey(ImGuiKey_T, 20.f, ts::BindMode::Toggle).hotkey(ImGuiKey_H, 90.f);
        frame(2);
        io.AddKeyEvent(ImGuiKey_T, true); frame(); io.AddKeyEvent(ImGuiKey_T, false); frame(2);
        CHECK(*twin == 20.f);
        ts::ctx().in_widget = true; twin.set(33.f); ts::ctx().in_widget = false;
        frame(2);
        CHECK(*twin == 33.f);
        io.AddKeyEvent(ImGuiKey_H, true); frame(2);
        CHECK(*twin == 90.f);     // the hold bind still applies
        io.AddKeyEvent(ImGuiKey_H, false); frame(2);
        io.AddKeyEvent(ImGuiKey_T, true); frame(); io.AddKeyEvent(ImGuiKey_T, false); frame(2);
        CHECK(*twin == 33.f);     // the user's edit is what's left once every bind lets go
    }

    // key chords: Ctrl+K toggles the attached key
    CHECK(!on.active());
    io.AddKeyEvent(ImGuiMod_Ctrl, true); frame();
    io.AddKeyEvent(ImGuiKey_K, true); frame();
    io.AddKeyEvent(ImGuiKey_K, false); frame();
    io.AddKeyEvent(ImGuiMod_Ctrl, false); frame();
    CHECK(on.active());

    // header toggle switches the whole group off (items still keep their values)
    master.set(false);
    frame(2);
    CHECK(*inner == 3);

    // search: results and keyboard selection
    ts::set_search("field");
    frame(3);
    CHECK(ts::ctx().search_count == 1);
    ts::set_search("");
    // search ignores case for accented letters too
    auto accent_item = g.toggle("acao", "A\xC3\xA7\xC3\xA3o r\xC3\xA1pida");
    ts::set_search("A\xC3\x87\xC3\x83O R\xC3\x81PIDA");
    frame(3);
    CHECK(ts::ctx().search_count == 1);
    ts::set_search("");
    (void)accent_item;

    // animated colour
    ts::ColorFx fx; fx.mode = 1; fx.speed = 2.f;
    ts::set_color_fx(on.color_var().setting(), fx);
    ImVec4 a = ts::live(on.color_var());
    frame(20);
    ImVec4 b = ts::live(on.color_var());
    CHECK(a.x != b.x || a.y != b.y || a.z != b.z);   // rainbow moves

    // scale: everything lays out again at 150%, and back
    ts::set_scale(1.5f);
    frame(5);
    CHECK(ts::scale() == 1.5f);
    ts::set_scale(1.f);
    frame(5);

    // open every built-in page once (draw paths for all widgets)
    for (auto& t : ts::ctx().tabs)
        for (size_t i = 0; i < t->subs_.size(); i++) { ts::select(t->name(), (int)i); frame(3); }

    // right-click a row opens its menu; a group menu via the header
    ts::select("Aim");
    frame(10);
    click(ImVec2(640, 400), 1);
    frame(10);

    // languages: the template round-trips, and a translation renames things
    std::filesystem::create_directories("/tmp/tessera-smoke");
    CHECK(ts::export_language_template("/tmp/tessera-smoke/en.lang"));
    CHECK(ts::load_language_text("aim = Mira\naim.general.fov = Campo de visão\nui.results = %d resultados\n"));
    frame(2);
    CHECK(ts::ctx().tabs[0]->label_ == "Mira");
    CHECK(fov.item()->label == "Campo de visão");
    CHECK(!ts::load_language_text("ui.results = %s broken\n") || strcmp(ts::ui("ui.results"), "%d results") == 0);   // placeholder mismatch is ignored
    ts::reset_language();
    CHECK(fov.item()->label == "Field of view");
    (void)curve;

    // reduced motion and high contrast don't break anything
    ts::get<bool>("settings.interface.reduced_motion").set(true);
    ts::get<bool>("settings.interface.high_contrast").set(true);
    frame(10);

    // a toast's hover animation entry goes away with the toast
    {
        ts::notify("Bye", "", ts::Toast::Info, 0.05f);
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
        ts::shutdown();
        CHECK(ImGui::GetIO().Fonts->Fonts.Size == other_fonts);
        ImGui::DestroyContext(other);
        ImGui::SetCurrentContext(mine);
        ts::init(o);
        frame(3);
    }

    // shutdown + init starts clean: no doubled fonts, no strings from the old context
    {
        CHECK(ts::load_language_text("ui.search_placeholder = Procurar\n"));
        frame(2);
        CHECK(strcmp(ts::ui("ui.search_placeholder"), "Procurar") == 0);
        int fonts = ImGui::GetIO().Fonts->Fonts.Size;
        ts::shutdown();
        ts::init(o);
        CHECK(ImGui::GetIO().Fonts->Fonts.Size == fonts);
        CHECK(ts::load_language_text("ui.search_placeholder = Suchen\n"));   // same language counter as before
        CHECK(strcmp(ts::ui("ui.search_placeholder"), "Suchen") == 0);
        ts::tab("Again").group("G").toggle("x", "X");
        frame(10);
    }

    ts::shutdown();
    ImGui::DestroyContext();
    printf(g_fail ? "%d FAILED\n" : "smoke: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
