"""Compares what the demo menu draws between a base revision and the working tree.

    python tools/render_diff/render_diff.py              # base: HEAD
    python tools/render_diff/render_diff.py main         # base: any revision
    python tools/render_diff/render_diff.py --details    # also write per-vertex dumps for diffing

Every demo page is rendered headlessly at 1280x800 and its draw data hashed. Pages with the same
hash draw exactly the same vertices and colours. Exits 1 if any page differs.
The working tree's harness builds both sides, so it must compile against the base revision too
(see the API-level block in harness.cpp)."""
import argparse, os, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(os.path.dirname(here))
work = os.path.join(root, "build", "render_diff")


def run(cmd, cwd=None, quiet=True):
    r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE if quiet else None, stderr=subprocess.STDOUT, text=True)
    if r.returncode != 0:
        if quiet:
            print(r.stdout)
        sys.exit(f"failed: {' '.join(cmd)}")
    return r.stdout if quiet else ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("base", nargs="?", default="HEAD")
    ap.add_argument("--details", action="store_true", help="write base.txt / head.txt vertex dumps into build/render_diff")
    a = ap.parse_args()

    os.makedirs(work, exist_ok=True)
    base_tree = os.path.join(work, "base")
    if os.path.isdir(base_tree):
        run(["git", "worktree", "remove", "--force", base_tree], cwd=root)
    run(["git", "worktree", "add", "--detach", base_tree, a.base], cwd=root)
    try:
        for tree in (base_tree, root):
            run([sys.executable, os.path.join(tree, "tools", "amalgamate.py")])
        bdir = os.path.join(work, "cmake")
        run(["cmake", "-S", here, "-B", bdir, f"-DROOT_BASE={base_tree}", f"-DROOT_HEAD={root}"])
        run(["cmake", "--build", bdir, "--config", "Release"])
        out = {}
        for side in ("base", "head"):
            exe = os.path.join(bdir, "Release", f"render_{side}.exe")
            if not os.path.exists(exe):
                exe = os.path.join(bdir, f"render_{side}")
            args = [exe] + ([os.path.join(work, f"{side}.txt")] if a.details else [])
            out[side] = run(args).splitlines()
    finally:
        run(["git", "worktree", "remove", "--force", base_tree], cwd=root)

    base = {l[:40].strip(): l for l in out["base"] if l.strip()}
    head = {l[:40].strip(): l for l in out["head"] if l.strip()}
    differs = False
    for name in list(base) + [n for n in head if n not in base]:
        b, h = base.get(name), head.get(name)
        if b == h:
            print(f"  same     {name}")
        else:
            differs = True
            print(f"  DIFFERS  {name}")
            print(f"           base: {b[40:].strip() if b else '(missing)'}")
            print(f"           head: {h[40:].strip() if h else '(missing)'}")
    print("render-diff: identical" if not differs else "render-diff: pages differ")
    sys.exit(1 if differs else 0)


if __name__ == "__main__":
    main()
