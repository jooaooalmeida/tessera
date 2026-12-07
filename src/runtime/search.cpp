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

void highlight_spans(ImDrawList* dl, ImFont* f, float size, const Box& tb, const char* text, const char* query) {
    if (!query || !*query) return;
    std::vector<std::pair<int, int>> spans;
    if (fuzzy_score(text, query, &spans) < 0) return;
    float cy = tb.center().y, h = std::round(size * 0.68f);
    for (auto& sp : spans) {
        float x0 = tb.min.x + f->CalcTextSizeA(size, FLT_MAX, 0.f, text, text + sp.first).x;
        float x1 = tb.min.x + f->CalcTextSizeA(size, FLT_MAX, 0.f, text, text + sp.second).x;
        x1 = std::min(x1, tb.max.x);
        if (x1 > x0) dl->AddRectFilled(ImVec2(x0 - 2_dp, cy - h), ImVec2(x1 + 2_dp, cy + h), col(ctx().theme.accent, 0.24f), 4_rd);
    }
}

void highlight_matches(ImDrawList* dl, ImFont* f, float size, const Box& tb, const char* text) {
    highlight_spans(dl, f, size, tb, text, ctx().search);
}


// ---------------------------------------------------------------------------------------------
// Fuzzy matching: accents and case don't matter, and a word may have a typo or two
// ---------------------------------------------------------------------------------------------
// The letter a Latin letter with a diacritic reads as (U+00C0..U+017F), "" to keep the character.
static const char* latin_base(unsigned cp) {
    static const char* const l1[64] = {
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "ss",
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "y"};
    if (cp >= 0xC0 && cp <= 0xFF) return l1[cp - 0xC0];
    struct R { unsigned lo, hi; const char* base; };
    static const R ext[] = {
        {0x100, 0x105, "a"}, {0x106, 0x10D, "c"}, {0x10E, 0x111, "d"}, {0x112, 0x11B, "e"}, {0x11C, 0x123, "g"},
        {0x124, 0x127, "h"}, {0x128, 0x131, "i"}, {0x132, 0x133, "ij"}, {0x134, 0x135, "j"}, {0x136, 0x138, "k"},
        {0x139, 0x142, "l"}, {0x143, 0x14B, "n"}, {0x14C, 0x151, "o"}, {0x152, 0x153, "oe"}, {0x154, 0x159, "r"},
        {0x15A, 0x161, "s"}, {0x162, 0x167, "t"}, {0x168, 0x173, "u"}, {0x174, 0x175, "w"}, {0x176, 0x178, "y"},
        {0x179, 0x17E, "z"}, {0x17F, 0x17F, "s"}};
    for (const R& r : ext) if (cp >= r.lo && cp <= r.hi) return r.base;
    return "";
}

// Greek letters with a tonos and Cyrillic yo read as their plain letters.
static unsigned plain_cp(unsigned cp) {
    switch (cp) {
    case 0x3AC: return 0x3B1; case 0x3AD: return 0x3B5; case 0x3AE: return 0x3B7; case 0x3AF: return 0x3B9;
    case 0x3CC: return 0x3BF; case 0x3CD: return 0x3C5; case 0x3CE: return 0x3C9; case 0x3CA: return 0x3B9; case 0x3CB: return 0x3C5;
    case 0x451: return 0x435;
    default: return cp;
    }
}

Folded fold_text(std::string_view s) {
    Folded f;
    f.text.reserve(s.size());
    f.at.reserve(s.size() + 1);
    for (size_t i = 0; i < s.size();) {
        unsigned char b0 = (unsigned char)s[i];
        if (b0 < 0x80) { f.text += (char)std::tolower(b0); f.at.push_back((uint32_t)i); i++; continue; }
        size_t n = (b0 & 0xE0) == 0xC0 ? 2 : (b0 & 0xF0) == 0xE0 ? 3 : (b0 & 0xF8) == 0xF0 ? 4 : 1;
        if (i + n > s.size()) n = s.size() - i;
        if (n == 2) {
            unsigned cp = ((b0 & 0x1Fu) << 6) | ((unsigned char)s[i + 1] & 0x3Fu);
            const char* base = latin_base(lower_cp(cp) == cp ? cp : lower_cp(cp));
            if (*base) {
                for (const char* b = base; *b; b++) { f.text += *b; f.at.push_back((uint32_t)i); }
                i += 2;
                continue;
            }
            unsigned lc = plain_cp(lower_cp(cp));
            if (lc < 0x800) {
                f.text += (char)(0xC0 | (lc >> 6)); f.text += (char)(0x80 | (lc & 0x3F));
                f.at.push_back((uint32_t)i); f.at.push_back((uint32_t)i);
                i += 2;
                continue;
            }
        }
        for (size_t k = 0; k < n; k++) { f.text += s[i + k]; f.at.push_back((uint32_t)i); }
        i += n;
    }
    f.at.push_back((uint32_t)s.size());
    return f;
}

