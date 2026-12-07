// Tessera ts::ui: the code editor (ImGui's text editing under a highlighted copy of the text) and
// its languages.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ts {
namespace ui {

// ---------------------------------------------------------------------------------------------
// Languages
// ---------------------------------------------------------------------------------------------
const CodeLanguage& CodeLanguage::plain() {
    static const CodeLanguage l = [] { CodeLanguage x; x.name = "Text"; x.quotes = ""; x.indent_after = {}; return x; }();
    return l;
}
const CodeLanguage& CodeLanguage::lua() {
    static const CodeLanguage l = [] {
        CodeLanguage x;
        x.name = "Lua";
        x.keywords = {"and", "break", "do", "else", "elseif", "end", "for", "function", "goto", "if", "in", "local", "not", "or", "repeat", "return", "then", "until", "while"};
        x.types = {"nil", "true", "false", "self"};
        x.builtins = {"print", "pairs", "ipairs", "type", "tostring", "tonumber", "require", "pcall", "error", "assert", "select", "next", "rawget", "rawset",
                      "setmetatable", "getmetatable", "unpack", "string", "table", "math", "os", "io", "coroutine"};
        x.line_comment = "--";
        x.block_comment_start = "--[[";
        x.block_comment_end = "]]";
        x.block_string_start = "[[";
        x.block_string_end = "]]";
        x.indent_after = {"then", "do", "else", "{", "(", "function()", ")"};
        return x;
    }();
    return l;
}
const CodeLanguage& CodeLanguage::cpp() {
    static const CodeLanguage l = [] {
        CodeLanguage x;
        x.name = "C++";
        x.keywords = {"if", "else", "for", "while", "do", "switch", "case", "default", "break", "continue", "return", "goto", "class", "struct", "union", "enum",
                      "namespace", "using", "typedef", "template", "typename", "public", "private", "protected", "virtual", "override", "final", "static",
                      "const", "constexpr", "inline", "extern", "new", "delete", "this", "operator", "try", "catch", "throw", "noexcept", "sizeof", "auto",
                      "uniform", "in", "out", "layout"};
        x.types = {"void", "bool", "char", "short", "int", "long", "float", "double", "unsigned", "signed", "size_t", "true", "false", "nullptr", "NULL",
                   "vec2", "vec3", "vec4", "mat3", "mat4", "float2", "float3", "float4"};
        x.builtins = {"std", "printf", "malloc", "free", "memcpy", "strlen"};
        x.line_comment = "//";
        x.block_comment_start = "/*";
        x.block_comment_end = "*/";
        x.preprocessor = "#";
        return x;
    }();
    return l;
}
const CodeLanguage& CodeLanguage::python() {
    static const CodeLanguage l = [] {
        CodeLanguage x;
        x.name = "Python";
        x.keywords = {"and", "as", "assert", "async", "await", "break", "class", "continue", "def", "del", "elif", "else", "except", "finally", "for", "from",
                      "global", "if", "import", "in", "is", "lambda", "nonlocal", "not", "or", "pass", "raise", "return", "try", "while", "with", "yield"};
        x.types = {"None", "True", "False", "self", "int", "float", "str", "list", "dict", "tuple", "set", "bool"};
        x.builtins = {"print", "len", "range", "enumerate", "zip", "map", "filter", "open", "isinstance", "super", "sorted", "min", "max", "sum", "abs"};
        x.line_comment = "#";
        x.block_string_start = "\"\"\"";
        x.block_string_end = "\"\"\"";
        x.indent_after = {":", "(", "[", "{"};
        return x;
    }();
    return l;
}
const CodeLanguage& CodeLanguage::json() {
    static const CodeLanguage l = [] {
        CodeLanguage x;
        x.name = "JSON";
        x.types = {"true", "false", "null"};
        x.quotes = "\"";
        x.indent_after = {"{", "["};
        return x;
    }();
    return l;
}

// ---------------------------------------------------------------------------------------------
// Highlighting
// ---------------------------------------------------------------------------------------------
enum CodeTok : uint8_t { CT_Text, CT_Keyword, CT_Type, CT_Builtin, CT_Call, CT_String, CT_Number, CT_Comment, CT_Punct, CT_Directive };

static bool code_starts(const char* s, const char* e, const std::string& w) { return !w.empty() && (size_t)(e - s) >= w.size() && memcmp(s, w.data(), w.size()) == 0; }
static bool code_ident(char ch) { return std::isalnum((unsigned char)ch) || ch == '_' || (unsigned char)ch >= 0x80; }
static bool code_in(const std::vector<std::string>& v, const char* s, size_t n) {
    for (const std::string& w : v) if (w.size() == n && memcmp(w.data(), s, n) == 0) return true;
    return false;
}

// One line's tokens: (end offset, kind) runs. state: 0 code, 1 inside a block comment, 2 inside a
// block string; carried from line to line.
static void code_tokens(const CodeLanguage& L, const char* s, const char* e, int& state, std::vector<std::pair<int, CodeTok>>& out) {
    out.clear();
    const char* b = s;
    auto push = [&](const char* to, CodeTok k) {
        int off = (int)(to - b);
        if (!out.empty() && out.back().second == k) out.back().first = off;
        else if (off > (out.empty() ? 0 : out.back().first)) out.push_back({off, k});
    };
    const char* p = s;
    // a directive line (#include): all of it
    if (state == 0 && !L.preprocessor.empty()) {
        const char* q = p;
        while (q < e && (*q == ' ' || *q == '\t')) q++;
        if (code_starts(q, e, L.preprocessor)) {
            const char* c = e;
            if (!L.line_comment.empty())
                for (const char* r = q; r < e; r++) if (code_starts(r, e, L.line_comment)) { c = r; break; }
            push(c, CT_Directive);
            if (c < e) push(e, CT_Comment);
            return;
        }
    }
    while (p < e) {
        if (state == 1 || state == 2) {   // inside a block: find its end
            CodeTok kind = state == 1 ? CT_Comment : CT_String;
            const std::string& end = state == 1 ? L.block_comment_end : L.block_string_end;
            const char* q = p;
            while (q < e && !code_starts(q, e, end)) q++;
            if (q < e) { q += end.size(); state = 0; }
            push(q, kind);
            p = q;
            continue;
        }
        char ch = *p;
        if (code_starts(p, e, L.block_comment_start)) { state = 1; p += L.block_comment_start.size(); push(p, CT_Comment); continue; }
        if (code_starts(p, e, L.line_comment)) { push(e, CT_Comment); return; }
        if (code_starts(p, e, L.block_string_start)) { state = 2; p += L.block_string_start.size(); push(p, CT_String); continue; }
        if (!L.quotes.empty() && strchr(L.quotes.c_str(), ch) && ch) {   // a string, with \ escapes, to the line's end at most
            const char* q = p + 1;
            while (q < e && *q != ch) q += (*q == '\\' && q + 1 < e) ? 2 : 1;
            if (q < e) q++;
            push(q, CT_String);
            p = q;
            continue;
        }
        if (std::isdigit((unsigned char)ch) || (ch == '.' && p + 1 < e && std::isdigit((unsigned char)p[1]))) {
            const char* q = p + 1;
            while (q < e && (std::isalnum((unsigned char)*q) || *q == '.' || *q == '_' || ((*q == '-' || *q == '+') && (q[-1] == 'e' || q[-1] == 'E')))) q++;
            push(q, CT_Number);
            p = q;
            continue;
        }
        if (code_ident(ch)) {
            const char* q = p + 1;
            while (q < e && code_ident(*q)) q++;
            size_t n = (size_t)(q - p);
            CodeTok k = CT_Text;
            if (code_in(L.keywords, p, n)) k = CT_Keyword;
            else if (code_in(L.types, p, n)) k = CT_Type;
            else if (code_in(L.builtins, p, n)) k = CT_Builtin;
            else {
                const char* r = q;
                while (r < e && *r == ' ') r++;
                if (r < e && *r == '(' && !L.keywords.empty()) k = CT_Call;
            }
            push(q, k);
            p = q;
            continue;
        }
        push(p + 1, (ch == ' ' || ch == '\t') ? CT_Text : CT_Punct);
        p++;
    }
}

static ImVec4 code_color(CodeTok k) {
    const Theme& t = T();
    bool dark = raw(ctx().dark);
    switch (k) {
    case CT_Keyword: return t.accent_text;
    case CT_Type: return t.info;
    case CT_Builtin: return mix(t.info, t.text, 0.35f);
    case CT_Call: return mix(t.warning, t.text, dark ? 0.35f : 0.15f);
    case CT_String: return mix(t.success, t.text, dark ? 0.2f : 0.f);
    case CT_Number: return t.warning;
    case CT_Comment: return t.faint.w > 0.f ? mix(t.faint, t.muted, 0.35f) : t.muted;
    case CT_Punct: return t.muted;
    case CT_Directive: return t.danger;
    default: return t.text;
    }
}

// ---------------------------------------------------------------------------------------------
// The editor
// ---------------------------------------------------------------------------------------------
struct CodeCallback {
    std::string* text = nullptr;
    const CodeLanguage* lang = nullptr;
    int tab_size = 4;
    bool tab = false, newline = false;
    bool dedent = false;
    bool comment = false;   // Ctrl+/: comment the selected lines out, or back in
};

// Ctrl+/ inside the text field's callback: every non-empty line of the selection gets the line
// comment at the smallest indentation, or loses it when they all have one.
static void code_toggle_comment(ImGuiInputTextCallbackData* d, const std::string& lc) {
    if (lc.empty()) return;
    int a = d->SelectionStart, b = d->SelectionEnd;
    if (a > b) std::swap(a, b);
    if (a == b) a = b = d->CursorPos;
    int ls = a;
    while (ls > 0 && d->Buf[ls - 1] != '\n') ls--;
    int le = b;
    if (b > a && le > ls && d->Buf[le - 1] == '\n') le--;   // a selection ending at a line's start leaves that line alone
    while (le < d->BufTextLen && d->Buf[le] != '\n') le++;
    std::vector<int> starts;
    for (int i = ls;;) {
        starts.push_back(i);
        while (i < le && d->Buf[i] != '\n') i++;
        if (i >= le) break;
        i++;
    }
    auto text_at = [&](int s) { int i = s; while (i < d->BufTextLen && (d->Buf[i] == ' ' || d->Buf[i] == '\t')) i++; return i; };
    auto blank = [&](int i) { return i >= d->BufTextLen || d->Buf[i] == '\n'; };
    bool all = true;
    int min_ind = 1 << 30;
    for (int s : starts) {
        int i = text_at(s);
        if (blank(i)) continue;
        min_ind = std::min(min_ind, i - s);
        if (!(d->BufTextLen - i >= (int)lc.size() && memcmp(d->Buf + i, lc.data(), lc.size()) == 0)) all = false;
    }
    if (min_ind == (1 << 30)) return;   // only blank lines
    std::string ins = lc + " ";
    for (int k = (int)starts.size() - 1; k >= 0; k--) {
        int s = starts[(size_t)k], i = text_at(s);
        if (blank(i)) continue;
        if (all) {
            int n = (int)lc.size();
            if (i + n < d->BufTextLen && d->Buf[i + n] == ' ') n++;
            d->DeleteChars(i, n);
        } else d->InsertChars(s + min_ind, ins.c_str());
    }
    int end = ls;
    for (size_t k = 0; k < starts.size(); k++) {
        while (end < d->BufTextLen && d->Buf[end] != '\n') end++;
        if (k + 1 < starts.size() && end < d->BufTextLen) end++;
    }
    d->SelectionStart = ls;
    d->SelectionEnd = d->CursorPos = end;
}

static int code_callback(ImGuiInputTextCallbackData* d) {
    auto* cb = static_cast<CodeCallback*>(d->UserData);
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        cb->text->resize((size_t)d->BufTextLen);
        d->Buf = cb->text->data();
        return 0;
    }
    if (d->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
        if (d->EventChar == '\t') { cb->tab = true; return 1; }   // Tab inserts spaces instead (below)
        if (d->EventChar == '\n') cb->newline = true;
        return 0;
    }
    if (d->EventFlag == ImGuiInputTextFlags_CallbackAlways) {
        if (cb->comment) code_toggle_comment(d, cb->lang->line_comment);
        if (cb->tab && !d->HasSelection()) {
            // spaces up to the next tab stop
            int line_start = d->CursorPos;
            while (line_start > 0 && d->Buf[line_start - 1] != '\n') line_start--;
            int n = cb->tab_size - (d->CursorPos - line_start) % cb->tab_size;
            std::string sp((size_t)n, ' ');
            d->InsertChars(d->CursorPos, sp.c_str());
        }
        if (cb->dedent) {   // Shift+Tab: remove up to tab_size spaces at the start of the line
            int ls = d->CursorPos;
            while (ls > 0 && d->Buf[ls - 1] != '\n') ls--;
            int n = 0;
            while (n < cb->tab_size && ls + n < d->BufTextLen && d->Buf[ls + n] == ' ') n++;
            if (n > 0) d->DeleteChars(ls, n);
        }
        if (cb->newline && d->CursorPos > 0 && d->Buf[d->CursorPos - 1] == '\n') {
            // keep the previous line's indentation, one more step after an opener
            int prev_end = d->CursorPos - 1, ps = prev_end;
            while (ps > 0 && d->Buf[ps - 1] != '\n') ps--;
            int ind = 0;
            while (ps + ind < prev_end && (d->Buf[ps + ind] == ' ' || d->Buf[ps + ind] == '\t')) ind++;
            std::string indent(d->Buf + ps, (size_t)ind);
            int te = prev_end;
            while (te > ps && (d->Buf[te - 1] == ' ' || d->Buf[te - 1] == '\t')) te--;
            for (const std::string& op : cb->lang->indent_after)
                if ((int)op.size() <= te - ps && memcmp(d->Buf + te - op.size(), op.data(), op.size()) == 0) { indent += std::string((size_t)cb->tab_size, ' '); break; }
            if (!indent.empty()) d->InsertChars(d->CursorPos, indent.c_str());
        }
        cb->tab = cb->newline = cb->dedent = cb->comment = false;
    }
    return 0;
}

