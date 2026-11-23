"""Lists public declarations in include/tessera/*.h that have no doc comment.

    python tools/check_api.py            # report
    python tools/check_api.py --strict   # exit 1 if anything is undocumented (ctest runs this)

A declaration counts as documented when it has a trailing // comment, or when it sits in a group of
consecutive lines (no blank line in between) that starts with a comment. Only namespace and class
scope is checked: function bodies, enumerators and preprocessor lines are skipped, and so is
namespace detail (private by definition). Rough by design: it keeps the habit honest without a C++
parser."""
import glob, os, re, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKIP = re.compile(r"^\s*(#|namespace\b|public:|private:|protected:|template\s*<[^>]*>\s*$|friend\b|using namespace|\}|\{|$)")
OPENS_DECL_SCOPE = re.compile(r"^\s*(namespace|class|struct|union)\b[^;]*\{?\s*(//.*)?$")
OPENS_ENUM = re.compile(r"^\s*enum\b")
SKIP_FILES = {"icons.h"}   # generated: icon codepoints


def check(path):
    missing = []
    scopes = []          # 'decl' (namespace / class), 'body' (function, initialiser), 'enum', 'detail'
    pending = None       # kind for the next '{' when a declaration header spans lines
    documented = False   # the current group of lines started with a comment
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    for n, line in enumerate(lines, 1):
        s = line.strip()
        if not s:
            documented = False
            continue
        if s.startswith("//"):
            documented = True
            continue
        in_decl = not scopes or scopes[-1] == "decl"
        if "detail" in scopes:
            in_decl = False
        code = s.split("//")[0]
        if in_decl and not SKIP.match(line) and not documented and "//" not in s and pending is None:
            missing.append((n, s))
        # track scopes by braces on this line
        kind = "detail" if re.match(r"^\s*namespace\s+detail\b", line) else "decl" if OPENS_DECL_SCOPE.match(line) else "enum" if OPENS_ENUM.match(line) else "body"
        if pending is not None and "{" in code:
            kind, pending = pending, None
        elif "{" not in code and (OPENS_DECL_SCOPE.match(line) or OPENS_ENUM.match(line)) and not code.rstrip().endswith(";"):
            pending = kind
        for ch in code:
            if ch == "{":
                scopes.append(kind if in_decl or kind == "detail" else ("detail" if "detail" in scopes else "body"))
                kind = "body"   # a second brace on the same line is a body (inline function)
            elif ch == "}":
                if scopes:
                    scopes.pop()
    return missing


MODULE_TITLES = {   # header -> what its page is about
    "core.h": "ts (core vocabulary types)", "animation.h": "ts::animation", "component.h": "ts::component",
    "config.h": "ts::config", "draw.h": "ts::draw", "font.h": "ts::font", "i18n.h": "ts::i18n", "input.h": "ts::input",
    "overlay.h": "ts::overlay", "settings.h": "ts::settings", "shell.h": "ts::shell", "style.h": "ts::style",
    "theme.h": "ts::theme", "ui.h": "ts::ui", "scripts.h": "ts::scripts",
}


def declaration(line):
    """A header line as the reference shows it: inline bodies become ';' (they're implementation)."""
    code, sep, comment = line.partition("//")
    stripped = code.rstrip()
    # constructor with an initialiser list and empty body: Foo(int a) : a_(a) {}
    stripped = re.sub(r"\)\s*:\s*[^{]*\{\s*\}$", ");", stripped)
    # inline function body on one line: f() const { return x; }
    stripped = re.sub(r"(\)\s*(const)?\s*(override|final)?\s*(final)?\s*(noexcept)?\s*)\{.*\}$", lambda m: m.group(1).rstrip() + ";", stripped)
    # a function whose body starts on this line
    if stripped.endswith("{") and ")" in stripped and not re.match(r"^\s*(class|struct|enum|union)\b", stripped):
        stripped = stripped[:-1].rstrip() + ";"
    return stripped + ("  //" + comment if sep and comment.strip() else "")


