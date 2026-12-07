# ui-expansion: what to check by hand before merging

Branch `ui-expansion`, 16 commits on top of `main`, all signed. Nothing is merged or pushed.
On Windows (Debug): the build has no warnings, `tessera_smoke` passes, `ctest` passes 3/3 and
`check_api --strict` passes. I checked each step with screenshots from the Direct3D 11 demo host.
The items below are things the tests can't settle: other platforms, real hardware, judgement
calls, and behaviour I chose without asking you.

## 1. Not compiled or not seen running

- **Metal blur (`examples/glfw_metal/blur_metal.h`, `main.mm`):** never compiled; there's no
  Mac here. Things to check on your Mac:
  - `main.mm` now sets `framebufferOnly = NO` and replaces how the render encoder is created;
    `blur_metal_render()` splits the draw data into two passes.
  - Look for: build errors, a black or flickering menu, and blur not lining up on Retina.
  - Overlays on ImGui's background draw list get **no blur on Metal**. That's a limit of the
    split, not a bug.
- **OpenGL 3 blur (`examples/glfw_opengl3/blur_gl3.h`):** it compiles, but I never saw it run.
  Its shaders compile at runtime. Check `tessera_demo_gl3` with Settings > Appearance >
  Background blur on and the menu opacity lowered.
- **Gamepad on a real controller:** only simulated through ImGui's nav inputs. Check:
  - the D-pad and left stick, A/B, LB/RB (tab), LT/RT (subtab), and B (hide the ring, then close);
  - the "Pad A", "LB" names in key binds.

## 2. Behaviour I chose; you may want it different

- **Config key collisions (existing design; nothing changed):** keys are 21-bit hashes of
  setting paths. That means about one collision per ~2,000 keys, and every bindable row also
  registers a `<path>.vb` key.
  - The bench hit 2 collisions with just ~630 rows (`large.g5_r7` vs `large.g12_r22.vb`).
  - In Debug a collision asserts; in Release two settings share one key in config files.
  - This is the format's limit, not the hash: it behaves like a random hash.
  - Options: a wider key (format version 2), or deterministic probing on a clash. I didn't change
    the format overnight.
- **Config authors:** a config stores only an author id, stamped when it's first saved or renamed.
  Saving over someone else's config keeps their id. The resolver is asked again for an unknown id
  after 4 s. Check that this matches how sharing will work in your backend.
- **Backups:**
  - kept in `configs/.backups/<name>/`, at least 300 s apart, the newest 10;
  - removed with the config, moved with a rename.
  - Check that the throttle and the count feel right.
- **Autosave:**
  - off by default;
  - saves 1.5 s after the last change, never while the mouse is down or text is being typed.
- **Overlay options:** they now live under hidden groups `##overlay.<id>`, with option ids
  prefixed by the overlay's id (`settings.overlays.<id>_style`, ...). Configs saved on `main`
  with the old overlay option paths won't carry those values over.
- **`Var::set_default`:** the graph uses it to apply app-set defaults after its rows exist. Check
  how it interacts with undo: a value still at the old default follows the new one.
- **Scripts:**
  - **Names:** a slash in a name means one level of folders (`aim/pistol`). Deeper paths and
    `..` are refused.
  - **Watching files:** a script that's on and changes on disk calls `on_save` and shows a toast.
    It checks about once a second.
  - **Settings cards:** a script's card is titled with its `@name`. Values save under
    `scripts.<slug>.<id>`. A script declaring a row again keeps the value and takes the new
    label and default.
- **Shared keys:** binding a key that's already used only warns: a toast plus a triangle on both
  rows, as you asked. Nothing is blocked.
- **Toast corner:** the user picks it in Settings > Interface > Notifications. Check the top corners
  against your top bar and watermark.

## 3. Worth a look in the running demo

- **Overlay right-click menu:**
  - size (50 to 200%), opacity, lock, reset, hide;
  - text quality at 50% and 200% (the fonts are scaled per overlay);
  - snapping to other overlays (Alt places freely, Shift snaps to a grid).
- **See-through menu:** set menu opacity to about 60% with blur on (Direct3D 11) and look at the
  edges and shadow. The shadow fades out as the menu becomes see-through.
- **Search:**
  - typos and accents ("feild of veiw");
  - recent searches under the empty field;
  - F1 shortcuts overlay.
- **Configs tab:**
  - "Add sample configs from others" (Components > Feedback > Actions) writes three configs into
    the **real** `configs/` folder of the demo, so delete them afterwards;
  - avatars and initials, the star, sorting, right-click > Restore a backup.
- **Scripts tab:**
  - the demo now creates `scripts/welcome.lua` and `scripts/movement/auto_strafe.lua` when the
    folder is empty (I moved your old generated `welcome.lua` to my temp folder; it's gitignored);
  - switch them on to see their settings cards and logs, and edit a file in another editor while
    it's on.
- **Toolkit tab:** new rows for tween, stagger, keyframes, plurals and relative time.

## 4. Performance changes (benchmark commit)

`tessera_bench` (Release) found that the fuzzy search cost ~20 ms a frame with 4,600 rows. Fixed by:

- **Caching matches:** search matches are cached per query, keyed by row id and language. A row
  whose label changes while the same query stays typed keeps its old match until the query
  changes.
- **Skipping off-screen drawing:** cards and rows more than 200 dp outside the view aren't drawn;
  they keep last frame's height. They're always drawn while keyboard navigation or a "reveal" is
  scrolling to a row.
  - Check: scroll long pages fast and toggle rows with `visible_if` below the fold. A stale height
    could make the page jump a little when it scrolls into view.
- **Typo matching:** no allocations now, plus a first-three-letters filter (proof sketch in the
  code comment). The fuzzy tests pass.

Before → after: page of 600 rows 1.37 → 0.28 ms, search results 20 → 0.5 ms, typing in search
16 → 4 ms, `ui::match` over 10k strings 56 → 14 ms.

## 5. Render-diff baselines

Every page's vertices differ from `main`: the speed graph changed (series, average line,
threshold), and so did the overlays, toasts and opacity. Compared with the previous commit only
the pages I touched differ. Run `python tools/render_diff/render_diff.py main` and look through
the pages before you accept.

## 6. Earlier commits on the branch (from the first sessions)

Slider options, theme tokens and density, animation, i18n plurals and RTL, `ts::image` (it fetches
over the network with WinHTTP or curl), the big toolkit commit, navigation. They all have tests and
demo rows. They deserve a skim of the diff, especially:

- the `ts::image` web fetching: timeouts and the threads it starts;
- the right-to-left layout in Arabic or Hebrew with a language file.