// The find / replace / go-to-line bar of an editor, kept by the editor's id.
struct CodeBar {
    bool find = false, replace = false, go = false;   // which bar shows
    bool focus = false;                                // put the keyboard in its first field next frame
    std::string query, with;
    char line[16] = {};
    int current = 0;                                   // the current match
    int sel_a = -1, sel_b = -1;                        // a selection to give the editor once it's active again
    float scroll_to = -1.f;                            // a line's y to bring into view
    int last_cursor = 0;
    bool active = false;                               // a field of the bar has the keyboard
    ImGuiID input_id = 0;                              // the editor's text field
};
static std::unordered_map<ImGuiID, CodeBar>& code_bars() { static std::unordered_map<ImGuiID, CodeBar> m; return m; }

// where the query is in the text (ASCII case doesn't matter)
static std::vector<int> code_matches(const std::string& text, const std::string& q) {
    std::vector<int> r;
    if (q.empty()) return r;
    auto low = [](unsigned char ch) { return (char)std::tolower(ch); };
    std::string lt(text.size(), ' '), lq(q.size(), ' ');
    std::transform(text.begin(), text.end(), lt.begin(), low);
    std::transform(q.begin(), q.end(), lq.begin(), low);
    for (size_t at = 0; (at = lt.find(lq, at)) != std::string::npos && r.size() < 20000; at += lq.size()) r.push_back((int)at);
    return r;
}

