// ts::ui::file_field and the system's file dialog: IFileDialog on Windows, osascript on macOS,
// zenity or kdialog elsewhere. The dialog runs on a thread of its own (run with an argument list,
// never a shell), and its answer comes back to the main thread in a later frame.
#include "internal.h"

#include <mutex>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef near
#define near
#endif
#ifndef far
#define far
#endif
#include <shobjidl.h>
#undef near
#undef far
#undef small   // rpcndr.h's, which would break any variable of that name after this (single header)
#if defined(_MSC_VER)
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "uuid.lib")
#endif
#else
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace ts {

namespace {
struct DialogQueue {
    std::mutex m;
    std::vector<std::pair<std::function<void(std::string)>, std::string>> done;   // answers for the main thread
};
DialogQueue& dialog_queue() { static DialogQueue q; return q; }
ui::FileDialog& dialog_hook() { static ui::FileDialog f; return f; }
void dialog_answer(std::function<void(std::string)> fn, std::string path) {
    DialogQueue& q = dialog_queue();
    std::lock_guard<std::mutex> lock(q.m);
    q.done.emplace_back(std::move(fn), std::move(path));
}

#if defined(_WIN32)
std::wstring dialog_wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
std::string dialog_narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}
std::string system_dialog(const ui::FileOpts& o) {
    std::string result;
    HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileDialog* dlg = nullptr;
    HRESULT hr = o.save ? CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS((IFileSaveDialog**)&dlg))
                        : CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS((IFileOpenDialog**)&dlg));
    if (SUCCEEDED(hr) && dlg) {
        DWORD flags = 0;
        dlg->GetOptions(&flags);
        flags |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR;
        if (o.folder) flags |= FOS_PICKFOLDERS;
        if (o.save) flags |= FOS_OVERWRITEPROMPT;
        dlg->SetOptions(flags);
        if (!o.title.empty()) dlg->SetTitle(dialog_wide(o.title).c_str());
        std::vector<std::wstring> names, specs;
        std::vector<COMDLG_FILTERSPEC> filters;
        if (!o.folder) {
            for (auto& f : o.filters) { names.push_back(dialog_wide(f.first)); specs.push_back(dialog_wide(f.second)); }
            for (size_t i = 0; i < names.size(); i++) filters.push_back({names[i].c_str(), specs[i].c_str()});
            if (!filters.empty()) dlg->SetFileTypes((UINT)filters.size(), filters.data());
        }
        if (SUCCEEDED(dlg->Show(nullptr))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item)) && item) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) { result = dialog_narrow(path); CoTaskMemFree(path); }
                item->Release();
            }
        }
        dlg->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return result;
}
#else
// runs a program with an argument list and returns what it printed (its exit code in *status)
std::string dialog_run(const char* exe, const std::vector<std::string>& args, int* status) {
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back((char*)a.c_str());
    argv.push_back(nullptr);
    int fds[2];
    *status = -1;
    if (pipe(fds) != 0) return {};
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
    posix_spawn_file_actions_addclose(&fa, fds[0]);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", 1 /* O_WRONLY */, 0);
    pid_t pid = 0;
    int rc = posix_spawnp(&pid, exe, &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    close(fds[1]);
    if (rc != 0) { close(fds[0]); return {}; }
    std::string out;
    char buf[4096];
    for (;;) {
        ssize_t n = read(fds[0], buf, sizeof buf);
        if (n <= 0) break;
        if (out.size() < 65536) out.append(buf, (size_t)n);
    }
    close(fds[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    *status = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}
// AppleScript string literal: quotes and backslashes escaped
std::string apple_quote(const std::string& s) {
    std::string r = "\"";
    for (char ch : s) { if (ch == '"' || ch == '\\') r += '\\'; r += ch; }
    return r + "\"";
}
std::string system_dialog(const ui::FileOpts& o) {
    int status = -1;
#if defined(__APPLE__)
    std::string prompt = o.title.empty() ? "" : " with prompt " + apple_quote(o.title);
    std::string script = o.folder ? "POSIX path of (choose folder" + prompt + ")"
                       : o.save   ? "POSIX path of (choose file name" + prompt + ")"
                                  : "POSIX path of (choose file" + prompt + ")";
    std::string out = dialog_run("/usr/bin/osascript", {"osascript", "-e", script}, &status);
    return status == 0 ? out : std::string();
#else
    std::vector<std::string> z = {"zenity", "--file-selection"};
    if (o.folder) z.push_back("--directory");
    if (o.save) { z.push_back("--save"); z.push_back("--confirm-overwrite"); }
    if (!o.title.empty()) z.push_back("--title=" + o.title);
    for (auto& f : o.filters) {
        std::string pattern = f.second;
        for (char& ch : pattern) if (ch == ';') ch = ' ';
        z.push_back("--file-filter=" + f.first + " | " + pattern);
    }
    std::string out = dialog_run("zenity", z, &status);
    if (status == 0 || status == 1) return status == 0 ? out : std::string();   // 1: cancelled
    std::vector<std::string> k = {"kdialog", o.folder ? "--getexistingdirectory" : o.save ? "--getsavefilename" : "--getopenfilename", "."};
    if (!o.folder && !o.filters.empty()) {
        std::string pattern;
        for (auto& f : o.filters) { std::string p = f.second; for (char& ch : p) if (ch == ';') ch = ' '; pattern += (pattern.empty() ? "" : "\n") + p + "|" + f.first; }
        k.push_back(pattern);
    }
    if (!o.title.empty()) { k.push_back("--title"); k.push_back(o.title); }
    out = dialog_run("kdialog", k, &status);
    return status == 0 ? out : std::string();
#endif
}
#endif

// file_field's answers by field id (the frame after the dialog closed)
std::unordered_map<ImGuiID, std::string>& field_answers() { static std::unordered_map<ImGuiID, std::string> m; return m; }
} // namespace

// The dialogs' answers, run on the main thread (each frame, from ts::shell::render and the fields).
void dialogs_frame() {
    std::vector<std::pair<std::function<void(std::string)>, std::string>> done;
    {
        DialogQueue& q = dialog_queue();
        std::lock_guard<std::mutex> lock(q.m);
        done.swap(q.done);
    }
    for (auto& d : done) if (d.first) d.first(d.second);
}

namespace ui {

void set_file_dialog(FileDialog fn) { dialog_hook() = std::move(fn); }

void open_file_dialog(const FileOpts& o, std::function<void(std::string path)> done) {
    if (dialog_hook()) {   // the app's own: its answer still comes back on the main thread
        dialog_hook()(o, [done](std::string path) { dialog_answer(done, std::move(path)); });
        return;
    }
    std::thread([o, done]() { dialog_answer(done, system_dialog(o)); }).detach();
}

bool file_field(const char* label, std::string* path, const FileOpts& o) {
    dialogs_frame();
    return control(label, [&](RowSpec& r, bool labelled) {
        Context& c = ctx();
        float w = row_width(labelled, 220_dp);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGuiID id = ImGui::GetID("##file");
        bool changed = false;
        auto& answers = field_answers();
        auto it = answers.find(id);
        if (it != answers.end()) {
            if (!it->second.empty() && it->second != *path) { *path = it->second; changed = true; }
            answers.erase(it);
        }
        const float bw = style::metrics().field;
        // the label, then the text field and the browse button where a field goes
        float fw = labelled ? std::min(std::max(w * 0.52f, 160_dp), 260_dp) : w;
        if (labelled) {
            ImGui::SetCursorScreenPos(p);
            ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - fw - 8_dp), bw));
            bool hov = ImGui::IsItemHovered();
            row_tip(r, hov);
            row_label(ImGui::GetWindowDrawList(), r, p, bw, hov ? 1.f : 0.f, w - fw - 8_dp);
        }
        InputOpts io;
        io.hint = o.hint;
        io.icon = o.folder ? TS_ICON_FOLDER_OPEN : TS_ICON_FILE;
        float prev = c.row_width_now;
        c.row_width_now = 0.f;
        RowSpec field_r;
        field_r.tooltip = r.tooltip;
        field_r.key = r.key;
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - fw, p.y));
        ImGui::BeginGroup();
        changed |= input_core(field_r, path, io, fw - bw - 6_dp);
        ImGui::EndGroup();
        c.row_width_now = prev;
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - bw, p.y));
        bool* waiting = ImGui::GetStateStorage()->GetBoolRef(ImGui::GetID("##waiting"), false);
        if (icon_button("##browse", TS_ICON_FOLDER_OPEN, {.lit = *waiting, .tooltip = ui_text("ui.browse")}) && !*waiting) {
            *waiting = true;
            ImGuiStorage* store = ImGui::GetStateStorage();
            ImGuiID wid = ImGui::GetID("##waiting");
            ImGuiWindow* win = ImGui::GetCurrentWindow();
            open_file_dialog(o, [id, wid, win, store](std::string picked) {
                field_answers()[id] = std::move(picked);
                // the window may be gone by now: only touch its storage if it still exists
                if (ImGui::FindWindowByID(win->ID) == win) store->SetBool(wid, false);
            });
        }
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, style::metrics().field));
        return changed;
    });
}

} // namespace ui
} // namespace ts
