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

    ts::shutdown();
    ImGui::DestroyContext();
    printf(g_fail ? "%d FAILED\n" : "smoke: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
