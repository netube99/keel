#!/usr/bin/env python3
"""Lightweight BARR-C:2018 format, clang-tidy, and architecture gate for keel."""

from __future__ import annotations

import argparse
import dataclasses
import json
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent

SELF_DIRS = ("app", "middleware", "core", "hal", "drivers", "bsp", "tests")
ARCH_ISOLATED_DIRS = ("app", "middleware", "core", "hal", "drivers")
TIDY_DIRS = (
    "app",
    "middleware",
    "core",
    "hal",
    "drivers",
    "bsp/mcu/host",
    "bsp/boards/host_sim",
    "tests",
)
C_EXTENSIONS = {".c", ".h"}

FORBIDDEN_INCLUDE_RE = re.compile(
    r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.MULTILINE
)
# Globally forbidden across ALL 5 hardware-isolated layers (Zone A & Zone B).
# Portable third-party middleware libs (e.g., LittleFS, nanopb) are exposed via
# CMake SYSTEM include dirs (e.g., "lfs.h"), never via "third_party/..." paths.
FORBIDDEN_HEADER_PATTERNS = (
    re.compile(r"^at32"),
    re.compile(r"^stm32"),
    re.compile(r"^core_cm"),
    re.compile(r"^cmsis"),
    re.compile(r"^rtthread", re.IGNORECASE),
    re.compile(r"^zephyr/", re.IGNORECASE),
    re.compile(r"^third_party/"),
    re.compile(r"^bsp/[^/]+/"),
    re.compile(r"_port\.h$"),
    re.compile(r"^board_rev_cfg\.h$"),
    re.compile(r"^irq\.h$"),
)

# Native FreeRTOS headers: ALWAYS forbidden in Zone A (core/, hal/, drivers/,
# portable middleware/). Allowed in Zone B (app/ and opt-in middleware/rtos/)
# only when the project includes bsp/rtos/freertos.
FREERTOS_HEADER_PATTERNS = (
    re.compile(r"FreeRTOS", re.IGNORECASE),
    re.compile(r"^task\.h$"),
    re.compile(r"^queue\.h$"),
    re.compile(r"^semphr\.h$"),
    re.compile(r"^event_groups\.h$"),
    re.compile(r"^stream_buffer\.h$"),
    re.compile(r"^timers\.h$"),
)

LAYER_FORBIDDEN_INCLUDES: dict[str, tuple[re.Pattern[str], ...]] = {
    "core": (
        re.compile(r"^app/"),
        re.compile(r"^middleware/"),
        re.compile(r"^drivers/"),
        re.compile(r"^hal/"),
        re.compile(r"^bsp/"),
    ),
    "hal": (
        re.compile(r"^app/"),
        re.compile(r"^middleware/"),
        re.compile(r"^drivers/"),
        re.compile(r"^bsp/"),
    ),
    "drivers": (
        re.compile(r"^app/"),
        re.compile(r"^middleware/"),
        re.compile(r"^bsp/"),
    ),
    "middleware": (
        re.compile(r"^app/"),
        re.compile(r"^bsp/"),
    ),
}

FIND_PROGRAM_RE = re.compile(r"find_program\(\s*\w+\s+([^\s\)]+)")


@dataclasses.dataclass(frozen=True)
class PresetInfo:
    name: str
    binary_dir: Path
    board: str
    board_rev: str
    osal_backend: str
    toolchain_file: Path | None


def _expand_preset_vars(value: str, preset_name: str) -> str:
    return value.replace("${sourceDir}", str(ROOT_DIR)).replace(
        "${presetName}", preset_name
    )


def discover_presets() -> list[PresetInfo]:
    presets_path = ROOT_DIR / "CMakePresets.json"
    if not presets_path.exists():
        return []
    data = json.loads(presets_path.read_text(encoding="utf-8"))
    result: list[PresetInfo] = []
    for entry in data.get("configurePresets", []):
        if entry.get("hidden", False):
            continue
        name = entry.get("name", "")
        if not name:
            continue
        raw_bin = entry.get("binaryDir", f"${{sourceDir}}/build/{name}")
        binary_dir = Path(_expand_preset_vars(raw_bin, name))
        cache = entry.get("cacheVariables", {})
        board = str(cache.get("BOARD", "host_sim"))
        board_rev = str(cache.get("BOARD_REV", "1_0"))
        osal_backend = str(cache.get("KEEL_OSAL_BACKEND", "baremetal"))
        raw_tc = cache.get("CMAKE_TOOLCHAIN_FILE")
        tc_path = (
            Path(_expand_preset_vars(str(raw_tc), name)) if raw_tc else None
        )
        result.append(
            PresetInfo(
                name=name,
                binary_dir=binary_dir,
                board=board,
                board_rev=board_rev,
                osal_backend=osal_backend,
                toolchain_file=tc_path,
            )
        )
    return result


