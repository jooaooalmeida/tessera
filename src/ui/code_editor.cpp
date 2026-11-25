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
};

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
        cb->tab = cb->newline = cb->dedent = false;
    }
    return 0;
}

bool code_editor(const char* id, std::string* text, const CodeEditorOpts& o) {
    Context& c = ctx();
    const Theme& t = T();
    const CodeLanguage& L = o.language ? *o.language : CodeLanguage::plain();
    ImGui::PushID(id);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = c.next_width > 0.f ? c.next_width : ImGui::GetContentRegionAvail().x;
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
    float scroll_x = ImGui::GetScrollX(), scroll_y = ImGui::GetScrollY();

    CodeCallback cb;
    cb.text = text;
    cb.lang = &L;
    cb.tab_size = std::max(1, o.tab_size);
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackCharFilter |
                                ImGuiInputTextFlags_CallbackAlways | ImGuiInputTextFlags_NoHorizontalScroll;
    if (o.read_only) flags |= ImGuiInputTextFlags_ReadOnly;
    ImGuiID input_id = ImGui::GetID("##code");
    bool was_active = ImGui::GetActiveID() == input_id;
    if (was_active && ImGui::IsKeyPressed(ImGuiKey_Tab) && ImGui::GetIO().KeyShift) cb.dedent = true;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, fpad);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));   // ImGui draws the cursor and selection; we draw the text
    bool changed = ImGui::InputTextMultiline("##code", text->data(), text->capacity() + 1, field, flags, code_callback, &cb);
    bool active = ImGui::IsItemActive();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    ImGui::GetStateStorage()->SetBool(frame_id, active);
    if (changed) {   // the text moved under us: recount the lines
        starts.assign(1, 0);
        for (int i = 0; i < (int)text->size(); i++) if ((*text)[(size_t)i] == '\n') starts.push_back(i + 1);
        lines = (int)starts.size();
    }

    // the cursor's line and column; keep it in view while typing or moving it
    int cursor = -1, cur_line = 0;
    if (ImGuiInputTextState* st = ImGui::GetInputTextState(input_id); st && active) cursor = std::min(st->GetCursorPos(), (int)text->size());
    if (cursor >= 0) {
        cur_line = (int)(std::upper_bound(starts.begin(), starts.end(), cursor) - starts.begin()) - 1;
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

    // the highlighted text, visible lines only (block comments are followed from the top)
    int first = std::max(0, (int)((scroll_y - fpad.y) / lh) - 1), last = std::min(lines - 1, (int)((scroll_y + view.y) / lh) + 1);
    if (active && cursor >= 0)   // the current line, softly
        cdl->AddRectFilled(ImVec2(origin.x, origin.y + fpad.y + cur_line * lh), ImVec2(origin.x + field.x, origin.y + fpad.y + (cur_line + 1) * lh), col(t.hover, 0.45f));
    int state = 0;
    std::vector<std::pair<int, CodeTok>> toks;
    const char* base = text->c_str();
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
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(field);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    // line numbers in the gutter, following the scroll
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
        dl->PopClipRect();
    }
    ImGui::PopFont();
    ImGui::SetCursorScreenPos(pos);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PopID();
    rigid_end();
    return changed;
}

} // namespace ui
} // namespace ts