// the bracket matching the one at (or just before) the cursor: {at, match}, or {-1, -1}
static std::pair<int, int> code_bracket(const std::string& t, int cursor) {
    static const char open[] = "([{", close[] = ")]}";
    for (int at : {cursor - 1, cursor}) {
        if (at < 0 || at >= (int)t.size()) continue;
        const char* o = strchr(open, t[(size_t)at]);
        const char* cl = strchr(close, t[(size_t)at]);
        if (!t[(size_t)at] || (!o && !cl)) continue;
        int dir = o ? 1 : -1;
        char me = t[(size_t)at], other = o ? close[o - open] : open[cl - close];
        int depth = 0;
        for (int i = at, steps = 0; i >= 0 && i < (int)t.size() && steps < 200000; i += dir, steps++) {
            if (t[(size_t)i] == me) depth++;
            else if (t[(size_t)i] == other && --depth == 0) return {at, i};
        }
    }
    return {-1, -1};
}

bool code_editor(const char* id, std::string* text, const CodeEditorOpts& o) {
    Context& c = ctx();
    const Theme& t = T();
    const CodeLanguage& L = o.language ? *o.language : CodeLanguage::plain();
    ImGui::PushID(id);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = c.next_width > 0.f ? c.next_width : avail_w();
    c.next_width = 0.f;
    float h = o.height > 0.f ? dp(o.height) : ImGui::GetContentRegionAvail().y;
    w = std::max(w, 60_dp);
    h = std::max(h, 48_dp);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGuiID frame_id = ImGui::GetID("##frame");
    float active_t = anim(frame_id, ImGui::GetStateStorage()->GetBool(frame_id) ? 1.f : 0.f, 18.f);
    field_frame(dl, pos, pos + ImVec2(w, h), 0.f, active_t, 8_rd);
    Box editor_box(pos, pos + ImVec2(w, h));
    rigid_begin(dl, &editor_box);   // right-to-left layout: code reads left to right, so the editor moves as one block
    CodeBar& bar = code_bars()[ImGui::GetID("##bar")];

    ImFont* mono = font::mono();
    float fs = c.fs;
    ImGui::PushFont(mono, fs);
    const float lh = ImGui::GetFontSize();   // ImGui's line height in a text field
    const ImVec2 fpad(10_dp, 8_dp);

    // lines (offsets) and the widest one, for the content size
    std::vector<int> starts{0};
    for (int i = 0; i < (int)text->size(); i++) if ((*text)[(size_t)i] == '\n') starts.push_back(i + 1);
    int lines = (int)starts.size();
    float widest = 0.f;
    for (int i = 0; i < lines; i++) {
        const char* ls = text->c_str() + starts[(size_t)i];
        const char* le = text->c_str() + (i + 1 < lines ? starts[(size_t)i + 1] - 1 : (int)text->size());
        if (le - ls > 0) widest = std::max(widest, mono->CalcTextSizeA(fs, FLT_MAX, 0.f, ls, le).x);
    }
    char digits[16];
    snprintf(digits, sizeof digits, "%d", std::max(lines, 99));
    float gutter = o.line_numbers ? std::round(mono->CalcTextSizeA(fs, FLT_MAX, 0.f, digits).x + 22_dp) : 0.f;
    auto line_of = [&](int offset) { return (int)(std::upper_bound(starts.begin(), starts.end(), offset) - starts.begin()) - 1; };

    // shortcuts, while the editor or its bar has the keyboard
    ImGuiID input_id = bar.input_id;   // the field lives in the scrolling child: its id from last frame
    bool was_active = ImGui::GetActiveID() == input_id;
    bool bar_active = (bar.find || bar.go) && bar.active;   // a field of the bar had the keyboard last frame
    ImGuiIO& io = ImGui::GetIO();
    bool keys = was_active || bar_active;
    std::vector<int> matches = bar.find ? code_matches(*text, bar.query) : std::vector<int>();
    auto select_range = [&](int a, int b) {   // show it, and select it once the editor has the keyboard
        bar.sel_a = a;
        bar.sel_b = b;
        bar.scroll_to = (float)line_of(a) * lh;
    };
    if (keys && io.KeyCtrl && !io.KeyAlt) {
        if (ImGui::IsKeyPressed(ImGuiKey_F, false) || (ImGui::IsKeyPressed(ImGuiKey_H, false) && !o.read_only)) {
            bool rep = ImGui::IsKeyPressed(ImGuiKey_H, false);
            ImGuiInputTextState* st = was_active ? ImGui::GetInputTextState(input_id) : nullptr;
            if (st && st->HasSelection()) {   // the selection is what to find
                int a = std::min(st->GetSelectionStart(), st->GetSelectionEnd()), b = std::max(st->GetSelectionStart(), st->GetSelectionEnd());
                std::string sel = text->substr((size_t)a, (size_t)(b - a));
                if (sel.find('\n') == std::string::npos) bar.query = sel;
            }
            if (st) bar.last_cursor = st->GetCursorPos();
            bar.find = true;
            bar.go = false;
            bar.replace = rep || (bar.replace && bar.find);
            bar.focus = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_G, false)) { bar.go = true; bar.find = false; bar.focus = true; bar.line[0] = 0; }
    }
    if (bar_active && ImGui::IsKeyPressed(ImGuiKey_Escape)) {   // back to the code, on the current match
        if (bar.find && !matches.empty()) { int m = matches[(size_t)std::min(bar.current, (int)matches.size() - 1)]; select_range(m, m + (int)bar.query.size()); }
        else if (bar.sel_a < 0) select_range(bar.last_cursor, bar.last_cursor);
        bar.find = bar.go = false;
    }
    // the app's "go to line"
    if (o.go_to_line && *o.go_to_line > 0) {
        int ln = std::min(*o.go_to_line, lines) - 1;
        select_range(starts[(size_t)ln], starts[(size_t)ln]);
        *o.go_to_line = 0;
    }
    // hand a pending selection to the editor: activate it, then select (once ImGui made its state)
    if (bar.sel_a >= 0 && !bar_active) {
        if (ImGuiInputTextState* st = was_active ? ImGui::GetInputTextState(input_id) : nullptr) {
            st->SetSelection(std::min(bar.sel_a, (int)text->size()), std::min(bar.sel_b, (int)text->size()));
            st->CursorAnimReset();
            bar.sel_a = bar.sel_b = -1;
        } else ImGui::ActivateItemByID(input_id);
    }

    // the scrolling area: our own child, holding a text field as big as the text, so we always
    // know where every line is (the field never scrolls itself)
    ImVec2 view(w - gutter - 2.f, h - 2.f);
    ImGui::SetCursorScreenPos(pos + ImVec2(gutter + 1.f, 1.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8_dp);
    ImGui::BeginChild("##scroll", view, 0, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoBackground);
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ImVec2 field(std::max(widest + fpad.x * 2.f + 40_dp, view.x), std::max((float)lines * lh + fpad.y * 2.f + lh, view.y));
    if (bar.scroll_to >= 0.f) {   // a match or a line to show: in the middle of the view
        ImGui::SetScrollY(std::max(0.f, bar.scroll_to + fpad.y - view.y * 0.4f));
        bar.scroll_to = -1.f;
    }
    float scroll_x = ImGui::GetScrollX(), scroll_y = ImGui::GetScrollY();
    input_id = bar.input_id = ImGui::GetID("##code");
    was_active = ImGui::GetActiveID() == input_id;

    CodeCallback cb;
    cb.text = text;
    cb.lang = &L;
    cb.tab_size = std::max(1, o.tab_size);
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackCharFilter |
                                ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_NoHorizontalScroll;
    if (o.read_only) flags |= ImGuiInputTextFlags_ReadOnly;
    if (was_active && ImGui::IsKeyPressed(ImGuiKey_Tab) && io.KeyShift) cb.dedent = true;
    if (was_active && !o.read_only && io.KeyCtrl && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Slash, false)) cb.comment = true;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, fpad);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));   // ImGui draws the cursor and selection; we draw the text
    bool changed = ImGui::InputTextMultiline("##code", text->data(), text->capacity() + 1, field, flags, code_callback, &cb);
    bool active = ImGui::IsItemActive();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    ImGui::GetStateStorage()->SetBool(frame_id, active || bar_active);
    if (changed) {   // the text moved under us: recount the lines
        starts.assign(1, 0);
        for (int i = 0; i < (int)text->size(); i++) if ((*text)[(size_t)i] == '\n') starts.push_back(i + 1);
        lines = (int)starts.size();
        if (bar.find) matches = code_matches(*text, bar.query);
    }

    // the cursor's line and column; keep it in view while typing or moving it
    int cursor = -1, cur_line = 0;
    if (ImGuiInputTextState* st = ImGui::GetInputTextState(input_id); st && active) cursor = std::min(st->GetCursorPos(), (int)text->size());
    if (cursor >= 0) {
        bar.last_cursor = cursor;
        cur_line = line_of(cursor);
        const char* ls = text->c_str() + starts[(size_t)cur_line];
        float cx = mono->CalcTextSizeA(fs, FLT_MAX, 0.f, ls, text->c_str() + cursor).x + fpad.x;
        float cy = (float)cur_line * lh + fpad.y;
        ImGuiStorage* store = ImGui::GetStateStorage();
        ImGuiID last_id = ImGui::GetID("##lastcur");
        if (store->GetInt(last_id, -1) != cursor || changed) {
            if (cy < scroll_y) ImGui::SetScrollY(cy - fpad.y);
            else if (cy + lh > scroll_y + view.y - 8_dp) ImGui::SetScrollY(cy + lh - view.y + fpad.y + 8_dp);
            if (cx < scroll_x + 8_dp) ImGui::SetScrollX(std::max(0.f, cx - 40_dp));
            else if (cx > scroll_x + view.x - 16_dp) ImGui::SetScrollX(cx - view.x + 48_dp);
        }
        store->SetInt(last_id, cursor);
        if (o.cursor_line) *o.cursor_line = cur_line + 1;
        if (o.cursor_column) *o.cursor_column = cursor - starts[(size_t)cur_line] + 1;
    }
    const char* base = text->c_str();
    // a byte offset as a point at the top of its character
    auto point_of = [&](int offset) {
        int ln = line_of(offset);
        const char* ls = base + starts[(size_t)ln];
        return ImVec2(origin.x + fpad.x + mono->CalcTextSizeA(fs, FLT_MAX, 0.f, ls, base + offset).x, origin.y + fpad.y + (float)ln * lh);
    };

    // the highlighted text, visible lines only (block comments are followed from the top)
    int first = std::max(0, (int)((scroll_y - fpad.y) / lh) - 1), last = std::min(lines - 1, (int)((scroll_y + view.y) / lh) + 1);
    if (active && cursor >= 0)   // the current line, softly
        cdl->AddRectFilled(ImVec2(origin.x, origin.y + fpad.y + cur_line * lh), ImVec2(origin.x + field.x, origin.y + fpad.y + (cur_line + 1) * lh), col(t.hover, 0.45f));
    // find matches behind the text, the current one brighter
    if (bar.find && !matches.empty()) {
        bar.current = std::min(std::max(bar.current, 0), (int)matches.size() - 1);
        int lo = starts[(size_t)first], hi = last + 1 < lines ? starts[(size_t)last + 1] : (int)text->size();
        for (int k = 0; k < (int)matches.size(); k++) {
            int m = matches[(size_t)k];
            if (m < lo || m > hi) continue;
            ImVec2 a = point_of(m), b = point_of(std::min(m + (int)bar.query.size(), (int)text->size()));
            if (b.y != a.y) b = ImVec2(a.x + 8_dp, a.y);   // across a line end: just its start
            cdl->AddRectFilled(a, ImVec2(b.x, b.y + lh), col(t.accent, k == bar.current ? 0.45f : 0.2f), 3_dp);
        }
    }
    // the bracket at the cursor and its partner
    if (active && cursor >= 0) {
        auto br = code_bracket(*text, cursor);
        if (br.first >= 0)
            for (int at : {br.first, br.second}) {
                ImVec2 a = point_of(at), b = point_of(at + 1);
                stroke_rect(cdl, a, ImVec2(b.x, a.y + lh), col(t.accent, 0.8f), 3_dp, 1_dp);
            }
    }
    int state = 0;
    std::vector<std::pair<int, CodeTok>> toks;
    for (int i = 0; i <= last; i++) {
        const char* ls = base + starts[(size_t)i];
        const char* le = base + (i + 1 < lines ? starts[(size_t)i + 1] - 1 : (int)text->size());
        code_tokens(L, ls, le, state, toks);
        if (i < first) continue;
        float x = origin.x + fpad.x, y = origin.y + fpad.y + (float)i * lh;
        int from = 0;
        for (auto& tk : toks) {
            const char* a = ls + from;
            const char* b = ls + tk.first;
            cdl->AddText(mono, fs, ImVec2(x, y), col(code_color(tk.second)), a, b);
            x += mono->CalcTextSizeA(fs, FLT_MAX, 0.f, a, b).x;
            from = tk.first;
        }
    }
    // problems: a wavy underline, the message when hovered
    const CodeEditorOpts::Mark* hovered_mark = nullptr;
    for (const CodeEditorOpts::Mark& m : o.marks) {
        int ln = m.line - 1;
        if (ln < first || ln > last || ln >= lines) continue;
        int ls = starts[(size_t)ln], le = ln + 1 < lines ? starts[(size_t)ln + 1] - 1 : (int)text->size();
        int a = ls, b = le;
        if (m.column > 0) {
            a = std::min(ls + m.column - 1, le);
            if (m.length > 0) b = std::min(a + m.length, le);
            else { b = a; while (b < le && code_ident(base[b])) b++; if (b == a) b = std::min(a + 1, le); }
        } else while (a < le && (base[a] == ' ' || base[a] == '\t')) a++;
        ImVec2 pa = point_of(a), pb = point_of(b);
        if (pb.x - pa.x < 6_dp) pb.x = pa.x + 6_dp;
        float y = pa.y + lh - 2_dp;
        ImU32 wc = col(m.warning ? t.warning : t.danger);
        ImVec2 pts[256];
        int n = 0;
        for (float x = pa.x; x <= pb.x && n < 256; x += 2_dp, n++) pts[n] = ImVec2(x, y + ((n & 1) ? 1.5_dp : -1.5_dp) * 0.8f);
        if (n >= 2) polyline(cdl, pts, n, wc, 1.2_dp);
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(pa.x, pa.y), ImVec2(pb.x, pa.y + lh))) hovered_mark = &m;
    }
    if (hovered_mark) tip(true, hovered_mark, hovered_mark->message.c_str());
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(field);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    // line numbers in the gutter, following the scroll (problem lines get a dot)
    if (o.line_numbers) {
        dl->PushClipRect(pos + ImVec2(1.f, 1.f), pos + ImVec2(gutter, h - 1.f), true);
        dl->AddLine(ImVec2(pos.x + gutter, pos.y + 1.f), ImVec2(pos.x + gutter, pos.y + h - 1.f), col(t.border));
        for (int i = first; i <= last; i++) {
            char n[16];
            snprintf(n, sizeof n, "%d", i + 1);
            float nw = mono->CalcTextSizeA(fs, FLT_MAX, 0.f, n).x;
            ImVec2 np(pos.x + gutter - 10_dp - nw, pos.y + 1.f + fpad.y + (float)i * lh - scroll_y);
            dl->AddText(mono, fs, np, col(i == cur_line && cursor >= 0 ? t.text : t.faint), n);
        }
        for (const CodeEditorOpts::Mark& m : o.marks)
            if (m.line - 1 >= first && m.line - 1 <= last)
                dl->AddCircleFilled(ImVec2(pos.x + 6_dp, pos.y + 1.f + fpad.y + (float)(m.line - 1) * lh - scroll_y + lh * 0.5f), 2.5_dp, col(m.warning ? t.warning : t.danger));
        dl->PopClipRect();
    }
    ImGui::PopFont();

    // the find / replace / go-to bar, over the top right corner (a child, so it's above the code)
    if (bar.find || bar.go) {
        const float fh = 28_dp, bpad = 6_dp;
        float bw = std::min(w - 16_dp, bar.go ? 220_dp : 340_dp);
        float bh = bpad * 2.f + fh + (bar.find && bar.replace ? fh + 6_dp : 0.f);
        ImVec2 bp(pos.x + w - bw - 10_dp, pos.y + 6_dp);
        ImGui::SetCursorScreenPos(bp);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(bpad, bpad));
        ImGui::BeginChild("##bar_child", ImVec2(bw, bh), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
        ImDrawList* bdl = ImGui::GetWindowDrawList();
        bdl->PushClipRectFullScreen();
        draw_shadow(bdl, bp, bp + ImVec2(bw, bh), 9_rd, 0.7f, 0.35f);
        bdl->PopClipRect();
        bdl->AddRectFilled(bp, bp + ImVec2(bw, bh), col(mix(t.surface, t.raised, 0.6f)), 9_rd);
        bdl->AddRect(bp, bp + ImVec2(bw, bh), col(t.border), 9_rd);
        auto field_at = [&](const char* fid, Box b, char* buf, size_t n, const char* hint, ImGuiInputTextFlags fl) {
            field_frame(bdl, b.min, b.max, 0.f, ImGui::GetActiveID() == ImGui::GetID(fid) ? 1.f : 0.f, 6_rd);
            ImGui::SetCursorScreenPos(ImVec2(b.min.x + 1_dp, text_top_for(c.body, c.fs - 1_dp, b.center().y) - 6_dp));
            ImGui::SetNextItemWidth(b.w() - 2_dp);
            push_text_colors(t.text, t.faint);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7_dp, 6_dp));
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
            bool r = ImGui::InputTextWithHint(fid, hint, buf, n, fl);
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar();
            return r;
        };
        ImGui::PushFont(c.body, c.fs - 1_dp);
        Box row = Box::at(ImGui::GetCursorScreenPos(), ImVec2(bw - bpad * 2.f, fh));
        if (bar.go) {
            ImGui::SetCursorScreenPos(row.min);
            Box f = row;
            if (bar.focus) { ImGui::SetKeyboardFocusHere(); bar.focus = false; }
            char hint[48];
            snprintf(hint, sizeof hint, "%s (1-%d)", ui_text("ui.go_to_line"), lines);
            if (field_at("##line", f, bar.line, sizeof bar.line, hint, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                int ln = std::min(std::max(atoi(bar.line), 1), lines) - 1;
                select_range(starts[(size_t)ln], starts[(size_t)ln]);
                bar.go = false;
            }
        } else {
            auto step = [&](int dir) {
                if (matches.empty()) return;
                bar.current = (bar.current + dir + (int)matches.size()) % (int)matches.size();
                bar.scroll_to = (float)line_of(matches[(size_t)bar.current]) * lh;
            };
            Box r1 = row;
            Box close_b = r1.take_right(fh, 2_dp);
            Box rep_b = o.read_only ? Box() : r1.take_right(fh, 2_dp);
            Box next_b = r1.take_right(fh, 2_dp), prev_b = r1.take_right(fh, 4_dp);
            char count[32];
            if (bar.query.empty()) count[0] = 0;
            else snprintf(count, sizeof count, ui_text("ui.n_of_m"), matches.empty() ? 0 : bar.current + 1, (int)matches.size());
            Box count_b = r1.take_right(count[0] ? text_w(c.body, c.fs - 2_dp, count) + 8_dp : 0.f, 2_dp);
            if (count[0]) text_in(bdl, c.body, c.fs - 2_dp, count_b, col(matches.empty() ? t.danger : t.muted), count, AlignRight);
            char q[256];
            snprintf(q, sizeof q, "%s", bar.query.c_str());
            if (bar.focus) { ImGui::SetKeyboardFocusHere(); bar.focus = false; }
            bool enter = field_at("##find", r1, q, sizeof q, ui_text("ui.find"), ImGuiInputTextFlags_EnterReturnsTrue);
            if (bar.query != q) {   // a new query: the first match after the cursor
                bar.query = q;
                matches = code_matches(*text, bar.query);
                bar.current = 0;
                for (int k = 0; k < (int)matches.size(); k++) if (matches[(size_t)k] >= bar.last_cursor) { bar.current = k; break; }
                if (!matches.empty()) bar.scroll_to = (float)line_of(matches[(size_t)bar.current]) * lh;
            }
            if (enter) { step(io.KeyShift ? -1 : 1); bar.focus = true; }
            auto bar_button = [&](const char* bid, const char* icon, Box b, const char* tipk, bool lit = false) {
                ImGui::SetCursorScreenPos(b.min);
                return icon_button(bid, icon, {.lit = lit, .flat = true, .size = b.w() / dp(1.f), .tooltip = tipk});
            };
            if (bar_button("##prev", TS_ICON_CHEVRON_UP, prev_b, nullptr)) step(-1);
            if (bar_button("##next", TS_ICON_CHEVRON_DOWN, next_b, nullptr)) step(1);
            if (!o.read_only && bar_button("##rep", TS_ICON_REPLACE, rep_b, ui_text("ui.replace"), bar.replace)) bar.replace = !bar.replace;
            if (bar_button("##close", TS_ICON_X, close_b, nullptr)) bar.find = false;
            if (bar.replace && !o.read_only) {
                Box r2 = Box::at(ImVec2(row.min.x, row.max.y + 6_dp), ImVec2(row.w(), fh));
                float aw = text_w(c.body, c.fs - 1_dp, ui_text("ui.replace_all")) + 20_dp, rw = text_w(c.body, c.fs - 1_dp, ui_text("ui.replace")) + 20_dp;
                Box all_b = r2.take_right(aw, 4_dp), one_b = r2.take_right(rw, 4_dp);
                char wbuf[256];
                snprintf(wbuf, sizeof wbuf, "%s", bar.with.c_str());
                field_at("##with", r2, wbuf, sizeof wbuf, ui_text("ui.replace"), 0);
                bar.with = wbuf;
                ImGui::SetCursorScreenPos(one_b.min);
                if (small_button("##one", nullptr, ui_text("ui.replace"), one_b.size()) && !matches.empty()) {
                    int m = matches[(size_t)bar.current];
                    text->replace((size_t)m, bar.query.size(), bar.with);
                    changed = true;
                    bar.last_cursor = m + (int)bar.with.size();
                    matches = code_matches(*text, bar.query);
                    bar.current = 0;
                    for (int k = 0; k < (int)matches.size(); k++) if (matches[(size_t)k] >= bar.last_cursor) { bar.current = k; break; }
                }
                ImGui::SetCursorScreenPos(all_b.min);
                if (small_button("##all", nullptr, ui_text("ui.replace_all"), all_b.size()) && !matches.empty()) {
                    std::string out;
                    out.reserve(text->size());
                    size_t from = 0;
                    for (int m : matches) { out.append(*text, from, (size_t)m - from); out += bar.with; from = (size_t)m + bar.query.size(); }
                    out.append(*text, from, std::string::npos);
                    *text = out;
                    changed = true;
                    matches.clear();
                }
            }
        }
        ImGui::PopFont();
        bar.active = ImGui::IsAnyItemActive() && GImGui->ActiveIdWindow == ImGui::GetCurrentWindow();
        ImGui::EndChild();
        ImGui::PopStyleVar();
    } else bar.active = false;

    ImGui::SetCursorScreenPos(pos);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PopID();
    rigid_end();
    return changed;
}

} // namespace ui
} // namespace ts
