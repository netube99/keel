#!/usr/bin/env python3
"""Initialize a clean firmware project from the keel template repository.

Uses directory-level whitelists (rather than brittle file blacklists) so newly
added demo boards, ports, or vendor SDK files are always stripped cleanly.
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import sys
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent

KEEP_BOARDS = {"host_sim"}
KEEP_MCUS = {"host"}
KEEP_PRESETS = {"host_sim"}
COPY_IGNORE_TOP = {".git", "build", "__pycache__"}

PROJECT_NAME_RE = re.compile(r"^[A-Za-z][A-Za-z0-9_-]*$")

MINIMAL_APP_MAIN_C = """\
#include "app/app.h"
#include "bsp/bsp.h"

#include "core/assert.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/types.h"
#include "hal/osal.h"

#define APP_TAG "app"
#define APP_LOOP_PERIOD_MS 500u

static void app_assert_handler(const char *file, uint32_t line,
                               const char *expr)
{
    LOG_E(APP_TAG, "ASSERT FAILED: %s (%s:%lu)", expr, file,
          (unsigned long)line);
    bsp_fatal(ERR_FAIL);
}

static void app_print_fw_info(void)
{
    const fw_info_t *info = fw_info_get();

    LOG_I(APP_TAG, "=== Firmware Metadata ===");
    LOG_I(APP_TAG, "Board : %s (rev %s)", info->board, info->board_rev);
    LOG_I(APP_TAG, "Git   : %s%s", info->git_hash,
          info->git_dirty ? "-dirty" : "");
    LOG_I(APP_TAG, "Build : %s @ %s", info->build_type, info->build_time);
}