def _required_toolchain_program(tc_path: Path) -> str | None:
    if tc_path.exists():
        text = tc_path.read_text(encoding="utf-8", errors="replace")
        for match in FIND_PROGRAM_RE.finditer(text):
            prog = match.group(1).strip('"\'')
            if prog.endswith("gcc") or prog.endswith("clang"):
                return prog
    if "arm-none-eabi" in tc_path.name:
        return "arm-none-eabi-gcc"
    return None


def preset_skip_reason(preset: PresetInfo) -> str | None:
    if not (ROOT_DIR / "bsp" / "boards" / preset.board / "board.cmake").exists():
        return f"board '{preset.board}' not present"
    if preset.osal_backend == "freertos":
        if not (ROOT_DIR / "bsp" / "rtos" / "freertos").exists():
            return "bsp/rtos/freertos not present"
        if not (ROOT_DIR / "third_party" / "freertos_kernel" / "tasks.c").exists():
            return "third_party/freertos_kernel not initialized"
    if preset.toolchain_file is not None:
        prog = _required_toolchain_program(preset.toolchain_file)
        if prog and not shutil.which(prog):
            return f"cross-compiler '{prog}' not found in PATH"
    return None


def find_primary_host_preset(presets: list[PresetInfo]) -> PresetInfo | None:
    eligible_host = [
        p
        for p in presets
        if p.board == "host_sim" and preset_skip_reason(p) is None
    ]
    for p in eligible_host:
        if p.name == "host_sim":
            return p
    return eligible_host[0] if eligible_host else None


def c_files_from_compile_db(
    cc_db: Path,
    include_prefixes: tuple[str, ...],
    exclude_prefixes: tuple[str, ...] = (),
) -> list[Path]:
    entries = json.loads(cc_db.read_text(encoding="utf-8"))
    root_resolved = ROOT_DIR.resolve()
    seen: set[Path] = set()
    files: list[Path] = []
    for item in entries:
        raw_file = item.get("file", "")
        if not raw_file:
            continue
        p = Path(raw_file)
        if not p.is_absolute():
            p = Path(item.get("directory", str(ROOT_DIR))) / p
        p = p.resolve()
        if p.suffix != ".c" or p in seen or not p.exists():
            continue
        try:
            rel_str = p.relative_to(root_resolved).as_posix()
        except ValueError:
            continue
        if not any(rel_str.startswith(prefix) for prefix in include_prefixes):
            continue
        if any(rel_str.startswith(prefix) for prefix in exclude_prefixes):
            continue
        seen.add(p)
        files.append(p)
    return sorted(files)


def iter_self_files(dirs: tuple[str, ...], exts: set[str]) -> list[Path]:
    files: list[Path] = []
    for d in dirs:
        base = ROOT_DIR / d
        if not base.exists():
            continue
        for path in sorted(base.rglob("*")):
            if path.is_file() and path.suffix in exts:
                files.append(path)
    return files


def run_format(check_only: bool, files: list[Path] | None = None) -> int:
    clang_format = shutil.which("clang-format")
    if not clang_format:
        print("ERROR: clang-format not found in PATH", file=sys.stderr)
        return 1

    targets = files if files is not None else iter_self_files(SELF_DIRS, C_EXTENSIONS)
    if not targets:
        print("No C/H files found to format.")
        return 0

    cmd = [clang_format]
    if check_only:
        cmd.extend(["--dry-run", "--Werror"])
    else:
        cmd.append("-i")
    cmd.extend(str(p) for p in targets)

    res = subprocess.run(cmd, cwd=ROOT_DIR)
    if res.returncode == 0:
        mode = "check" if check_only else "in-place"
        print(f"[format:{mode}] OK ({len(targets)} files)")
    return res.returncode


