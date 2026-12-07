// Tessera rich text: **bold**, `code`, [colour]...[/] spans and :icon: names in one string, wrapped.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

namespace {

// One piece of laid-out rich text: a word (or a space, or an icon) in one style.
struct RichAtom {
    std::string text;
    ImFont* font = nullptr;
    ImVec4 color;
    bool code = false;      // monospace on a chip
    bool space = false;     // a breakable gap
    bool newline = false;   // a hard line break
    float w = 0.f;
};

ImVec4 rich_named_color(const std::string& name, const ImVec4& fallback, bool* ok) {
    const Theme& t = ctx().theme;
    *ok = true;
    if (name == "accent") return t.accent_text;
    if (name == "muted") return t.muted;
    if (name == "faint") return t.faint;
    if (name == "danger") return t.danger;
    if (name == "warning") return t.warning;
    if (name == "success") return t.success;
    if (name == "info") return t.info;
    if (name.size() == 7 && name[0] == '#') {
        char* end = nullptr;
        unsigned long v = strtoul(name.c_str() + 1, &end, 16);
        if (end && *end == 0) return ImVec4(((v >> 16) & 0xFF) / 255.f, ((v >> 8) & 0xFF) / 255.f, (v & 0xFF) / 255.f, 1.f);
    }
    *ok = false;
    return fallback;
}

// Split markup into atoms. Words break at spaces; styles and colours apply to what follows them.
std::vector<RichAtom> rich_parse(const char* s, ImFont* body, ImFont* bold, ImFont* mono, ImVec4 base, float px) {
    std::vector<RichAtom> out;
    std::vector<ImVec4> colors{base};
    bool is_bold = false, is_code = false;
    std::string word;
    auto font = [&] { return is_code ? mono : is_bold ? bold : body; };
    auto flush = [&] {
        if (word.empty()) return;
        RichAtom a;
        a.text = word;
        a.font = font();
        a.color = colors.back();
        a.code = is_code;
        out.push_back(std::move(a));
        word.clear();
    };
    for (const char* p = s; *p;) {
        char ch = *p;
        if (ch == '\\' && p[1]) { word += p[1]; p += 2; continue; }
        if (ch == '\n') { flush(); RichAtom a; a.newline = true; out.push_back(a); p++; continue; }
        if (ch == ' ' && !is_code) { flush(); RichAtom a; a.space = true; a.font = font(); out.push_back(a); p++; continue; }
        if (ch == '`') { flush(); is_code = !is_code; p++; continue; }
        if (!is_code && ch == '*' && p[1] == '*') { flush(); is_bold = !is_bold; p += 2; continue; }
        if (!is_code && ch == '[') {
            const char* close = strchr(p, ']');
            if (close && close - p < 16) {
                std::string tag(p + 1, close);
                if (tag == "/") { flush(); if (colors.size() > 1) colors.pop_back(); p = close + 1; continue; }
                bool ok;
                ImVec4 c = rich_named_color(tag, base, &ok);
                if (ok) { flush(); colors.push_back(c); p = close + 1; continue; }
            }
        }
        if (!is_code && ch == ':') {
            const char* close = strchr(p + 1, ':');
            if (close && close - p > 1 && close - p < 40) {
                std::string name(p + 1, close);
                bool plain = std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
                std::string glyph = plain ? font::icon(name) : std::string();
                if (!glyph.empty()) { flush(); word = glyph; flush(); p = close + 1; continue; }
            }
        }
        word += ch;
        p++;
    }
    flush();
    for (RichAtom& a : out) {
        if (a.newline) continue;
        if (a.space) a.w = text_w(a.font ? a.font : body, px, " ");
        else a.w = a.code ? text_w(a.font, std::round(px * 0.92f), a.text.c_str()) + 8_dp : text_w(a.font, px, a.text.c_str());
    }
    return out;
}

// Lay the atoms out in lines no wider than wrap (<= 0: no wrapping); calls place(atom, x, line) for
// every visible atom and returns the size. Lines break in reading order; then the words of each
// line go in display order (runs of right-to-left words reversed, the whole line when the paragraph
// reads right to left), and each word is shaped and ordered when it's drawn.
template <class F>
ImVec2 rich_layout(const std::vector<RichAtom>& atoms, float wrap, float line_h, F place) {
    struct Slot { const RichAtom* a; float gap; };   // a word and the space before it
    std::vector<Slot> words;
    float x = 0.f, widest = 0.f, pending = 0.f;
    int line = 0;
    bool rtl_para = false, any_rtl = false;
    for (const RichAtom& a : atoms)
        if (!a.space && !a.newline && !a.text.empty()) { if (has_rtl(a.text.c_str(), nullptr)) any_rtl = true; }
    if (any_rtl) {
        std::string all;
        for (const RichAtom& a : atoms) all += a.space ? " " : a.newline ? "\n" : a.text;
        rtl_para = rtl_paragraph(all.c_str(), nullptr);
    }
    auto flush = [&] {
        if (words.empty()) return;
        std::vector<Slot> order = words;
        if (any_rtl) {
            // each word's direction; numbers and punctuation take the direction around them when
            // both sides agree (numbers lean right-to-left), else the paragraph's
            std::vector<int> dir(words.size());
            for (size_t i = 0; i < words.size(); i++) dir[i] = text_direction(words[i].a->text.c_str(), nullptr);
            for (size_t i = 0; i < dir.size();) {
                if (dir[i] != -1) { i++; continue; }
                size_t j = i;
                while (j < dir.size() && dir[j] == -1) j++;
                int before = i > 0 ? dir[i - 1] : (rtl_para ? 1 : 0), after = j < dir.size() ? dir[j] : (rtl_para ? 1 : 0);
                int d = before == after ? before : (rtl_para ? 1 : 0);
                for (size_t k = i; k < j; k++) dir[k] = d;
                i = j;
            }
            std::vector<std::pair<Slot, int>> od;
            for (size_t i = 0; i < words.size(); i++) od.push_back({words[i], dir[i]});
            auto is_rtl_at = [&](size_t i) { return od[i].second == 1; };
            if (rtl_para) std::reverse(od.begin(), od.end());
            for (size_t i = 0; i < od.size();) {
                if (is_rtl_at(i) == rtl_para) { i++; continue; }
                size_t j = i;
                while (j < od.size() && is_rtl_at(j) != rtl_para) j++;
                std::reverse(od.begin() + (long)i, od.begin() + (long)j);
                i = j;
            }
            for (size_t i = 0; i < od.size(); i++) order[i] = od[i].first;
        }
        float px = 0.f;
        for (size_t i = 0; i < order.size(); i++) {
            if (i > 0) px += words[i].gap;   // the gaps keep their places along the line
            place(*order[i].a, px, line);
            px += order[i].a->w;
        }
        words.clear();
    };
    for (const RichAtom& a : atoms) {
        if (a.newline) { flush(); widest = std::max(widest, x); x = 0.f; pending = 0.f; line++; continue; }
        if (a.space) { if (x > 0.f) pending += a.w; continue; }
        if (wrap > 0.f && x > 0.f && x + pending + a.w > wrap) { flush(); widest = std::max(widest, x); x = 0.f; pending = 0.f; line++; }
        words.push_back({&a, x > 0.f ? pending : 0.f});
        x += pending;
        pending = 0.f;
        x += a.w;
    }
    flush();
    widest = std::max(widest, x);
    return ImVec2(std::ceil(widest), line_h * (float)(line + 1));
}

} // namespace

