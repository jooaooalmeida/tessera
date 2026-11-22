// Config codec tests. Headless: needs an ImGui context but no backend.
#include "internal.h"

#include <cstdio>

static int g_fail = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); g_fail++; } } while (0)

int main() {
    ImGui::CreateContext();
    ts::Options o;
    o.load_fonts = false;
    o.config_dir = "/tmp/tessera-test-configs";
    ts::init(o);

    auto& g = ts::tab("Aim").subtab("General").group("Targeting");
    auto on = g.toggle("enabled", "Enabled").keybind(ImGuiKey_F).color(ImVec4(1, 0, 0, 1));
    auto fov = g.slider("fov", "FOV", 1.f, 180.f, 90.f, "%.0f");
    auto smooth = g.slider("smooth", "Smooth", 0.f, 1.f, 0.5f, "%.3f");
    auto odd = g.slider("odd", "Odd", 0.f, 1.f, 0.f, "%.3f");
    auto count = g.slider("count", "Count", -100, 100, 0);
    auto bone = g.combo("bone", "Bone", {"Head", "Neck", "Chest"});
    auto boxes = g.multi("boxes", "Boxes", {"A", "B", "C", "D"});
    auto tint = g.color("tint", "Tint", ImVec4(1, 1, 1, 1));
    auto key = g.keybind("key", "Key");
    auto name = g.input("name", "Name");
    auto range = g.range("range", "Range", 0.f, 500.f, 10.f, 20.f);

    // defaults only: version + crc
    auto empty = ts::config::encode();
    CHECK(empty.size() == 2);
    printf("empty config: %zu bytes, \"%s\"\n", empty.size(), ts::config::to_text(empty).c_str());

    ts::raw(on) = true;
    ts::raw(fov) = 42.f;
    ts::raw(smooth) = 0.125f;
    ts::raw(odd) = 0.1234567f;            // needs raw f32
    ts::raw(count) = -37;
    ts::raw(bone) = 2;
    ts::raw(boxes) = 0b1010;
    ts::raw(tint) = ImVec4(0.2f, 0.4f, 0.6f, 0.8f);
    ts::raw(key) = ts::Keybind{ImGuiKey_MouseX1, ts::BindMode::Toggle};
    ts::raw(name) = "hello \xC3\xA9";
    ts::raw(range) = ImVec2(80.f, 160.f);
    on.keybind_var().set(ts::Keybind{ImGuiKey_G, ts::BindMode::Always});
    on.color_var().set(ImVec4(0, 1, 0, 1));

    auto blob = ts::config::encode();
    std::string text = ts::config::to_text(blob);
    printf("13 changed values: %zu bytes, %zu chars: %s\n", blob.size(), text.size(), text.c_str());

    ts::config::reset();
    CHECK(on.value() == false && fov.value() == 90.f && count.value() == 0 && name.value().empty());

    std::string err;
    CHECK(ts::config::import_text(text, &err));
    CHECK(on.value() == true);
    CHECK(fov.value() == 42.f);
    CHECK(smooth.value() == 0.125f);
    CHECK(odd.value() == 0.1234567f);
    CHECK(count.value() == -37);
    CHECK(bone.value() == 2);
    CHECK(boxes.value() == 0b1010);
    CHECK(ImGui::ColorConvertFloat4ToU32(tint.value()) == ImGui::ColorConvertFloat4ToU32(ImVec4(0.2f, 0.4f, 0.6f, 0.8f)));
    CHECK(key.value().key == ImGuiKey_MouseX1 && key.value().mode == ts::BindMode::Toggle);
    CHECK(name.value() == "hello \xC3\xA9");
    CHECK(range.value().x == 80.f && range.value().y == 160.f);
    CHECK(on.keybind_var().value().key == ImGuiKey_G && on.keybind_var().value().mode == ts::BindMode::Always);

    // whitespace and line breaks in a paste are fine
    std::string spaced = text.substr(0, 7) + "\n  " + text.substr(7);
    CHECK(ts::config::import_text(spaced, &err));

    // a changed character is caught by the checksum (and nothing is applied)
    ts::raw(fov) = 10.f;
    std::string bad = text;
    bad[bad.size() / 2] = bad[bad.size() / 2] == 'a' ? 'b' : 'a';
    CHECK(!ts::config::import_text(bad, &err));
    printf("damaged paste -> \"%s\"\n", err.c_str());
    CHECK(fov.value() == 10.f);

    // truncated paste
    CHECK(!ts::config::import_text(text.substr(0, text.size() - 6), &err));
    printf("truncated paste -> \"%s\"\n", err.c_str());

    // garbage
    CHECK(!ts::config::import_text("hello world, not a config", &err));
    printf("garbage -> \"%s\"\n", err.c_str());

    // newer format version
    std::vector<uint8_t> newer = blob;
    newer[0] = 9;
    CHECK(!ts::config::decode(newer.data(), newer.size(), &err));
    printf("newer version -> \"%s\"\n", err.c_str());

    // unknown keys (a setting removed in a later build) are skipped, the rest applies
    {
        std::vector<uint8_t> b = {1, 0};
        uint32_t k = (0x1ABCDEu << 3) | 2;                    // unknown number entry
        b.push_back((uint8_t)k); b.push_back((uint8_t)(k >> 8)); b.push_back((uint8_t)(k >> 16)); b.push_back(0x7C);
        uint32_t fk = (ts::path_key("aim.general.fov") << 3) | 2;   // fov = 7
        b.push_back((uint8_t)fk); b.push_back((uint8_t)(fk >> 8)); b.push_back((uint8_t)(fk >> 16)); b.push_back((uint8_t)(14 << 2));
        uint8_t crc = 0;
        for (size_t i = 2; i < b.size(); i++) { crc ^= b[i]; for (int j = 0; j < 8; j++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 7) : (uint8_t)(crc << 1); }
        b[1] = crc;
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(fov.value() == 7.f);
    }

    // base85 edge cases: every tail length round-trips
    for (size_t n = 0; n < 12; n++) {
        std::vector<uint8_t> raw(n);
        for (size_t i = 0; i < n; i++) raw[i] = (uint8_t)(i * 97 + 255);
        std::vector<uint8_t> back;
        CHECK(ts::config::from_text(ts::config::to_text(raw), back) && back == raw);
    }

    // key chords (modifiers) round-trip
    ts::raw(key) = ts::Keybind(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P, ts::BindMode::Toggle);
    {
        auto b = ts::config::encode();
        ts::raw(key) = ts::Keybind();
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(key.value().key == ImGuiKey_P && key.value().mods == (ImGuiMod_Ctrl | ImGuiMod_Shift) && key.value().mode == ts::BindMode::Toggle);
    }

    // lists round-trip
    auto friends = g.list("friends", "Friends", {"alpha"});
    ts::raw(friends) = {"bravo", "charlie delta", "Ã©cho"};
    {
        auto b = ts::config::encode();
        ts::raw(friends).clear();
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(friends.value().size() == 3 && friends.value()[1] == "charlie delta" && friends.value()[2] == "Ã©cho");
    }

    // group copy / paste: only that group's settings are touched
    {
        auto& other = ts::tab("Aim").subtab("General").group("Other");
        auto lone = other.slider("lone", "Lone", 0, 10, 5);
        ts::raw(lone) = 9;
        ts::raw(fov) = 33.f;
        auto in_targeting = [&](ts::Setting& s) { return s.owner && s.owner->group == &g; };
        auto b = ts::encode_filtered(in_targeting);
        ts::raw(fov) = 90.f;
        ts::raw(lone) = 1;
        int matched = 0, entries = 0;
        auto in_other = [&](ts::Setting& s) { return s.owner && s.owner->group == &other; };
        CHECK(ts::decode_filtered(b.data(), b.size(), &err, in_other, &matched, &entries));   // dry run
        CHECK(entries > 0 && matched == 0);                                                  // wrong group: detected
        CHECK(ts::decode_filtered(b.data(), b.size(), &err, in_targeting));
        CHECK(fov.value() == 33.f && lone.value() == 1);
    }

    // a value bind's temporary value never reaches a config
    {
        ts::raw(fov) = 50.f;
        ts::Setting* s = fov.setting();
        s->saved = ts::get_value(s);
        s->overridden = true;
        ts::raw(fov) = 10.f;                       // what the bind holds while its key is down
        auto b = ts::config::encode();
        s->overridden = false;
        ts::raw(fov) = 50.f;
        ts::raw(fov) = 1.f;
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(fov.value() == 50.f);
        // and binds themselves serialise
        std::vector<ts::ValueBind> binds(2);
        binds[0].key = ts::Keybind(ImGuiMod_Alt | ImGuiKey_Q, ts::BindMode::Hold);
        binds[0].value.kind = ts::Kind::Float; binds[0].value.f = 12.5f;
        binds[1].key = ts::Keybind(ImGuiKey_MouseX2);
        binds[1].action = ts::VB_Toggle;
        binds[1].value.kind = ts::Kind::Float; binds[1].value.f = 3.f;
        std::string t = ts::vb_serialize(binds);
        std::vector<ts::ValueBind> back;
        ts::vb_parse(s, t, back);
        CHECK(back.size() == 2 && back[0].value.f == 12.5f && back[0].key.mods == ImGuiMod_Alt && back[1].action == ts::VB_Toggle);
        printf("value binds: \"%s\"\n", t.c_str());
    }

    // bezier: endpoints and a linear curve
    CHECK(std::fabs(ts::bezier(ImVec4(0.f, 0.f, 1.f, 1.f), 0.3f) - 0.3f) < 0.01f);
    CHECK(ts::bezier(ImVec4(0.25f, 0.1f, 0.25f, 1.f), 0.f) < 0.001f && ts::bezier(ImVec4(0.25f, 0.1f, 0.25f, 1.f), 1.f) > 0.999f);

    // point curves: smooth through every point, never past them
    {
        ts::Curve lin;
        CHECK(std::fabs(lin.eval(0.3f) - 0.3f) < 1e-4f);
        ts::Curve c{{0.f, 0.f}, {0.3f, 0.8f}, {0.6f, 0.2f}, {1.f, 1.f}};
        for (auto& q : c.points) CHECK(std::fabs(c.eval(q.x) - q.y) < 1e-4f);   // passes through
        bool inside = true, smooth = true;
        float prev = c.eval(0.f);
        for (int i = 1; i <= 1000; i++) {
            float x = i / 1000.f, y = c.eval(x);
            if (y < -1e-4f || y > 1.0001f) inside = false;
            // between neighbouring points it stays within their values (no overshoot)
            for (size_t k = 0; k + 1 < c.points.size(); k++)
                if (x >= c.points[k].x && x <= c.points[k + 1].x) {
                    float lo = std::min(c.points[k].y, c.points[k + 1].y), hi = std::max(c.points[k].y, c.points[k + 1].y);
                    if (y < lo - 1e-4f || y > hi + 1e-4f) inside = false;
                }
            if (std::fabs(y - prev) > 0.02f) smooth = false;   // no jumps
            prev = y;
        }
        CHECK(inside && smooth);
        ts::Curve ease = ts::Curve::from_bezier(ImVec4(0.25f, 0.1f, 0.25f, 1.f));
        CHECK(ease.points.size() == 5 && ease.eval(0.f) == 0.f && ease.eval(1.f) == 1.f);
        CHECK(std::fabs(ease.eval(0.5f) - ts::bezier(ImVec4(0.25f, 0.1f, 0.25f, 1.f), 0.5f)) < 0.03f);

        auto curve = ts::tab("Aim").subtab("General").group("Curves").curve("smooth_curve", "Curve");
        ts::raw(curve) = ts::Curve{{0.f, 0.1f}, {0.2f, 0.5f}, {0.45f, 0.45f}, {0.8f, 0.9f}, {1.f, 0.95f}};
        std::string t = ts::config::export_text();
        ts::config::reset();
        CHECK(curve.value().points.size() == 5);   // the default (ease)
        CHECK(ts::config::import_text(t, &err));
        CHECK(curve.value() == (ts::Curve{{0.f, 0.1f}, {0.2f, 0.5f}, {0.45f, 0.45f}, {0.8f, 0.9f}, {1.f, 0.95f}}));
        // a bad curve from a config or the clipboard comes back in shape
        ts::Value v;
        CHECK(ts::value_from_text(ts::Kind::Curve, "0.5,0.5; 0.2,2; -1,0.3; 0.205,0.4; 3,1", v));
        CHECK(v.cv.points.size() == 4 && v.cv.points.front().x == 0.f && v.cv.points.back().x == 1.f);   // 0.205 is too close to 0.2
        CHECK(v.cv.points[1].y == 1.f);   // clamped into the unit square
        CHECK(ts::value_from_text(ts::Kind::Curve, ts::value_to_text(ts::get_value(curve.setting())).c_str(), v) && v.cv == curve.value());
        // a point the editor leaves exactly 0.01 from the end (or a neighbour) survives a reload
        ts::raw(curve) = ts::Curve{{0.f, 0.f}, {0.56f, 0.4f}, {0.57f, 0.5f}, {1.f - 0.01f, 0.9f}, {1.f, 1.f}};
        std::string edge = ts::config::export_text();
        ts::config::reset();
        CHECK(ts::config::import_text(edge, &err) && curve.value().points.size() == 5);
        ts::Curve many;
        many.points.clear();
        for (int i = 0; i < 40; i++) many.points.push_back(ImVec2(i / 39.f, 0.5f));
        ts::normalize_curve(many);
        CHECK((int)many.points.size() == ts::Curve::kMaxPoints && many.points.back().x == 1.f);
        // JSON: points or a bezier
        CHECK(ts::load_layout(R"({ "tabs": [ { "name": "Aim", "subtabs": [ { "name": "General", "groups": [ { "name": "Curves", "items": [
            { "type": "curve", "id": "json_points", "default": [[0, 0], [0.5, 0.8], [1, 1]] },
            { "type": "curve", "id": "json_bezier", "default": [0.42, 0, 0.58, 1] } ] } ] } ] } ] })", &err));
        CHECK(ts::get<ts::Curve>("aim.general.json_points").value().points.size() == 3);
        CHECK(ts::get<ts::Curve>("aim.general.json_bezier").value().points.size() == 5);
        ts::config::reset();
    }

    // themes: only theme settings travel
    {
        std::string t = ts::theme::export_text();
        CHECK(ts::theme::import_text(t, &err));
        ts::raw(fov) = 33.f;
        CHECK(!ts::theme::import_text(ts::config::export_text(), &err));   // a config is not a theme
        ts::config::reset();
    }

    // multi-selects keep every bit, up to 60 options (a double would drop bits past 53)
    {
        std::vector<std::string> sixty(60, "x");
        auto big = ts::tab("Aim").subtab("General").group("Big").multi("big", "Big", sixty);
        uint64_t want = (1ull << 59) | (1ull << 54) | 1ull;
        ts::raw(big) = want;
        int saved_count = count.value();
        ts::raw(count) = -2000000000;    // ints decode exactly too (count's range is -100..100, so this also clamps)
        std::string t = ts::config::export_text();
        ts::raw(big) = 0;
        CHECK(ts::config::import_text(t, &err));
        CHECK(big.value() == want);
        CHECK(count.value() == -100);
        ts::raw(big) = 0; ts::raw(count) = saved_count;
    }

    // shared configs can't push values outside what the widget allows
    {
        ts::raw(fov) = 9999.f; ts::raw(bone) = 7; ts::raw(boxes) = ~0ull; ts::raw(range) = ImVec2(900.f, -50.f);
        std::string t = ts::config::export_text();
        ts::config::reset();
        CHECK(ts::config::import_text(t, &err));
        CHECK(fov.value() == 180.f);
        CHECK(bone.value() == 2);
        CHECK(boxes.value() == 0b1111);
        CHECK(range.value().x == 0.f && range.value().y == 500.f);
        ts::config::reset();
        // the same check backs right-click > Paste value
        ts::Value v; v.kind = ts::Kind::Float; v.f = -5.f;
        ts::clamp_value(fov.setting(), v);
        CHECK(v.f == 1.f);
        // and value binds read from a config
        std::vector<ts::ValueBind> vb;
        ts::vb_parse(fov.setting(), "LeftAlt:0|0|500", vb);
        CHECK(vb.size() == 1 && vb[0].value.f == 180.f);
    }

    // a default outside the range on purpose (-1 = nothing chosen) survives loading any config
    {
        auto pick = ts::tab("Aim").subtab("General").group("Pick").combo("pick", "Pick", {"A", "B"}, -1);
        ts::raw(fov) = 50.f;
        CHECK(ts::config::import_text(ts::config::export_text(), &err));
        CHECK(pick.value() == -1 && pick.setting()->is_default());
        ts::config::reset();
    }

    // a key code ImGui doesn't know is dropped instead of reaching its key tables
    {
        std::vector<uint8_t> b = {1, 0};
        uint32_t k = (key.setting()->key << 3) | 5;
        b.push_back((uint8_t)k); b.push_back((uint8_t)(k >> 8)); b.push_back((uint8_t)(k >> 16));
        b.push_back(0x80); b.push_back(0x20);   // varint 0x1000 = key code 0x400, outside the named keys
        uint8_t crc = 0;
        for (size_t i = 2; i < b.size(); i++) { crc ^= b[i]; for (int j = 0; j < 8; j++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1); }
        b[1] = crc;
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(key.value().key == ImGuiKey_None);
        ts::config::reset();
    }

    // an entry saved under another type (the setting changed type since) leaves the default alone
    {
        std::vector<uint8_t> b = {1, 0};
        uint32_t k = (count.setting()->key << 3) | 7;   // count is an int; 7 = bytes
        b.push_back((uint8_t)k); b.push_back((uint8_t)(k >> 8)); b.push_back((uint8_t)(k >> 16));
        b.push_back(2); b.push_back('4'); b.push_back('2');
        uint8_t crc = 0;
        for (size_t i = 2; i < b.size(); i++) { crc ^= b[i]; for (int j = 0; j < 8; j++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1); }
        b[1] = crc;
        ts::raw(count) = 5;
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(count.value() == 0);
    }

    // a key chip shows held modifiers while it waits for the key
    {
        ImGui::GetIO().ConfigMacOSXBehaviors = false;
        char b[64];
        ts::key_label(ts::Keybind(ImGuiKey_None, ts::BindMode::Hold, ImGuiMod_Ctrl | ImGuiMod_Shift), b, sizeof b);
        CHECK(strcmp(b, "Ctrl+Shift+") == 0);
        ts::key_label(ts::Keybind(), b, sizeof b);
        CHECK(strcmp(b, "None") == 0);
    }

    // rename never replaces another config
    {
        ts::raw(fov) = 11.f; CHECK(ts::config::save("rename a"));
        ts::raw(fov) = 22.f; CHECK(ts::config::save("rename b"));
        CHECK(!ts::config::rename("rename a", "rename b"));
        CHECK(ts::config::load("rename b") && fov.value() == 22.f);
        CHECK(ts::config::rename("rename a", "rename c"));
        CHECK(ts::config::load("rename c") && fov.value() == 11.f);
        ts::config::remove("rename b"); ts::config::remove("rename c");
        ts::config::reset();
    }

    // a layout that fails halfway leaves nothing behind
    {
        ts::raw(fov) = 42.f;
        size_t tabs = ts::ctx().tabs.size(), settings = ts::ctx().settings.size(), items = g.items_.size();
        std::string lerr;
        bool ok = ts::load_layout(R"({ "tabs": [
            { "name": "Aim", "subtabs": [ { "name": "General", "groups": [ { "name": "Targeting", "items": [
                { "type": "toggle", "id": "from_json", "label": "From JSON" },
                { "type": "slider", "id": "fov", "label": "Reused", "min": 0, "max": 10, "default": 3 } ] } ] } ] },
            { "name": "Broken", "groups": [ { "name": "G", "items": [
                { "type": "slider", "id": "ok", "label": "Ok", "min": 0, "max": 5 },
                { "type": "no_such_widget", "id": "bad" } ] } ] } ] })", &lerr);
        CHECK(!ok && !lerr.empty());
        CHECK(ts::ctx().tabs.size() == tabs);
        CHECK(ts::ctx().settings.size() == settings);
        CHECK(g.items_.size() == items);
        CHECK(!ts::get<bool>("aim.general.from_json").valid());
        CHECK(!ts::get<float>("broken.ok").valid() && !ts::get<int>("broken.ok").valid());
        CHECK(fov.setting()->owner == fov.item());
        CHECK(fov.value() == 42.f && fov.setting()->def.f == 90.f);   // a re-used id gets its value and default back
        ts::config::reset();
    }

    // files
    ts::raw(fov) = 7.f;
    CHECK(ts::config::save("test one"));
    ts::raw(fov) = 1.f;
    CHECK(ts::config::load("test one"));
    CHECK(fov.value() == 7.f);
    CHECK(ts::config::remove("test one"));

    ts::shutdown();
    ImGui::DestroyContext();
    printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
