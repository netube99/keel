#!/usr/bin/env python3
"""Lightweight BARR-C:2018 format, clang-tidy, and architecture gate for keel."""

from __future__ import annotations

import argparse
import os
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
MCU_TIDY_DIRS = (
    "bsp/mcu/at32l021",
    "bsp/boards/at_start_l021",
)
RTOS_TIDY_DIRS = (
    "bsp/rtos/freertos",
)
C_EXTENSIONS = {".c", ".h"}

FORBIDDEN_INCLUDE_RE = re.compile(
    r'^\s*#\s*include\s*[<"]([^">]+)[">]', re.MULTILINE
)
FORBIDDEN_HEADER_PATTERNS = (
    re.compile(r"^at32"),
    re.compile(r"^stm32"),
    re.compile(r"^core_cm"),
    re.compile(r"^cmsis"),
    re.compile(r"FreeRTOS", re.IGNORECASE),
    re.compile(r"^rtthread", re.IGNORECASE),
    re.compile(r"^zephyr/", re.IGNORECASE),
    re.compile(r"^third_party/"),
    re.compile(r"^bsp/[^/]+/"),
    re.compile(r"_port\.h$"),
    re.compile(r"^board_rev_cfg\.h$"),
    re.compile(r"^irq\.h$"),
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
    files = iter_self_files(ARCH_ISOLATED_DIRS, C_EXTENSIONS)
    for path in files:
        rel = path.relative_to(ROOT_DIR)
        top_layer = rel.parts[0]
        layer_patterns = LAYER_FORBIDDEN_INCLUDES.get(top_layer, ())
        text = path.read_text(encoding="utf-8", errors="replace")
        for match in FORBIDDEN_INCLUDE_RE.finditer(text):
            inc = match.group(1)
            # hal/osal.c is allowed to include hal/osal_port.h
            if inc == "hal/osal_port.h" and top_layer == "hal":
                continue
            for pat in (*FORBIDDEN_HEADER_PATTERNS, *layer_patterns):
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


def ensure_compile_commands(build_dir: Path, preset: str = "host_sim") -> Path | None:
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


def run_lint(build_dir: Path, werror: bool) -> int:
    arch_rc = check_arch_boundaries()
    if arch_rc != 0:
        return arch_rc

    clang_tidy = shutil.which("clang-tidy")
    if not clang_tidy:
        print("ERROR: clang-tidy not found in PATH", file=sys.stderr)
        return 1

    cc_db = ensure_compile_commands(build_dir, "host_sim")
    if cc_db is None:
        return 1

    c_files = iter_self_files(TIDY_DIRS, {".c"})
    rc = _tidy_batch(clang_tidy, build_dir, c_files, werror)
    if rc != 0:
        return rc

    if (
        shutil.which("arm-none-eabi-gcc")
        and (ROOT_DIR / "bsp/boards/at_start_l021").exists()
    ):
        mcu_build = ROOT_DIR / "build/at_start_l021_1_0"
        if ensure_compile_commands(mcu_build, "at_start_l021") is None:
            return 1
        mcu_files = iter_self_files(MCU_TIDY_DIRS, {".c"})
        rc = _tidy_batch(clang_tidy, mcu_build, mcu_files, werror)
        if rc != 0:
            return rc

        if (ROOT_DIR / "bsp/rtos/freertos").exists():
            rtos_build = ROOT_DIR / "build/at_start_l021_freertos_1_0"
            if (
                ensure_compile_commands(rtos_build, "at_start_l021_freertos")
                is None
            ):
                return 1
            rtos_files = iter_self_files(RTOS_TIDY_DIRS, {".c"})
            rc = _tidy_batch(clang_tidy, rtos_build, rtos_files, werror)
            if rc != 0:
                return rc

    return 0


def run_template_check() -> int:
    init_script = ROOT_DIR / "tools" / "init_project.py"
    if not init_script.exists():
        print("ERROR: tools/init_project.py not found", file=sys.stderr)
        return 1

    with tempfile.TemporaryDirectory(prefix="keel_template_check_") as tmp:
        proj_dir = Path(tmp) / "clean_proj"
        steps = [
            (
                "init_project",
                [
                    sys.executable,
                    str(init_script),
                    "--output",
                    str(proj_dir),
                    "--name",
                    "clean_proj",
                ],
                ROOT_DIR,
            ),
            (
                "check:all",
                [sys.executable, "tools/check.py", "all"],
                proj_dir,
            ),
            (
                "cmake:configure",
                ["cmake", "--preset", "host_sim", "-DENABLE_WERROR=ON"],
                proj_dir,
            ),
            (
                "cmake:build",
                ["cmake", "--build", "--preset", "host_sim"],
                proj_dir,
            ),
            (
                "host_sim:run",
                ["./build/host_sim_1_0/host_sim_rev1_0", "--cycles=2"],
                proj_dir,
            ),
            (
                "ctest",
                [
                    "ctest",
                    "--test-dir",
                    "build/host_sim_1_0",
                    "--output-on-failure",
                ],
                proj_dir,
            ),
        ]

        for label, cmd, cwd in steps:
            res = subprocess.run(cmd, cwd=cwd)
            if res.returncode != 0:
                print(f"[template-check] FAILED at {label}", file=sys.stderr)
                return res.returncode

        boards = sorted(
            p.name for p in (proj_dir / "bsp" / "boards").iterdir() if p.is_dir()
        )
        if boards != ["host_sim"]:
            print(
                f"[template-check] FAILED: unexpected bsp/boards={boards}",
                file=sys.stderr,
            )
            return 1

        mcus = sorted(
            p.name for p in (proj_dir / "bsp" / "mcu").iterdir() if p.is_dir()
        )
        if mcus != ["host"]:
            print(
                f"[template-check] FAILED: unexpected bsp/mcu={mcus}",
                file=sys.stderr,
            )
            return 1

        if (proj_dir / "bsp" / "rtos").exists():
            print(
                "[template-check] FAILED: bsp/rtos was not stripped",
                file=sys.stderr,
            )
            return 1

        if (proj_dir / ".gitmodules").exists():
            print(
                "[template-check] FAILED: .gitmodules was not stripped",
                file=sys.stderr,
            )
            return 1

    print("[template-check] OK")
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
        "lint", help="Run clang-tidy (host_sim) and architecture boundary checks"
    )
    p_lint.add_argument(
        "--build-dir",
        default="build/host_sim_1_0",
        help="Build directory containing compile_commands.json",
    )
    p_lint.add_argument(
        "--no-werror",
        action="store_true",
        help="Do not treat clang-tidy warnings as errors",
    )

    p_all = sub.add_parser("all", help="Run format --check and lint")
    p_all.add_argument(
        "--build-dir",
        default="build/host_sim_1_0",
        help="Build directory containing compile_commands.json",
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
        return run_lint(ROOT_DIR / args.build_dir, werror=not args.no_werror)

    if args.command == "all":
        rc = run_format(check_only=True)
        if rc != 0:
            return rc
        return run_lint(ROOT_DIR / args.build_dir, werror=True)

    if args.command == "ci":
        steps = [
            lambda: run_format(check_only=True),
            lambda: run_lint(ROOT_DIR / "build/host_sim_1_0", werror=True),
            lambda: subprocess.run(
                ["cmake", "--preset", "host_sim", "-DENABLE_WERROR=ON"],
                cwd=ROOT_DIR,
            ).returncode,
            lambda: subprocess.run(
                ["cmake", "--build", "--preset", "host_sim"], cwd=ROOT_DIR
            ).returncode,
            lambda: subprocess.run(
                ["./build/host_sim_1_0/host_sim_rev1_0", "--cycles=2"],
                cwd=ROOT_DIR,
            ).returncode,
            lambda: subprocess.run(
                [
                    "ctest",
                    "--test-dir",
                    "build/host_sim_1_0",
                    "--output-on-failure",
                ],
                cwd=ROOT_DIR,
            ).returncode,
        ]
        if (ROOT_DIR / "bsp/rtos/freertos").exists() and (
            ROOT_DIR / "third_party/freertos_kernel/tasks.c"
        ).exists():
            steps.extend(
                [
                    lambda: subprocess.run(
                        [
                            "cmake",
                            "--preset",
                            "host_sim_freertos",
                            "-DENABLE_WERROR=ON",
                        ],
                        cwd=ROOT_DIR,
                    ).returncode,
                    lambda: subprocess.run(
                        [
                            "cmake",
                            "--build",
                            "--preset",
                            "host_sim_freertos",
                        ],
                        cwd=ROOT_DIR,
                    ).returncode,
                    lambda: subprocess.run(
                        [
                            "./build/host_sim_freertos_1_0/host_sim_rev1_0",
                            "--cycles=3",
                        ],
                        cwd=ROOT_DIR,
                    ).returncode,
                    lambda: subprocess.run(
                        [
                            "ctest",
                            "--test-dir",
                            "build/host_sim_freertos_1_0",
                            "--output-on-failure",
                        ],
                        cwd=ROOT_DIR,
                    ).returncode,
                ]
            )
        if (ROOT_DIR / "bsp/boards/at_start_l021").exists():
            steps.extend(
                [
                    lambda: subprocess.run(
                        [
                            "cmake",
                            "--preset",
                            "at_start_l021",
                            "-DENABLE_WERROR=ON",
                        ],
                        cwd=ROOT_DIR,
                    ).returncode,
                    lambda: subprocess.run(
                        ["cmake", "--build", "--preset", "at_start_l021"],
                        cwd=ROOT_DIR,
                    ).returncode,
                    lambda: subprocess.run(
                        [
                            "cmake",
                            "--preset",
                            "at_start_l021_freertos",
                            "-DENABLE_WERROR=ON",
                        ],
                        cwd=ROOT_DIR,
                    ).returncode,
                    lambda: subprocess.run(
                        [
                            "cmake",
                            "--build",
                            "--preset",
                            "at_start_l021_freertos",
                        ],
                        cwd=ROOT_DIR,
                    ).returncode,
                    run_template_check,
                ]
            )
        for step in steps:
            rc = step()
            if rc != 0:
                return rc
        return 0

    if args.command == "template":
        return run_template_check()

    if args.command == "install-hooks":
        return install_hooks()

    return 1


if __name__ == "__main__":
    sys.exit(main())