def emit_page(path):
    """A Markdown page for one header: its comment blocks as text, its declarations as code.
    namespace detail, private / protected class sections and function bodies are left out."""
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    name = os.path.basename(path)
    intro_text, intro_code, i = [], [], 0
    while i < len(lines) and (lines[i].startswith("#pragma") or lines[i].startswith("//")):
        if lines[i].startswith("//"):
            raw = lines[i][2:]
            if raw.startswith("   "):
                intro_code.append(raw[3:])   # an example, indented in the comment
            else:
                intro_text.append(raw.strip())
        i += 1
    out = [f"# {MODULE_TITLES.get(name, name)}", "", f"Header: `include/tessera/{name}` (generated from its comments by `tools/check_api.py --emit`).", ""]
    if intro_text:
        out += [" ".join(intro_text), ""]
    if intro_code:
        out += ["```cpp"] + intro_code + ["```", ""]
    scopes = []          # each: [kind, private?]
    pending = None
    block_text, block_code = [], []

    def flush():
        nonlocal block_text, block_code
        text = " ".join(t for t in block_text if t)
        if block_code:
            if text:
                out.extend([text, ""])
            out.extend(["```cpp"] + block_code + ["```", ""])
        elif text and not set(text) <= set("-"):
            out.extend([text, ""])
        block_text, block_code = [], []

    for line in lines[i:]:
        s = line.strip()
        hidden = any(k == "detail" or priv for k, priv in scopes) or (scopes and scopes[-1][0] == "body")
        if not s:
            if not hidden:
                flush()
            continue
        code = s.split("//")[0]
        closing = code.strip() in ("}", "};")
        if not hidden and not closing:
            if s.startswith("//"):
                body = s[2:].strip()
                if body and set(body) <= set("-"):
                    flush()
                elif block_code:
                    block_code.append(line.rstrip())   # a comment between declarations stays with them
                else:
                    block_text.append(body)
            elif not re.match(r"^\s*(#|namespace\b|using namespace|public:|private:|protected:)", line) and not s.startswith("} //"):
                block_code.append(declaration(line))
        if scopes and re.match(r"^\s*(private|protected):", line):
            if not hidden and block_code:
                indent = len(line) - len(line.lstrip())
                block_code.append(" " * max(0, indent - 0) + "    // ...")
            scopes[-1][1] = True
        elif scopes and re.match(r"^\s*public:", line):
            scopes[-1][1] = False
        kind = "detail" if re.match(r"^\s*namespace\s+detail\b", line) else "decl" if OPENS_DECL_SCOPE.match(line) else "enum" if OPENS_ENUM.match(line) else "body"
        if pending is not None and "{" in code:
            kind, pending = pending, None
        elif "{" not in code and (OPENS_DECL_SCOPE.match(line) or OPENS_ENUM.match(line)) and not code.rstrip().endswith(";"):
            pending = kind
        for ch in code:
            if ch == "{":
                scopes.append([kind, False])
                kind = "body"
            elif ch == "}" and scopes:
                closed = scopes.pop()
                # a class / struct / enum that was being shown gets its closing brace
                if closing and closed[0] in ("decl", "enum") and not any(k == "detail" or priv for k, priv in scopes) and block_code and not code.strip().startswith("} //"):
                    if not s.startswith("} //") and "namespace" not in s:
                        block_code.append(line.rstrip())
    flush()
    return "\n".join(out).rstrip() + "\n"


def emit(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    pages = []
    for path in sorted(glob.glob(os.path.join(root, "include", "tessera", "*.h"))):
        name = os.path.basename(path)
        if name in SKIP_FILES or name == "tessera.h":
            continue
        page = name[:-2] + ".md"
        with open(os.path.join(out_dir, page), "w", encoding="utf-8", newline="\n") as f:
            f.write(emit_page(path))
        pages.append((MODULE_TITLES.get(name, name), page))
    index = ["# API reference", "", "One page per public module, generated from the header comments (the headers are the",
             "reference; regenerate with `python tools/check_api.py --emit`). Private plumbing in `ts::detail` is left out.", ""]
    index += [f"- [{title}]({page})" for title, page in pages]
    with open(os.path.join(out_dir, "README.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(index) + "\n")
    print(f"check_api: wrote {len(pages)} pages to {os.path.relpath(out_dir, root)}")


def main():
    if "--emit" in sys.argv:
        emit(os.path.join(root, "docs", "reference"))
        return
    strict = "--strict" in sys.argv
    total = 0
    for path in sorted(glob.glob(os.path.join(root, "include", "tessera", "*.h"))):
        if os.path.basename(path) in SKIP_FILES:
            continue
        missing = check(path)
        total += len(missing)
        for n, s in missing:
            print(f"{os.path.relpath(path, root)}:{n}: undocumented: {s[:100]}")
    print(f"check_api: {total} undocumented public declaration(s)")
    sys.exit(1 if strict and total else 0)


if __name__ == "__main__":
    main()