def check_arch_boundaries() -> int:
    violations: list[str] = []
    has_freertos = (ROOT_DIR / "bsp" / "rtos" / "freertos").exists()
    files = iter_self_files(ARCH_ISOLATED_DIRS, C_EXTENSIONS)
    for path in files:
        rel = path.relative_to(ROOT_DIR)
        rel_posix = rel.as_posix()
        top_layer = rel.parts[0]
        layer_patterns = LAYER_FORBIDDEN_INCLUDES.get(top_layer, ())
        # Zone B: app/ and opt-in middleware/rtos/ may use native FreeRTOS when enabled
        allow_freertos = has_freertos and (
            top_layer == "app" or rel_posix.startswith("middleware/rtos/")
        )
        rtos_patterns = () if allow_freertos else FREERTOS_HEADER_PATTERNS
        text = path.read_text(encoding="utf-8", errors="replace")
        for match in FORBIDDEN_INCLUDE_RE.finditer(text):
            inc = match.group(1)
            # hal/osal.c is allowed to include hal/osal_port.h
            if inc == "hal/osal_port.h" and top_layer == "hal":
                continue
            for pat in (*FORBIDDEN_HEADER_PATTERNS, *rtos_patterns, *layer_patterns):
                if pat.search(inc):
                    violations.append(f"{rel}: forbidden include '{inc}'")
                    break

    if violations:
        print("[arch-boundary] FAILED:", file=sys.stderr)
        for v in violations:
            print(f"  {v}", file=sys.stderr)
        return 1

    print(f"[arch-boundary] OK ({len(files)} files checked)")
    return 0


def ensure_compile_commands(build_dir: Path, preset: str) -> Path | None:
    cc_db = build_dir / "compile_commands.json"
    if cc_db.exists():
        return cc_db

    print(f"[lint] {cc_db} not found; configuring {preset} preset...")
    res = subprocess.run(["cmake", "--preset", preset], cwd=ROOT_DIR)
    if res.returncode != 0 or not cc_db.exists():
        print("ERROR: failed to generate compile_commands.json", file=sys.stderr)
        return None
    return cc_db


def _tidy_batch(
    clang_tidy: str, build_dir: Path, c_files: list[Path], werror: bool
) -> int:
    if not c_files:
        return 0
    cmd = [
        clang_tidy,
        "-p",
        str(build_dir),
        "--quiet",
        "--extra-arg=-Wno-unknown-warning-option",
    ]
    if werror:
        cmd.append("--warnings-as-errors=*")
    cmd.extend(str(p) for p in c_files)

    res = subprocess.run(cmd, cwd=ROOT_DIR)
    if res.returncode == 0:
        print(
            f"[lint:clang-tidy] OK ({len(c_files)} translation units in {build_dir.name})"
        )
    return res.returncode


def run_lint(build_dir: Path | None, werror: bool) -> int:
    arch_rc = check_arch_boundaries()
    if arch_rc != 0:
        return arch_rc

    clang_tidy = shutil.which("clang-tidy")
    if not clang_tidy:
        print("ERROR: clang-tidy not found in PATH", file=sys.stderr)
        return 1

    presets = discover_presets()
    primary = find_primary_host_preset(presets)
    if primary is None:
        print("ERROR: no eligible host_sim preset found", file=sys.stderr)
        return 1

    primary_dir = build_dir if build_dir is not None else primary.binary_dir
    cc_db = ensure_compile_commands(primary_dir, primary.name)
    if cc_db is None:
        return 1

    tidy_prefixes = tuple(f"{d}/" for d in (*TIDY_DIRS, "bsp/rtos"))
    c_files = c_files_from_compile_db(cc_db, include_prefixes=tidy_prefixes)
    linted_files: set[Path] = set(c_files)
    rc = _tidy_batch(clang_tidy, primary_dir, c_files, werror)
    if rc != 0:
        return rc

    for preset in presets:
        if preset.name == primary.name:
            continue
        reason = preset_skip_reason(preset)
        if reason is not None:
            print(f"[lint] SKIP {preset.name}: {reason}")
            continue
        preset_cc_db = ensure_compile_commands(preset.binary_dir, preset.name)
        if preset_cc_db is None:
            return 1
        # Lint bsp/ files for this preset plus any app/middleware files not yet linted
        extra_files = c_files_from_compile_db(
            preset_cc_db,
            include_prefixes=("bsp/", "app/", "middleware/"),
            exclude_prefixes=("bsp/mcu/host/", "bsp/boards/host_sim/"),
        )
        batch = [
            f
            for f in extra_files
            if f.relative_to(ROOT_DIR).parts[0] == "bsp" or f not in linted_files
        ]
        linted_files.update(batch)
        rc = _tidy_batch(clang_tidy, preset.binary_dir, batch, werror)
        if rc != 0:
            return rc

    return 0


