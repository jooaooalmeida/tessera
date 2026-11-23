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


def main():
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
