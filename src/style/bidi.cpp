// Tessera right-to-left text: Arabic letters joined into their contextual forms, and runs of Arabic
// and Hebrew put in display order, so ImGui (which draws left to right, one glyph per codepoint)
// shows them correctly. Text without right-to-left letters is passed through untouched; the rest is
// cached, since the same labels are drawn every frame.
//
// The ordering is a compact form of the Unicode bidi algorithm that covers interface text: the
// paragraph takes the direction of the language (i18n::rtl()) or of its first strong letter, numbers
// keep their left-to-right order inside right-to-left runs, neutrals between two runs of the same
// direction join them, and brackets mirror. Text fields (ImGui's own) still show the logical order.
#include "internal.h"

#include <algorithm>
#include <unordered_map>

namespace ts {

namespace {

// Arabic letters: isolated, final, initial and medial presentation forms (0: the letter has none, so
// it doesn't join on that side). Letters with only isolated and final forms join to the letter before
// them but not to the one after.
struct ArabicForms { uint16_t cp, iso, fin, ini, med; };
const ArabicForms kArabic[] = {
    {0x0621, 0xFE80, 0, 0, 0},           {0x0622, 0xFE81, 0xFE82, 0, 0},      {0x0623, 0xFE83, 0xFE84, 0, 0},
    {0x0624, 0xFE85, 0xFE86, 0, 0},      {0x0625, 0xFE87, 0xFE88, 0, 0},      {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C},
    {0x0627, 0xFE8D, 0xFE8E, 0, 0},      {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92}, {0x0629, 0xFE93, 0xFE94, 0, 0},
    {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98}, {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C}, {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0},
    {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4}, {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, {0x062F, 0xFEA9, 0xFEAA, 0, 0},
    {0x0630, 0xFEAB, 0xFEAC, 0, 0},      {0x0631, 0xFEAD, 0xFEAE, 0, 0},      {0x0632, 0xFEAF, 0xFEB0, 0, 0},
    {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4}, {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC},
    {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4}, {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8},
    {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC}, {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0}, {0x0640, 0x0640, 0x0640, 0x0640, 0x0640},
    {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4}, {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8}, {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC},
    {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0}, {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8},
    {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC}, {0x0648, 0xFEED, 0xFEEE, 0, 0},      {0x0649, 0xFEEF, 0xFEF0, 0, 0},
    {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4}, {0x067E, 0xFB56, 0xFB57, 0xFB58, 0xFB59}, {0x0686, 0xFB7A, 0xFB7B, 0xFB7C, 0xFB7D},
    {0x0698, 0xFB8A, 0xFB8B, 0, 0},      {0x06A9, 0xFB8E, 0xFB8F, 0xFB90, 0xFB91}, {0x06AF, 0xFB92, 0xFB93, 0xFB94, 0xFB95},
    {0x06CC, 0xFBFC, 0xFBFD, 0xFBFE, 0xFBFF},
};

const ArabicForms* arabic_forms(unsigned cp) {
    if (cp < 0x0621 || cp > 0x06CC) return nullptr;
    for (const ArabicForms& f : kArabic) if (f.cp == cp) return &f;
    return nullptr;
}
// Marks that sit on a letter without breaking its joins (harakat, the superscript alef).
bool arabic_mark(unsigned cp) { return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 || (cp >= 0x06D6 && cp <= 0x06ED); }

bool rtl_letter(unsigned cp) {
    return (cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF);
}
bool ltr_letter(unsigned cp) {
    if (cp < 0x80) return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
    if (rtl_letter(cp)) return false;
    if (cp >= 0x2000 && cp <= 0x2BFF) return false;   // punctuation, symbols, arrows
    if (cp >= 0xE000 && cp <= 0xF8FF) return false;   // icons (private use)
    return cp >= 0x00C0;
}
bool digit(unsigned cp) { return (cp >= '0' && cp <= '9') || (cp >= 0x0660 && cp <= 0x0669) || (cp >= 0x06F0 && cp <= 0x06F9); }

// Join Arabic letters: each takes the form for the letters around it; lam + alef become one glyph.
void shape_arabic(std::vector<unsigned>& cps) {
    std::vector<unsigned> out;
    out.reserve(cps.size());
    auto prev_joins = [&](size_t i) {   // the letter before i (marks skipped) joins to the letter after it
        while (i > 0) { unsigned p = cps[--i]; if (arabic_mark(p)) continue; const ArabicForms* f = arabic_forms(p); return f && f->ini != 0; }
        return false;
    };
    auto next_letter = [&](size_t i) -> const ArabicForms* {
        while (++i < cps.size()) { unsigned n = cps[i]; if (arabic_mark(n)) continue; return arabic_forms(n); }
        return nullptr;
    };
    for (size_t i = 0; i < cps.size(); i++) {
        unsigned cp = cps[i];
        const ArabicForms* f = arabic_forms(cp);
        if (!f) { out.push_back(cp); continue; }
        bool before = prev_joins(i) && f->fin != 0;
        if (cp == 0x0644) {   // lam + alef
            size_t j = i + 1;
            while (j < cps.size() && arabic_mark(cps[j])) j++;
            if (j < cps.size()) {
                unsigned a = cps[j];
                int lig = a == 0x0622 ? 0xFEF5 : a == 0x0623 ? 0xFEF7 : a == 0x0625 ? 0xFEF9 : a == 0x0627 ? 0xFEFB : 0;
                if (lig) {
                    out.push_back((unsigned)(before ? lig + 1 : lig));
                    for (size_t k = i + 1; k < j; k++) out.push_back(cps[k]);   // marks between them
                    i = j;
                    continue;
                }
            }
        }
        const ArabicForms* n = next_letter(i);
        bool after = f->ini != 0 && n && n->fin != 0;
        unsigned form = before && after ? f->med : before ? f->fin : after ? f->ini : f->iso;
        out.push_back(form ? form : cp);
    }
    cps.swap(out);
}

unsigned mirror(unsigned cp) {
    switch (cp) {
    case '(': return ')'; case ')': return '(';
    case '[': return ']'; case ']': return '[';
    case '{': return '}'; case '}': return '{';
    case '<': return '>'; case '>': return '<';
    case 0x00AB: return 0x00BB; case 0x00BB: return 0x00AB;
    }
    return cp;
}

std::vector<unsigned> decode(const char* s, const char* e) {
    std::vector<unsigned> cps;
    while (s < e && *s) {
        unsigned cp;
        int n = ImTextCharFromUtf8(&cp, s, e);
        s += n > 0 ? n : 1;
        cps.push_back(cp);
    }
    return cps;
}
std::string encode(const std::vector<unsigned>& cps) {
    std::string r;
    char buf[8];
    for (unsigned cp : cps) { int n = ImTextCharToUtf8(buf, cp); r.append(buf, (size_t)n); }
    return r;
}

// Display order of one line (logical order in, visual order out).
std::vector<unsigned> reorder(std::vector<unsigned> cps, bool rtl_paragraph) {
    // resolve each codepoint's direction: 0 left-to-right, 1 right-to-left, 2 a number, -1 neutral
    std::vector<int> dir(cps.size());
    for (size_t i = 0; i < cps.size(); i++) dir[i] = rtl_letter(cps[i]) || arabic_mark(cps[i]) ? 1 : ltr_letter(cps[i]) ? 0 : digit(cps[i]) ? 2 : -1;
    // numbers glued to a number by a separator ("12.5", "1,000", "10:30") stay one number
    for (size_t i = 1; i + 1 < cps.size(); i++)
        if (dir[i] == -1 && dir[i - 1] == 2 && dir[i + 1] == 2 && (cps[i] == '.' || cps[i] == ',' || cps[i] == ':' || cps[i] == '/')) dir[i] = 2;
    // neutrals take the direction around them when both sides agree (numbers count as right-to-left
    // inside right-to-left text), else the paragraph's
    int para = rtl_paragraph ? 1 : 0;
    for (size_t i = 0; i < cps.size();) {
        if (dir[i] != -1) { i++; continue; }
        size_t j = i;
        while (j < cps.size() && dir[j] == -1) j++;
        auto strong = [&](int d) { return d == 2 ? 1 : d; };
        int before = i > 0 ? strong(dir[i - 1]) : para;
        int after = j < cps.size() ? strong(dir[j]) : para;
        if (before == 1 && i > 0 && dir[i - 1] == 2 && j < cps.size() && dir[j] == 0) before = para;   // "123 abc" in LTR text
        int d = before == after ? before : para;
        for (size_t k = i; k < j; k++) dir[k] = d;
        i = j;
    }
    // embedding levels: left-to-right text 0 (2 inside right-to-left), right-to-left 1, numbers one more
    std::vector<int> level(cps.size());
    for (size_t i = 0; i < cps.size(); i++) {
        if (para == 0) level[i] = dir[i] == 1 ? 1 : dir[i] == 2 ? (i > 0 && level[i - 1] >= 1 ? 2 : 0) : 0;
        else level[i] = dir[i] == 1 ? 1 : 2;
    }
    if (para == 0)   // a number right after right-to-left text belongs to it
        for (size_t i = 0; i < cps.size(); i++) if (dir[i] == 2) { size_t k = i; while (k > 0 && dir[k - 1] == 2) k--; level[i] = (k > 0 && dir[k - 1] == 1) ? 2 : 0; }
    for (size_t i = 0; i < cps.size(); i++) if (level[i] % 2 == 1) cps[i] = mirror(cps[i]);
    // reverse every run at or above each level, highest first (UAX #9, rule L2)
    int top = 0;
    for (int l : level) top = std::max(top, l);
    for (int l = top; l >= 1; l--)
        for (size_t i = 0; i < cps.size();) {
            if (level[i] < l) { i++; continue; }
            size_t j = i;
            while (j < cps.size() && level[j] >= l) j++;
            std::reverse(cps.begin() + (long)i, cps.begin() + (long)j);
            std::reverse(level.begin() + (long)i, level.begin() + (long)j);
            i = j;
        }
    return cps;
}

} // namespace

// Fast check: Hebrew and Arabic start with lead bytes 0xD6..0xDD (U+0590..U+077F); anything else
// draws as is.
bool has_rtl(const char* s, const char* e) {
    for (; (e ? s < e : *s != 0); s++) {
        unsigned char b = (unsigned char)*s;
        if (b >= 0xD6 && b <= 0xDD) return true;
    }
    return false;
}

int text_direction(const char* s, const char* e) {
    std::vector<unsigned> cps = decode(s, e ? e : s + strlen(s));
    bool ltr = false;
    for (unsigned cp : cps) { if (rtl_letter(cp)) return 1; if (ltr_letter(cp)) ltr = true; }
    return ltr ? 0 : -1;
}

bool rtl_paragraph(const char* s, const char* e) {
    if (has_ctx() && i18n::rtl()) return true;
    std::vector<unsigned> cps = decode(s, e ? e : s + strlen(s));
    for (unsigned cp : cps) { if (rtl_letter(cp)) return true; if (ltr_letter(cp)) return false; }
    return false;
}

const char* display_text(const char* s, const char* e, std::string& tmp) {
    if (!s || !has_rtl(s, e)) return nullptr;
    static std::unordered_map<std::string, std::string> cache;
    static int cache_rtl = -1;
    int rtl_now = has_ctx() && i18n::rtl() ? 1 : 0;
    if (cache_rtl != rtl_now || cache.size() > 4096) { cache.clear(); cache_rtl = rtl_now; }
    std::string key = e ? std::string(s, e) : std::string(s);
    auto it = cache.find(key);
    if (it != cache.end()) { tmp = it->second; return tmp.c_str(); }
    std::vector<unsigned> cps = decode(key.c_str(), key.c_str() + key.size());
    shape_arabic(cps);
    bool rtl_para = rtl_now != 0;
    if (!rtl_para)   // no language direction: the first strong letter decides
        for (unsigned cp : cps) { if (rtl_letter(cp)) { rtl_para = true; break; } if (ltr_letter(cp)) break; }
    // each line on its own
    std::vector<unsigned> out, line;
    for (size_t i = 0; i <= cps.size(); i++) {
        if (i == cps.size() || cps[i] == '\n') {
            std::vector<unsigned> v = reorder(line, rtl_para);
            out.insert(out.end(), v.begin(), v.end());
            if (i < cps.size()) out.push_back('\n');
            line.clear();
        } else line.push_back(cps[i]);
    }
    tmp = encode(out);
    cache.emplace(std::move(key), tmp);
    return tmp.c_str();
}

} // namespace ts