def _run_template_variant(init_script: Path, keep_rtos: bool) -> int:
    label_prefix = "template-rtos" if keep_rtos else "template-baremetal"
    preset = "host_sim_freertos" if keep_rtos else "host_sim"
    bin_dir = (
        "build/host_sim_freertos_1_0" if keep_rtos else "build/host_sim_1_0"
    )
    cycles = "--cycles=3" if keep_rtos else "--cycles=2"

    with tempfile.TemporaryDirectory(prefix=f"keel_{label_prefix}_") as tmp:
        proj_dir = Path(tmp) / "clean_proj"
        init_cmd = [
            sys.executable,
            str(init_script),
            "--output",
            str(proj_dir),
            "--name",
            "clean_proj",
        ]
        if keep_rtos:
            init_cmd.append("--keep-rtos")

        steps = [
            ("init_project", init_cmd, ROOT_DIR),
            ("check:all", [sys.executable, "tools/check.py", "all"], proj_dir),
            (
                "cmake:configure",
                ["cmake", "--preset", preset, "-DENABLE_WERROR=ON"],
                proj_dir,
            ),
            ("cmake:build", ["cmake", "--build", "--preset", preset], proj_dir),
            (
                f"{preset}:run",
                [f"./{bin_dir}/host_sim_rev1_0", cycles],
                proj_dir,
            ),
            (
                "ctest",
                ["ctest", "--test-dir", bin_dir, "--output-on-failure"],
                proj_dir,
            ),
        ]

        for label, cmd, cwd in steps:
            res = subprocess.run(cmd, cwd=cwd)
            if res.returncode != 0:
                print(
                    f"[{label_prefix}] FAILED at {label}", file=sys.stderr
                )
                return res.returncode

        boards = sorted(
            p.name for p in (proj_dir / "bsp" / "boards").iterdir() if p.is_dir()
        )
        if boards != ["host_sim"]:
            print(
                f"[{label_prefix}] FAILED: unexpected bsp/boards={boards}",
                file=sys.stderr,
            )
            return 1

        mcus = sorted(
            p.name for p in (proj_dir / "bsp" / "mcu").iterdir() if p.is_dir()
        )
        if not set(mcus).issubset({"common", "host"}) or "host" not in mcus:
            print(
                f"[{label_prefix}] FAILED: unexpected bsp/mcu={mcus}",
                file=sys.stderr,
            )
            return 1

        if (proj_dir / ".gitmodules").exists():
            print(
                f"[{label_prefix}] FAILED: .gitmodules was not stripped",
                file=sys.stderr,
            )
            return 1

        if (proj_dir / "app" / "app_freertos.c").exists():
            print(
                f"[{label_prefix}] FAILED: app/app_freertos.c was not cleaned up",
                file=sys.stderr,
            )
            return 1

        presets_data = json.loads(
            (proj_dir / "CMakePresets.json").read_text(encoding="utf-8")
        )
        preset_names = [
            p.get("name") for p in presets_data.get("configurePresets", [])
        ]
        if preset_names != [preset]:
            print(
                f"[{label_prefix}] FAILED: expected presets [{preset}], got {preset_names}",
                file=sys.stderr,
            )
            return 1

        if keep_rtos:
            if not (proj_dir / "bsp" / "rtos" / "freertos").exists():
                print(
                    f"[{label_prefix}] FAILED: bsp/rtos/freertos missing",
                    file=sys.stderr,
                )
                return 1
            if (proj_dir / "third_party" / "freertos_kernel" / ".git").exists():
                print(
                    f"[{label_prefix}] FAILED: nested .git copied into output",
                    file=sys.stderr,
                )
                return 1
        else:
            if (proj_dir / "bsp" / "rtos").exists():
                print(
                    f"[{label_prefix}] FAILED: bsp/rtos was not stripped",
                    file=sys.stderr,
                )
                return 1

    print(f"[{label_prefix}] OK")
    return 0


def run_template_check() -> int:
    init_script = ROOT_DIR / "tools" / "init_project.py"
    if not init_script.exists():
        print("ERROR: tools/init_project.py not found", file=sys.stderr)
        return 1

    rc = _run_template_variant(init_script, keep_rtos=False)
    if rc != 0:
        return rc

    if (ROOT_DIR / "bsp" / "rtos" / "freertos").exists() and (
        ROOT_DIR / "third_party" / "freertos_kernel" / "tasks.c"
    ).exists():
        rc = _run_template_variant(init_script, keep_rtos=True)
        if rc != 0:
            return rc

    return 0


