"""Copy the C/C++/Objective-C sources blenderui-sys builds into the crate (`csrc/`),
so the published crate is self-contained. Run before `cargo package` / `cargo publish`:

    python bindings/rust/scripts/vendor_c.py

`csrc/` is git-ignored; inside the repo, build.rs uses the repo itself. The Ruby gem vendors
the same sources into its own folder (`--dest bindings/ruby/ext/bui/csrc`, its `rake vendor`).
The destination is emptied first, so it must be new, empty, or an earlier output of this script
(which leaves a `.vendored` mark in it): any other folder is refused, not deleted.

What build.rs configures (BUI_BUILD_TESTS / EXAMPLES / PYTHON_BINDINGS / UI / QT_BACKEND
off) needs: the top CMakeLists.txt (+ the version in bindings/python/bui/_version.py),
core, types, gpu (with FreeType and the embedded Inter font), compat, kit (every window
host: Win32, X11, Cocoa .m, null; Blender's C++ in kit/intern/blender, the theme presets,
the file browser), api, ui/CMakeLists.txt (an interface target when BUI_BUILD_UI is off)
and, for the `imgui` feature, bindings/imgui (Dear ImGui, its C API, the Blender widgets
and tests/bui_png.h, which the C API includes). Test directories, generators and caches
are left out. The script checks that every source the CMake files name is present.
"""

import argparse
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DEST = ROOT / "bindings" / "rust" / "blenderui-sys" / "csrc"  # --dest moves it
# platform/a11y/include: the C ABI of bui-a11y, which the kit includes with `a11y` (the crate itself is a
# dependency of blenderui-sys, published on its own)
DIRS = ["core", "types", "gpu", "compat", "kit", "api", "bindings/imgui", "platform/wasm", "platform/a11y/include"]
FILES = ["CMakeLists.txt", "features.json", "features.cmake", "LICENSE", "bindings/python/bui/_version.py", "ui/CMakeLists.txt"]
# relative directories (from ROOT) never needed by the crate's CMake configuration
SKIP_DIRS = {"core/tests", "gpu/tests", "bindings/imgui/gen"}
SKIP_NAMES = shutil.ignore_patterns("__pycache__", "*.pyc", "*.py", "build*", "*.o", "*.obj")
# header names in CMake files that are no paths: <bui_ftoption.h> includes, find_path
NOT_FILES = {"bui_ftoption.h", "bui_ftmodule.h", "X11/Xlib.h", "shaderc/shaderc.h"}
# in a destination this script made (empty; the crate carries it, the gem's file list skips dotfiles):
# only such a folder, or an empty one, is emptied for a new copy
MARK = ".vendored"
# the destinations this script wrote before it left the mark (git-ignored, nothing else goes there)
UNMARKED = {DEST, ROOT / "bindings" / "ruby" / "ext" / "bui" / "csrc"}


def ignore(src: str, names: list[str]) -> set[str]:
    rel = Path(src).resolve().relative_to(ROOT).as_posix()
    skipped = set(SKIP_NAMES(src, names))
    skipped |= {n for n in names if f"{rel}/{n}" in SKIP_DIRS}
    return skipped


def replaceable(dest: Path) -> bool:
    """`dest` may be emptied for a new copy: it does not exist, or it is a folder that is empty or an earlier copy."""
    if not dest.exists():
        return True
    return dest.is_dir() and ((dest / MARK).is_file() or dest in UNMARKED or not any(dest.iterdir()))


def check_sources() -> list[str]:
    """Every path a vendored CMakeLists.txt names (intern/x.c, ${FT}/src/..., ...) exists."""
    missing = []
    for cm in DEST.rglob("CMakeLists.txt"):
        text = cm.read_text(encoding="utf-8", errors="replace")
        text = re.sub(r"#[^\n]*", "", text)
        ft = cm.parent / "extern" / "freetype"
        imgui = cm.parent / "extern" / "imgui"
        # not right after a backslash: `tif_\1.c` in a list(TRANSFORM ... REPLACE) is a pattern
        for tok in re.findall(r"(?<![\\\w${}/.+-])[\w${}/.+-]+\.(?:c|cc|cpp|m|mm|h|hh)\b", text):
            if "CMAKE_SOURCE_DIR" in tok or tok.startswith(("tests/", "bench/")) and cm.parent == DEST:
                continue  # examples/, tests/, bench/ of the top directory: only with tests/examples on
            path = (tok.replace("${CMAKE_CURRENT_SOURCE_DIR}/", "")
                       .replace("${FT}", str(ft)).replace("${IMGUI_DIR}", str(imgui)))
            if "$" in path or tok.startswith(("/FI", "-include")) or tok in NOT_FILES:
                continue
            p = Path(path) if Path(path).is_absolute() else cm.parent / path
            # ui/: its sources only build with BUI_BUILD_UI (off for the crate)
            if not p.exists() and cm.parent != DEST / "ui":
                missing.append(str(p.relative_to(DEST)))
    return missing


def ship_licenses() -> list[str]:
    """Copy LICENSE and THIRD_PARTY_NOTICES.md into every published crate, so the .crate carries them
    (each crate's `include` names both; the copies are git-ignored)."""
    crates = []
    for manifest in sorted((ROOT / "bindings" / "rust").glob("*/Cargo.toml")):
        text = manifest.read_text(encoding="utf-8")
        if re.search(r"^publish\s*=\s*false", text, re.M) or "LICENSE" not in text:
            continue  # not published, or it has no include list that names the files
        for name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
            shutil.copy2(ROOT / name, manifest.parent / name)
        crates.append(manifest.parent.name)
    return crates


def main() -> None:
    global DEST
    parser = argparse.ArgumentParser(description="Copy BUI's C sources into a package.")
    parser.add_argument("--dest", type=Path, help="where to (default: the Rust crate's csrc/)")
    dest = parser.parse_args().dest
    if dest:
        DEST = dest.resolve()  # another package (the Ruby gem): the crates' licenses are not its business
        # it is emptied before the copy: it must hold none of what is copied
        sources = [ROOT / d for d in DIRS + FILES]
        if ROOT.is_relative_to(DEST) or any(DEST.is_relative_to(s) or s.is_relative_to(DEST) for s in sources):
            sys.exit(f"--dest {DEST} overlaps the sources it would copy (pick a folder of its own)")
    if not replaceable(DEST):
        sys.exit(f"{DEST} exists and is not an earlier copy (it has no {MARK}): pick a new or empty folder")
    if not dest:
        shipped = ship_licenses()
        print(f"license files copied into {len(shipped)} crates: {', '.join(shipped)}")
    if DEST.exists():
        shutil.rmtree(DEST)
    DEST.mkdir(parents=True)
    (DEST / MARK).touch()  # first: an interrupted copy is still this script's to empty
    for d in DIRS:
        shutil.copytree(ROOT / d, DEST / d, ignore=ignore)
    for f in FILES:
        (DEST / f).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / f, DEST / f)
    size = sum(p.stat().st_size for p in DEST.rglob("*") if p.is_file())
    print(f"vendored {size / 1e6:.1f} MB of C sources into {DEST}")
    missing = check_sources()
    if missing:
        sys.exit("missing from csrc/ (add them to vendor_c.py):\n  " + "\n  ".join(missing))


if __name__ == "__main__":
    main()