namespace draw {

static ImFont* mono_or_body() { Context& c = ctx(); return c.mono ? c.mono : c.body; }

void rich(ImVec2 p, const char* markup, const TextOpts& o, float wrap) {
    Context& c = ctx();
    float px = o.px > 0.f ? o.px : style::text_size(o.size);
    ImFont* body = font::get(o.weight);
    ImVec4 base = o.color.w < 0.f ? c.theme.text : o.color;
    std::vector<RichAtom> atoms = rich_parse(markup, body, c.bold, mono_or_body(), base, px);
    ImDrawList* dl = o.dl ? o.dl : ImGui::GetWindowDrawList();
    const float line_h = std::round(px * 1.3f);
    rich_layout(atoms, wrap, line_h, [&](const RichAtom& a, float x, int line) {
        // every run is centred on the line's cap height, so fonts with other metrics (code) line up
        float cy = p.y + line_h * ((float)line + 0.5f);
        float apx = a.code ? std::round(px * 0.92f) : px;
        ImVec2 at(p.x + x, text_top_for(a.font, apx, cy));
        if (a.code) {
            float hh = std::round(px * 0.62f);
            dl->AddRectFilled(ImVec2(at.x, cy - hh), ImVec2(at.x + a.w, cy + hh), col(c.theme.raised, o.alpha), 4_rd);
            at.x += 4_dp;
        }
        add_text(dl, a.font, apx, at, col(a.color, o.alpha), a.text.c_str());
    });
}

ImVec2 rich_size(const char* markup, const TextOpts& o, float wrap) {
    Context& c = ctx();
    float px = o.px > 0.f ? o.px : style::text_size(o.size);
    std::vector<RichAtom> atoms = rich_parse(markup, font::get(o.weight), c.bold, mono_or_body(), ImVec4(1, 1, 1, 1), px);
    return rich_layout(atoms, wrap, std::round(px * 1.3f), [](const RichAtom&, float, int) {});
}

} // namespace draw

} // namespace ts
