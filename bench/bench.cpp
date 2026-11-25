// Tessera benchmarks: what the menu costs per frame, headless (no GPU: CPU time from NewFrame to
// Render plus the draw data's size), and what search, configs and matching cost.
//   tessera_bench                 every benchmark, a table on stdout
//   tessera_bench --quick         fewer frames (a quick look; noisier)
//   tessera_bench --csv out.csv   also write the results as CSV (to compare runs)
// Build it in Release for numbers that mean something:
//   cmake --build build --config Release --target tessera_bench
// It registers ~9000 config keys (rows plus their key-bind companions), more than the 21-bit keys
// of the config format hold without a few collisions, so it prints some "config key collision"
// lines; a debug build stops on them (IM_ASSERT), which is why it wants Release.
#include <tessera/tessera.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

struct Result {
    std::string name;
    double mean = 0, p50 = 0, p95 = 0, max = 0;   // ms
    int vertices = 0, commands = 0;               // the last frame's draw data (frame benchmarks)
    int samples = 0;
};
std::vector<Result> g_results;
int g_frames = 300;   // measured frames per frame benchmark
float g_angle = 0.f;

Result summarize(std::string name, std::vector<double> t) {
    Result r;
    r.name = std::move(name);
    r.samples = (int)t.size();
    if (t.empty()) return r;
    std::sort(t.begin(), t.end());
    double sum = 0;
    for (double v : t) sum += v;
    r.mean = sum / t.size();
    r.p50 = t[t.size() / 2];
    r.p95 = t[std::min(t.size() - 1, (size_t)(t.size() * 0.95))];
    r.max = t.back();
    return r;
}

// One headless frame, like a host's: accepts texture uploads the way a renderer would.
double frame(const std::function<void()>& before = nullptr) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1600, 1000);
    io.DeltaTime = 1.f / 60.f;
    Clock::time_point t = Clock::now();
    ImGui::NewFrame();
    if (before) before();
    ts::shell::render();
    ImGui::Render();
    double ms = ms_since(t);
    ImDrawData* dd = ImGui::GetDrawData();
    if (dd && dd->Textures)
        for (ImTextureData* tex : *dd->Textures) {
            if (tex->Status == ImTextureStatus_WantCreate || tex->Status == ImTextureStatus_WantUpdates) { tex->SetTexID((ImTextureID)1); tex->SetStatus(ImTextureStatus_OK); }
            else if (tex->Status == ImTextureStatus_WantDestroy) { tex->SetTexID(ImTextureID_Invalid); tex->SetStatus(ImTextureStatus_Destroyed); }
        }
    return ms;
}

// Frames of the menu as it stands: warm up (animations settle), then measure.
void bench_frames(const char* name, const std::function<void()>& each = nullptr) {
    for (int i = 0; i < 90; i++) frame(each);
    std::vector<double> t;
    t.reserve(g_frames);
    for (int i = 0; i < g_frames; i++) t.push_back(frame(each));
    Result r = summarize(name, t);
    if (ImDrawData* dd = ImGui::GetDrawData()) {
        r.vertices = dd->TotalVtxCount;
        for (ImDrawList* l : dd->CmdLists) r.commands += l->CmdBuffer.Size;
    }
    g_results.push_back(r);
}

// Times fn n times.
void bench_calls(const char* name, int n, const std::function<void(int)>& fn) {
    std::vector<double> t;
    t.reserve(n);
    for (int i = 0; i < n; i++) {
        Clock::time_point s = Clock::now();
        fn(i);
        t.push_back(ms_since(s));
    }
    g_results.push_back(summarize(name, t));
}

// A page of `groups` cards with `rows` mixed rows each.
ts::shell::Tab& build_page(const char* name, int groups, int rows) {
    ts::shell::Tab& tab = ts::shell::tab(name, TS_ICON_LAYERS);
    for (int g = 0; g < groups; g++) {
        std::string gname = "Group " + std::to_string(g + 1);
        ts::shell::Group& grp = tab.group(gname);
        for (int r = 0; r < rows; r++) {
            std::string id = "g" + std::to_string(g) + "_r" + std::to_string(r);   // a page's groups share its settings path
            std::string label = "Setting " + std::to_string(g * rows + r + 1);
            switch (r % 8) {
            case 0: grp.toggle(id, label, r % 3 == 0); break;
            case 1: grp.slider(id, "Field of view " + label, 0.f, 180.f, 90.f, "%.0f"); break;
            case 2: grp.combo(id, label, {"Low", "Medium", "High", "Ultra"}, 1); break;
            case 3: grp.color(id, label, ImVec4(0.2f, 0.8f, 0.6f, 1.f)); break;
            case 4: grp.keybind(id, label, ImGuiKey_None); break;
            case 5: grp.segmented(id, label, {"2D", "3D", "Off"}, 0); break;
            case 6: grp.multi(id, label, {"Head", "Chest", "Arms", "Legs"}, 3); break;
            default: grp.input(id, label, "text", "hint"); break;
            }
        }
    }
    return tab;
}

