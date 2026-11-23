// Tessera search helpers: case folding, words, highlights.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Search helpers
// ---------------------------------------------------------------------------------------------
// Lower-case ASCII plus the two-byte UTF-8 letters the embedded font covers (Latin-1, Latin
// Extended-A, Greek, Cyrillic). Every mapping keeps the byte length, so offsets into the result
// still line up with the original text (search highlights rely on that).
static unsigned lower_cp(unsigned cp) {
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 0x20;
    if (cp >= 0x100 && cp <= 0x137 && !(cp & 1)) return cp + 1;
    if (cp >= 0x139 && cp <= 0x148 && (cp & 1)) return cp + 1;
    if (cp >= 0x14A && cp <= 0x177 && !(cp & 1)) return cp + 1;
    if (cp == 0x178) return 0xFF;
    if (cp >= 0x179 && cp <= 0x17E && (cp & 1)) return cp + 1;
    if (cp >= 0x391 && cp <= 0x3AB && cp != 0x3A2) return cp + 0x20;
    if (cp >= 0x400 && cp <= 0x40F) return cp + 0x50;
    if (cp >= 0x410 && cp <= 0x42F) return cp + 0x20;
    return cp;
}
std::string lower_utf8(std::string_view s) {
    std::string r(s);
    for (size_t i = 0; i < r.size(); i++) {
        unsigned char b0 = (unsigned char)r[i];
        if (b0 < 0x80) { r[i] = (char)std::tolower(b0); continue; }
        if ((b0 & 0xE0) == 0xC0 && i + 1 < r.size() && ((unsigned char)r[i + 1] & 0xC0) == 0x80) {
            unsigned cp = ((b0 & 0x1Fu) << 6) | ((unsigned char)r[i + 1] & 0x3Fu);
            unsigned lc = lower_cp(cp);
            if (lc != cp && lc < 0x800) { r[i] = (char)(0xC0 | (lc >> 6)); r[i + 1] = (char)(0x80 | (lc & 0x3F)); }
            i++;
        }
    }
    return r;
}

bool search_words(std::vector<std::string>& out) {
    out.clear();
    std::string cur;
    for (const char* p = ctx().search;; p++) {
        if (*p == ' ' || !*p) { if (!cur.empty()) out.push_back(lower_utf8(cur)); cur.clear(); if (!*p) break; }
        else cur += *p;
    }
    return !out.empty();
}

void highlight_matches(ImDrawList* dl, ImFont* f, float size, const Box& tb, const char* text) {
    Context& c = ctx();
    if (!c.search[0]) return;
    std::vector<std::string> words;
    if (!search_words(words)) return;
    std::string low = lower_utf8(text);
    float cy = tb.center().y, h = std::round(size * 0.68f);
    for (auto& w : words) {
        size_t at = 0;
        while ((at = low.find(w, at)) != std::string::npos) {
            float x0 = tb.min.x + f->CalcTextSizeA(size, FLT_MAX, 0.f, text, text + at).x;
            float x1 = tb.min.x + f->CalcTextSizeA(size, FLT_MAX, 0.f, text, text + at + w.size()).x;
            x1 = std::min(x1, tb.max.x);
            if (x1 > x0) dl->AddRectFilled(ImVec2(x0 - 2_dp, cy - h), ImVec2(x1 + 2_dp, cy + h), col(c.theme.accent, 0.24f), 4_dp);
            at += w.size();
        }
    }
}

} // namespace ts
