#!/bin/sh
# Clang diagnostics (-Wall -Wextra) for the library, tests and demo, through clang-tidy (it runs the
# real clang front end; Visual Studio ships it without clang++). Prints nothing but "clean" when
# there are no warnings.
#   sh tools/clang_check.sh
cd "$(dirname "$0")/.." || exit 1
TIDY="${CLANG_TIDY:-}"
if [ -z "$TIDY" ]; then
    for c in clang-tidy "/c/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/Llvm/x64/bin/clang-tidy.exe" \
             "/c/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/Llvm/x64/bin/clang-tidy.exe"; do
        if command -v "$c" >/dev/null 2>&1 || [ -x "$c" ]; then TIDY="$c"; break; fi
    done
fi
[ -n "$TIDY" ] || { echo "clang-tidy not found (set CLANG_TIDY)"; exit 2; }
python tools/amalgamate.py >/dev/null || exit 2

found=0
check() {   # file, then compiler flags
    f="$1"; shift
    out=$("$TIDY" --quiet --checks='-*,misc-redundant-expression,clang-diagnostic-*' "$f" -- -std=c++20 -Wall -Wextra -Wno-unused-parameter -D_CRT_SECURE_NO_WARNINGS "$@" 2>&1)
    if echo "$out" | grep -q "USAGE:"; then echo "clang-tidy failed to run on $f"; found=1; return; fi
    hits=$(echo "$out" | grep -E "clang-diagnostic|error:" | grep -v "third_party")
    if [ -n "$hits" ]; then echo "$hits"; found=1; fi
}
for f in tests/*.cpp; do check "$f" -I single_include -I include -I src -I third_party/imgui; done
for f in $(find src -name '*.cpp' ! -path 'src/components/*' ! -path 'src/overlays/*' ! -path 'src/shell/*'); do check "$f" -I include -I src -I third_party/imgui; done
for f in src/components/*.cpp src/overlays/*.cpp src/shell/*.cpp; do check "$f" -I include -I third_party/imgui; done   # public headers only
check examples/demo.cpp -I include -I third_party/imgui -I examples
[ $found = 0 ] && echo clean
exit $found