static bool word_char(char ch) { return (unsigned char)ch >= 0x80 || std::isalnum((unsigned char)ch); }

// Optimal string alignment distance (a swap of two neighbours counts as one edit), capped at cap + 1.
// Search runs it a lot (every word of every row while typing), so short words stay on the stack.
static int edit_distance(std::string_view a, std::string_view b, int cap) {
    if ((int)a.size() - (int)b.size() > cap || (int)b.size() - (int)a.size() > cap) return cap + 1;
    constexpr size_t kStack = 48;
    int stack[3][kStack + 1];
    std::vector<int> heap;
    int *prev2 = stack[0], *prev = stack[1], *cur = stack[2];
    if (b.size() > kStack) {
        heap.resize((b.size() + 1) * 3);
        prev2 = heap.data(); prev = prev2 + b.size() + 1; cur = prev + b.size() + 1;
    }
    for (size_t j = 0; j <= b.size(); j++) prev[j] = (int)j;
    for (size_t i = 1; i <= a.size(); i++) {
        cur[0] = (int)i;
        int best = cur[0];
        for (size_t j = 1; j <= b.size(); j++) {
            int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) cur[j] = std::min(cur[j], prev2[j - 2] + 1);
            best = std::min(best, cur[j]);
        }
        if (best > cap) return cap + 1;
        int* t = prev2;
        prev2 = prev;
        prev = cur;
        cur = t;
    }
    return prev[b.size()];
}

int fuzzy_score(std::string_view text, std::string_view query, std::vector<std::pair<int, int>>* spans) {
    Folded hay = fold_text(text);
    Folded q = fold_text(query);
    std::vector<std::string_view> words;
    {
        std::string_view all = q.text;
        size_t i = 0;
        while (i < all.size()) {
            while (i < all.size() && (all[i] == ' ' || all[i] == '\t')) i++;
            size_t e = i;
            while (e < all.size() && all[e] != ' ' && all[e] != '\t') e++;
            if (e > i) words.push_back(all.substr(i, e - i));
            i = e;
        }
    }
    if (spans) spans->clear();
    if (words.empty()) return 0;
    const std::string& h = hay.text;
    auto span = [&](size_t a, size_t b) { if (spans) spans->push_back({(int)hay.at[a], (int)hay.at[std::min(b, h.size())]}); };
    int score = 0;
    for (std::string_view w : words) {
        // a word start beats the middle of a word; both beat a typo
        size_t at = 0, found = std::string::npos;
        bool start = false;
        while ((at = h.find(w, at)) != std::string::npos) {
            bool s = at == 0 || !word_char(h[at - 1]);
            if (found == std::string::npos || (s && !start)) { found = at; start = s; }
            if (spans) span(at, at + w.size());
            at += w.size();
            if (start && !spans) break;
        }
        if (found != std::string::npos) { score += start ? 30 : 20; continue; }
        int cap = w.size() >= 8 ? 2 : w.size() >= 4 ? 1 : 0;
        if (!cap) return -1;
        int best = cap + 1;
        size_t best_at = 0, best_len = 0;
        for (size_t i = 0; i < h.size();) {
            if (!word_char(h[i])) { i++; continue; }
            size_t e = i;
            while (e < h.size() && word_char(h[e])) e++;
            std::string_view word(h.data() + i, e - i);
            // the word, or its start (a query is often a word being typed)
            for (int extra = -cap; extra <= cap; extra++) {
                int len = (int)w.size() + extra;
                if (len < 1 || len > (int)word.size()) continue;
                // two edits change at most two of the first three letters: a cheap way out
                if (cap < 3 && w.size() >= 3 && len >= 3) {
                    int same = 0;
                    for (int a = 0; a < 3; a++)
                        for (int b = std::max(0, a - cap); b <= std::min(2, a + cap); b++)
                            if (w[(size_t)a] == word[(size_t)b]) { same++; break; }
                    if (same < 3 - cap) continue;
                }
                int d = edit_distance(w, word.substr(0, (size_t)len), cap);
                if (d < best) { best = d; best_at = i; best_len = (size_t)len; }
            }
            i = e;
        }
        if (best > cap) return -1;
        score += 10 - best * 3;
        span(best_at, best_at + best_len);
    }
    // the whole query as written, together
    if (words.size() > 1 && h.find(q.text) != std::string::npos) score += 15;
    return score;
}

namespace ui {
int match(std::string_view text, std::string_view query) { return fuzzy_score(text, query); }
} // namespace ui

} // namespace ts