def install_hooks() -> int:
    git_hooks = ROOT_DIR / ".git" / "hooks"
    if not git_hooks.exists():
        print("ERROR: .git/hooks directory not found", file=sys.stderr)
        return 1

    src = ROOT_DIR / "tools" / "pre-commit"
    dst = git_hooks / "pre-commit"
    shutil.copy2(src, dst)
    mode = dst.stat().st_mode
    dst.chmod(mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    print(f"[hooks] Installed pre-commit hook -> {dst.relative_to(ROOT_DIR)}")
    return 0


def run_ci() -> int:
    rc = run_format(check_only=True)
    if rc != 0:
        return rc
    rc = run_lint(build_dir=None, werror=True)
    if rc != 0:
        return rc

    for preset in discover_presets():
        reason = preset_skip_reason(preset)
        if reason is not None:
            print(f"[ci] SKIP {preset.name}: {reason}")
            continue

        for cmd in (
            ["cmake", "--preset", preset.name, "-DENABLE_WERROR=ON"],
            ["cmake", "--build", "--preset", preset.name],
        ):
            res = subprocess.run(cmd, cwd=ROOT_DIR)
            if res.returncode != 0:
                return res.returncode

        if preset.board == "host_sim":
            cycles = "--cycles=3" if preset.osal_backend == "freertos" else "--cycles=2"
            host_bin = preset.binary_dir / f"host_sim_rev{preset.board_rev}"
            for cmd in (
                [str(host_bin), cycles],
                [
                    "ctest",
                    "--test-dir",
                    str(preset.binary_dir),
                    "--output-on-failure",
                ],
            ):
                res = subprocess.run(cmd, cwd=ROOT_DIR)
                if res.returncode != 0:
                    return res.returncode

    boards_dir = ROOT_DIR / "bsp" / "boards"
    has_embedded_board = boards_dir.exists() and any(
        p.is_dir() and p.name != "host_sim" for p in boards_dir.iterdir()
    )
    if (ROOT_DIR / "tools" / "init_project.py").exists() and has_embedded_board:
        rc = run_template_check()
        if rc != 0:
            return rc

    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="BARR-C:2018 & architecture check runner for keel"
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p_fmt = sub.add_parser("format", help="Format self-written C/H files")
    p_fmt.add_argument(
        "--check",
        action="store_true",
        help="Check formatting without modifying files",
    )
    p_fmt.add_argument(
        "--staged",
        action="store_true",
        help="Only check/format staged files in git index",
    )

    p_lint = sub.add_parser(
        "lint", help="Run clang-tidy (all eligible presets) and architecture checks"
    )
    p_lint.add_argument(
        "--build-dir",
        default=None,
        help="Optional build directory override for primary host preset",
    )
    p_lint.add_argument(
        "--no-werror",
        action="store_true",
        help="Do not treat clang-tidy warnings as errors",
    )

    p_all = sub.add_parser("all", help="Run format --check and lint")
    p_all.add_argument(
        "--build-dir",
        default=None,
        help="Optional build directory override for primary host preset",
    )

    sub.add_parser("ci", help="Run all checks, -Werror builds, host_sim, and ctest")

    sub.add_parser(
        "template",
        help="Verify tools/init_project.py produces a clean, buildable project",
    )

    sub.add_parser("install-hooks", help="Install git pre-commit hook")

    args = parser.parse_args()

    if args.command == "format":
        files = None
        if args.staged:
            out = subprocess.check_output(
                ["git", "diff", "--cached", "--name-only", "--diff-filter=ACM"],
                cwd=ROOT_DIR,
                text=True,
            )
            files = []
            for line in out.splitlines():
                p = Path(line.strip())
                if p.parts and p.parts[0] in SELF_DIRS and p.suffix in C_EXTENSIONS:
                    files.append(ROOT_DIR / p)
        return run_format(check_only=args.check, files=files)

    if args.command == "lint":
        bdir = (ROOT_DIR / args.build_dir) if args.build_dir else None
        return run_lint(bdir, werror=not args.no_werror)

    if args.command == "all":
        rc = run_format(check_only=True)
        if rc != 0:
            return rc
        bdir = (ROOT_DIR / args.build_dir) if args.build_dir else None
        return run_lint(bdir, werror=True)

    if args.command == "ci":
        return run_ci()

    if args.command == "template":
        return run_template_check()

    if args.command == "install-hooks":
        return install_hooks()

    return 1


if __name__ == "__main__":
    sys.exit(main())
