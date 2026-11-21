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

    *on = true;
    *fov = 42.f;
    *smooth = 0.125f;
    *odd = 0.1234567f;            // needs raw f32
    *count = -37;
    *bone = 2;
    *boxes = 0b1010;
    *tint = ImVec4(0.2f, 0.4f, 0.6f, 0.8f);
    *key = ts::Keybind{ImGuiKey_MouseX1, ts::BindMode::Toggle};
    *name = "hello \xC3\xA9";
    *range = ImVec2(80.f, 160.f);
    on.keybind_var().set(ts::Keybind{ImGuiKey_G, ts::BindMode::Always});
    on.color_var().set(ImVec4(0, 1, 0, 1));

    auto blob = ts::config::encode();
    std::string text = ts::config::to_text(blob);
    printf("13 changed values: %zu bytes, %zu chars: %s\n", blob.size(), text.size(), text.c_str());

    ts::config::reset();
    CHECK(*on == false && *fov == 90.f && *count == 0 && name->empty());

    std::string err;
    CHECK(ts::config::import_text(text, &err));
    CHECK(*on == true);
    CHECK(*fov == 42.f);
    CHECK(*smooth == 0.125f);
    CHECK(*odd == 0.1234567f);
    CHECK(*count == -37);
    CHECK(*bone == 2);
    CHECK(*boxes == 0b1010);
    CHECK(ImGui::ColorConvertFloat4ToU32(*tint) == ImGui::ColorConvertFloat4ToU32(ImVec4(0.2f, 0.4f, 0.6f, 0.8f)));
    CHECK(key->key == ImGuiKey_MouseX1 && key->mode == ts::BindMode::Toggle);
    CHECK(*name == "hello \xC3\xA9");
    CHECK(range->x == 80.f && range->y == 160.f);
    CHECK(on.keybind_var()->key == ImGuiKey_G && on.keybind_var()->mode == ts::BindMode::Always);

    // whitespace and line breaks in a paste are fine
    std::string spaced = text.substr(0, 7) + "\n  " + text.substr(7);
    CHECK(ts::config::import_text(spaced, &err));

    // a changed character is caught by the checksum (and nothing is applied)
    *fov = 10.f;
    std::string bad = text;
    bad[bad.size() / 2] = bad[bad.size() / 2] == 'a' ? 'b' : 'a';
    CHECK(!ts::config::import_text(bad, &err));
    printf("damaged paste -> \"%s\"\n", err.c_str());
    CHECK(*fov == 10.f);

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
        CHECK(*fov == 7.f);
    }

    // base85 edge cases: every tail length round-trips
    for (size_t n = 0; n < 12; n++) {
        std::vector<uint8_t> raw(n);
        for (size_t i = 0; i < n; i++) raw[i] = (uint8_t)(i * 97 + 255);
        std::vector<uint8_t> back;
        CHECK(ts::config::from_text(ts::config::to_text(raw), back) && back == raw);
    }

    // key chords (modifiers) round-trip
    *key = ts::Keybind(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P, ts::BindMode::Toggle);
    {
        auto b = ts::config::encode();
        *key = ts::Keybind();
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(key->key == ImGuiKey_P && key->mods == (ImGuiMod_Ctrl | ImGuiMod_Shift) && key->mode == ts::BindMode::Toggle);
    }

    // lists round-trip
    auto friends = g.list("friends", "Friends", {"alpha"});
    *friends = {"bravo", "charlie delta", "Ã©cho"};
    {
        auto b = ts::config::encode();
        friends->clear();
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(friends->size() == 3 && (*friends)[1] == "charlie delta" && (*friends)[2] == "Ã©cho");
    }

    // group copy / paste: only that group's settings are touched
    {
        auto& other = ts::tab("Aim").subtab("General").group("Other");
        auto lone = other.slider("lone", "Lone", 0, 10, 5);
        *lone = 9;
        *fov = 33.f;
        auto in_targeting = [&](ts::Setting& s) { return s.owner && s.owner->group == &g; };
        auto b = ts::encode_filtered(in_targeting);
        *fov = 90.f;
        *lone = 1;
        int matched = 0, entries = 0;
        auto in_other = [&](ts::Setting& s) { return s.owner && s.owner->group == &other; };
        CHECK(ts::decode_filtered(b.data(), b.size(), &err, in_other, &matched, &entries));   // dry run
        CHECK(entries > 0 && matched == 0);                                                  // wrong group: detected
        CHECK(ts::decode_filtered(b.data(), b.size(), &err, in_targeting));
        CHECK(*fov == 33.f && *lone == 1);
    }

    // a value bind's temporary value never reaches a config
    {
        *fov = 50.f;
        ts::Setting* s = fov.setting();
        s->saved = ts::get_value(s);
        s->overridden = true;
        *fov = 10.f;                       // what the bind holds while its key is down
        auto b = ts::config::encode();
        s->overridden = false;
        *fov = 50.f;
        *fov = 1.f;
        CHECK(ts::config::decode(b.data(), b.size(), &err));
        CHECK(*fov == 50.f);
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

    // themes: only theme settings travel
    {
        std::string t = ts::theme::export_text();
        CHECK(ts::theme::import_text(t, &err));
        CHECK(!ts::theme::import_text(ts::config::export_text(), &err));   // a config is not a theme
    }

    // multi-selects keep every bit, up to 60 options (a double would drop bits past 53)
    {
        std::vector<std::string> sixty(60, "x");
        auto big = ts::tab("Aim").subtab("General").group("Big").multi("big", "Big", sixty);
        uint64_t want = (1ull << 59) | (1ull << 54) | 1ull;
        *big = want;
        int saved_count = *count;
        *count = -2000000000;    // ints decode exactly too (count's range is -100..100, so this also clamps)
        std::string t = ts::config::export_text();
        *big = 0;
        CHECK(ts::config::import_text(t, &err));
        CHECK(*big == want);
        CHECK(*count == -100);
        *big = 0; *count = saved_count;
    }

    // shared configs can't push values outside what the widget allows
    {
        *fov = 9999.f; *bone = 7; *boxes = ~0ull; *range = ImVec2(900.f, -50.f);
        std::string t = ts::config::export_text();
        ts::config::reset();
        CHECK(ts::config::import_text(t, &err));
        CHECK(*fov == 180.f);
        CHECK(*bone == 2);
        CHECK(*boxes == 0b1111);
        CHECK(range->x == 0.f && range->y == 500.f);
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
        *fov = 50.f;
        CHECK(ts::config::import_text(ts::config::export_text(), &err));
        CHECK(*pick == -1 && pick.setting()->is_default());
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
        CHECK(key->key == ImGuiKey_None);
        ts::config::reset();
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
        *fov = 11.f; CHECK(ts::config::save("rename a"));
        *fov = 22.f; CHECK(ts::config::save("rename b"));
        CHECK(!ts::config::rename("rename a", "rename b"));
        CHECK(ts::config::load("rename b") && *fov == 22.f);
        CHECK(ts::config::rename("rename a", "rename c"));
        CHECK(ts::config::load("rename c") && *fov == 11.f);
        ts::config::remove("rename b"); ts::config::remove("rename c");
        ts::config::reset();
    }

    // a layout that fails halfway leaves nothing behind
    {
        *fov = 42.f;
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
        CHECK(*fov == 42.f && fov.setting()->def.f == 90.f);   // a re-used id gets its value and default back
        ts::config::reset();
    }

    // files
    *fov = 7.f;
    CHECK(ts::config::save("test one"));
    *fov = 1.f;
    CHECK(ts::config::load("test one"));
    CHECK(*fov == 7.f);
    CHECK(ts::config::remove("test one"));

    ts::shutdown();
    ImGui::DestroyContext();
    printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