void print_table() {
    printf("\n%-44s %9s %9s %9s %9s %9s %7s\n", "benchmark", "mean ms", "p50", "p95", "max", "vertices", "cmds");
    printf("%s\n", std::string(102, '-').c_str());
    for (const Result& r : g_results) {
        printf("%-44s %9.3f %9.3f %9.3f %9.3f", r.name.c_str(), r.mean, r.p50, r.p95, r.max);
        if (r.vertices) printf(" %9d %7d", r.vertices, r.commands);
        printf("\n");
    }
}

void write_csv(const char* path) {
    std::FILE* f = std::fopen(path, "wb");
    if (!f) { printf("can't write %s\n", path); return; }
    std::fprintf(f, "benchmark,samples,mean_ms,p50_ms,p95_ms,max_ms,vertices,commands\n");
    for (const Result& r : g_results)
        std::fprintf(f, "\"%s\",%d,%.4f,%.4f,%.4f,%.4f,%d,%d\n", r.name.c_str(), r.samples, r.mean, r.p50, r.p95, r.max, r.vertices, r.commands);
    std::fclose(f);
    printf("\nwrote %s\n", path);
}

} // namespace

int main(int argc, char** argv) {
    const char* csv = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--quick")) g_frames = 60;
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc) csv = argv[++i];
        else { printf("usage: tessera_bench [--quick] [--csv out.csv]\n"); return 1; }
    }
#if !defined(NDEBUG)
    printf("note: a debug build; build in Release for meaningful numbers\n");
#endif
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.AddMousePosEvent(-100.f, -100.f);

    std::error_code ec;
    std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "tessera-bench";
    std::filesystem::remove_all(dir, ec);
    ts::shell::Options o;
    o.config_dir = dir.string();
    o.size = ImVec2(900, 640);
    ts::shell::init(o);

    // ---- frames -------------------------------------------------------------------------------------
    ts::shell::Tab& small = build_page("Small", 4, 8);       // 32 rows: a typical page
    ts::shell::Tab& large = build_page("Large", 24, 25);     // 600 rows on one page
    build_page("Bulk", 40, 100);                              // 4000 more settings in the app, never shown
    ts::overlay::Graph& graph = ts::overlay::graph("bench_graph", "Speed", "u/s", 0.f, 400.f);
    ts::overlay::spectators([] { return std::vector<ts::overlay::Spectator>{{"kite", "Free cam"}, {"marlow", "First person"}}; });

    ts::shell::set_open(false);
    bench_frames("menu closed (watermark, spectators, graph)", [&] { graph.push(200.f + 100.f * std::sin(g_angle += 0.05f)); });
    ts::shell::set_open(true);
    ts::shell::open(small);
    bench_frames("menu open, page of 32 rows");
    ts::shell::open(large);
    bench_frames("menu open, page of 600 rows");
    ts::shell::open(small);
    int k = 0;
    bench_frames("menu open, a setting changing every frame", [&] { ts::settings::get<bool>("small.g0_r0").set(++k % 2 == 0); });
    ts::shell::set_search("feild of veiw");   // typos: fuzzy search over all 4632 rows
    bench_frames("search results (fuzzy, 4600 rows)");
    ts::shell::set_search("qzxv wkjp");
    bench_frames("search, no results (4600 rows)");
    ts::shell::set_search("");
    {
        int n = 0;
        const char* queries[] = {"s", "se", "set", "sett", "setti", "settin", "setting", "setting 1"};
        bench_frames("search, typing a letter every frame", [&] { ts::shell::set_search(queries[n++ % 8]); });
        ts::shell::set_search("");
    }

    // ---- configs -----------------------------------------------------------------------------------
    for (int i = 0; i < 30; i++) frame();
    bench_calls("config save (4632 settings)", 20, [](int i) { ts::config::save("bench" + std::to_string(i % 2)); });
    bench_calls("config load (4632 settings)", 20, [](int i) { ts::config::load("bench" + std::to_string(i % 2)); frame(); });
    bench_calls("config list (2 configs)", 50, [](int) { (void)ts::config::list(); });

    // ---- undo ---------------------------------------------------------------------------------------
    bench_calls("undo + redo, one change", 50, [&](int i) {
        ts::settings::get<float>("small.g0_r1").set((float)(i % 180));
        frame();
        ts::settings::undo();
        ts::settings::redo();
    });

    // ---- matching -----------------------------------------------------------------------------------
    {
        std::vector<std::string> hay;
        for (int i = 0; i < 10000; i++) hay.push_back("Visuals World Setting " + std::to_string(i) + " field of view distance");
        int hits = 0;
        bench_calls("ui::match, 10000 strings (typo query)", 20, [&](int) {
            for (const std::string& h : hay) hits += ts::ui::match(h, "feild of veiw") >= 0;
        });
        if (hits < 0) printf("%d\n", hits);
    }

    print_table();
    if (csv) write_csv(csv);
    ts::shell::shutdown();
    ImGui::DestroyContext();
    std::filesystem::remove_all(dir, ec);
    return 0;
}