int app_run(uint32_t max_cycles)
{
    err_t err = ERR_OK;
    uint32_t cycle = 0u;
    uint32_t last_wake_ms = 0u;
    bsp_fault_info_t fault = {
        .type = BSP_FAULT_NONE,
        .pc = 0u,
        .lr = 0u,
        .psr = 0u,
        .err = ERR_OK,
    };

    core_assert_set_handler(app_assert_handler);

    /* Stage 1: Clock tree, core timebase, early hardware prep */
    err = bsp_stage1_early_init();
    if (err != ERR_OK)
    {
        return (int)err;
    }

    /* Stage 2: Diagnostic UART and logging sink */
    err = bsp_stage2_diag_init();
    if (err != ERR_OK)
    {
        return (int)err;
    }

    LOG_I(APP_TAG, "Reset : %s", bsp_reset_reason());
    LOG_I(APP_TAG, "Clock : %s", bsp_clock_desc());
    if (bsp_last_fault(&fault))
    {
        LOG_W(APP_TAG, "Previous boot fault recorded (type=%u)",
              (unsigned int)fault.type);
    }
    app_print_fw_info();

    /* Stage 3: Board/external devices & self-check */
    err = bsp_stage3_device_init();
    if (err != ERR_OK)
    {
        LOG_E(APP_TAG, "[Stage 3] Board device init failed: %s", err_str(err));
        return (int)err;
    }

    /* Stage 4: Application main periodic loop */
    last_wake_ms = osal_get_tick_ms();
    while ((max_cycles == 0u) || (cycle < max_cycles))
    {
        cycle++;
        bsp_watchdog_kick();
        osal_delay_until(&last_wake_ms, APP_LOOP_PERIOD_MS);
    }

    LOG_I(APP_TAG, "Completed %lu cycles, exiting cleanly",
          (unsigned long)cycle);
    return 0;
}
"""


def _remove_path(path: Path) -> None:
    if path.is_dir() and not path.is_symlink():
        shutil.rmtree(path)
    elif path.exists() or path.is_symlink():
        path.unlink()


def _prune_dir_by_whitelist(base_dir: Path, keep_names: set[str]) -> list[str]:
    removed: list[str] = []
    if not base_dir.exists():
        return removed
    for entry in sorted(base_dir.iterdir()):
        if entry.name not in keep_names:
            _remove_path(entry)
            removed.append(entry.name)
    return removed


def _copy_template(src: Path, dst: Path) -> None:
    def _ignore(directory: str, names: list[str]) -> set[str]:
        if Path(directory).resolve() == src.resolve():
            return COPY_IGNORE_TOP.intersection(names)
        return {"__pycache__"}.intersection(names)

    shutil.copytree(src, dst, ignore=_ignore)


def _update_presets(target: Path) -> None:
    presets_path = target / "CMakePresets.json"
    if not presets_path.exists():
        return
    data = json.loads(presets_path.read_text(encoding="utf-8"))
    if "configurePresets" in data:
        data["configurePresets"] = [
            p for p in data["configurePresets"] if p.get("name") in KEEP_PRESETS
        ]
    if "buildPresets" in data:
        data["buildPresets"] = [
            p for p in data["buildPresets"] if p.get("name") in KEEP_PRESETS
        ]
    presets_path.write_text(
        json.dumps(data, indent=2) + "\n", encoding="utf-8"
    )


def _update_project_name(target: Path, project_name: str) -> None:
    cmake_path = target / "CMakeLists.txt"
    if not cmake_path.exists():
        return
    text = cmake_path.read_text(encoding="utf-8")
    updated = re.sub(
        r"project\(\s*[A-Za-z0-9_-]+\s+LANGUAGES\b",
        f"project({project_name} LANGUAGES",
        text,
        count=1,
    )
    cmake_path.write_text(updated, encoding="utf-8")


def _reset_app(target: Path) -> None:
    app_main = target / "app" / "app.c"
    if app_main.exists():
        app_main.write_text(MINIMAL_APP_MAIN_C, encoding="utf-8")


def init_project(
    target: Path,
    project_name: str,
    keep_app: bool,
) -> int:
    removed_boards = _prune_dir_by_whitelist(
        target / "bsp" / "boards", KEEP_BOARDS
    )
    removed_mcus = _prune_dir_by_whitelist(target / "bsp" / "mcu", KEEP_MCUS)
    removed_rtos = _prune_dir_by_whitelist(target / "bsp" / "rtos", set())
    if (target / "bsp" / "rtos").exists():
        shutil.rmtree(target / "bsp" / "rtos")
    removed_tp = _prune_dir_by_whitelist(target / "third_party", set())
    (target / "third_party").mkdir(exist_ok=True)
    (target / "third_party" / ".gitkeep").write_text("", encoding="utf-8")

    gitmodules = target / ".gitmodules"
    removed_gitmodules = False
    if gitmodules.exists():
        gitmodules.unlink()
        removed_gitmodules = True

    build_dir = target / "build"
    if build_dir.exists():
        shutil.rmtree(build_dir)

    _update_presets(target)
    _update_project_name(target, project_name)
    if not keep_app:
        _reset_app(target)

    print(f"[init_project] Initialized '{project_name}' at {target}")
    if removed_boards:
        print(f"  Removed boards     : {', '.join(removed_boards)}")
    if removed_mcus:
        print(f"  Removed mcus       : {', '.join(removed_mcus)}")
    if removed_rtos:
        print(f"  Removed rtos       : {', '.join(removed_rtos)}")
    if removed_tp:
        print(f"  Removed third_party: {', '.join(removed_tp)}")
    if removed_gitmodules:
        print("  Removed .gitmodules: yes")
    print(f"  App skeleton       : {'kept' if keep_app else 'reset to minimal'}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Create or strip a clean firmware project from the keel template"
    )
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument(
        "--output",
        type=Path,
        help="Destination directory for the new clean project (recommended)",
    )
    mode.add_argument(
        "--in-place",
        action="store_true",
        help="Strip demo boards/mcus/rtos/SDKs in the current repository",
    )
    parser.add_argument(
        "--name",
        default="keel",
        help="CMake project name (default: keel)",
    )
    parser.add_argument(
        "--keep-app",
        action="store_true",
        help="Keep existing app/app.c instead of resetting to minimal skeleton",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Required with --in-place, or to overwrite an existing --output directory",
    )

    args = parser.parse_args()

    if not PROJECT_NAME_RE.match(args.name):
        print(
            f"ERROR: invalid project name '{args.name}' (must match {PROJECT_NAME_RE.pattern})",
            file=sys.stderr,
        )
        return 1

    if args.in_place:
        if not args.force:
            print(
                "ERROR: --in-place is destructive; pass --force to confirm",
                file=sys.stderr,
            )
            return 1
        target = ROOT_DIR
    else:
        target = args.output.resolve()
        if target == ROOT_DIR.resolve():
            print(
                "ERROR: --output cannot be the template root; use --in-place --force",
                file=sys.stderr,
            )
            return 1
        if target.exists():
            if not args.force:
                print(
                    f"ERROR: destination already exists: {target} (pass --force to overwrite)",
                    file=sys.stderr,
                )
                return 1
            shutil.rmtree(target)
        _copy_template(ROOT_DIR, target)

    return init_project(target=target, project_name=args.name, keep_app=args.keep_app)


if __name__ == "__main__":
    sys.exit(main())
