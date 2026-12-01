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
import subprocess
import sys
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent

KEEP_BOARDS = {"host_sim"}
KEEP_MCUS = {"common", "host"}
KEEP_PRESETS_BASE = {"host_sim"}
KEEP_PRESETS_RTOS = {"host_sim_freertos"}
COPY_IGNORE_TOP = {"build"}
COPY_IGNORE_ALL = {".git", "__pycache__"}

PROJECT_NAME_RE = re.compile(r"^[A-Za-z][A-Za-z0-9_-]*$")

MINIMAL_APP_MAIN_C = """\
#include "app/app.h"
#include "bsp/bsp.h"

#include "core/assert.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/osal.h"
#include "core/types.h"

#define APP_TAG "app"
#define APP_LOOP_PERIOD_MS 500u

static void app_assert_handler(const char *file, uint32_t line,
                               const char *expr)
{
    LOG_E(APP_TAG, "ASSERT FAILED: %s (%s:%lu)", expr, file,
          (unsigned long)line);
    bsp_fatal(KEEL_ERR_FAIL);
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
    keel_err_t err = KEEL_OK;
    uint32_t cycle = 0u;
    uint32_t last_wake_ms = 0u;
    bsp_fault_info_t fault = {
        .type = BSP_FAULT_NONE,
        .pc = 0u,
        .lr = 0u,
        .psr = 0u,
        .err = KEEL_OK,
    };

    core_assert_set_handler(app_assert_handler);

    /* Stage 1: Clock tree, core timebase, early hardware prep */
    err = bsp_stage1_early_init();
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    /* Stage 2: Diagnostic UART and logging sink */
    err = bsp_stage2_diag_init();
    if (err != KEEL_OK)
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
    if (err != KEEL_OK)
    {
        LOG_E(APP_TAG, "[Stage 3] Board device init failed: %s",
              keel_err_str(err));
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

MINIMAL_APP_FREERTOS_C = """\
#include "app/app.h"
#include "bsp/bsp.h"

#include "core/assert.h"
#include "core/err.h"
#include "core/fw_info.h"
#include "core/log.h"
#include "core/types.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stddef.h>

#define APP_TAG "app"
#define APP_LOOP_PERIOD_MS 500u
#define APP_MAIN_STACK_WORDS 256u

static StaticTask_t g_main_tcb;
static StackType_t g_main_stack[APP_MAIN_STACK_WORDS];
static uint32_t g_max_cycles = 0u;

static void app_assert_handler(const char *file, uint32_t line,
                               const char *expr)
{
    LOG_E(APP_TAG, "ASSERT FAILED: %s (%s:%lu)", expr, file,
          (unsigned long)line);
    bsp_fatal(KEEL_ERR_FAIL);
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

static void app_main_task(void *arg)
{
    uint32_t cycle = 0u;
    TickType_t last_wake = xTaskGetTickCount();

    UNUSED(arg);
    while ((g_max_cycles == 0u) || (cycle < g_max_cycles))
    {
        cycle++;
        bsp_watchdog_kick();
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_LOOP_PERIOD_MS));
    }

    LOG_I(APP_TAG, "Completed %lu cycles, stopping scheduler",
          (unsigned long)cycle);
#ifdef KEEL_FREERTOS_PORT_POSIX
    vTaskEndScheduler();
#endif
}

int app_run(uint32_t max_cycles)
{
    keel_err_t err = KEEL_OK;
    bsp_fault_info_t fault = {
        .type = BSP_FAULT_NONE,
        .pc = 0u,
        .lr = 0u,
        .psr = 0u,
        .err = KEEL_OK,
    };

    core_assert_set_handler(app_assert_handler);

    /* Stage 1: Clock tree, core timebase, early hardware prep */
    err = bsp_stage1_early_init();
    if (err != KEEL_OK)
    {
        return (int)err;
    }

    /* Stage 2: Diagnostic UART and logging sink */
    err = bsp_stage2_diag_init();
    if (err != KEEL_OK)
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
    if (err != KEEL_OK)
    {
        LOG_E(APP_TAG, "[Stage 3] Board device init failed: %s",
              keel_err_str(err));
        return (int)err;
    }

    /* Stage 4: Start native FreeRTOS scheduler */
    g_max_cycles = max_cycles;
    if (xTaskCreateStatic(app_main_task, "main", APP_MAIN_STACK_WORDS, NULL, 1u,
                          g_main_stack, &g_main_tcb) == NULL)
    {
        return (int)KEEL_ERR_FAIL;
    }

    vTaskStartScheduler();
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
    src_resolved = src.resolve()

    def _ignore(directory: str, names: list[str]) -> set[str]:
        ignored = COPY_IGNORE_ALL.intersection(names)
        if Path(directory).resolve() == src_resolved:
            ignored = ignored.union(COPY_IGNORE_TOP.intersection(names))
        return ignored

    shutil.copytree(src, dst, ignore=_ignore)


def _is_git_repo(target: Path) -> bool:
    if not shutil.which("git"):
        return False
    res = subprocess.run(
        ["git", "rev-parse", "--git-dir"],
        cwd=target,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    return res.returncode == 0


def _remove_git_submodules(target: Path, keep_tp: set[str]) -> list[str]:
    removed: list[str] = []
    gitmodules = target / ".gitmodules"
    if not gitmodules.exists():
        return removed

    res = subprocess.run(
        [
            "git",
            "config",
            "--file",
            str(gitmodules),
            "--get-regexp",
            r"^submodule\..*\.path$",
        ],
        cwd=target,
        capture_output=True,
        text=True,
    )
    if res.returncode != 0:
        return removed

    for line in res.stdout.splitlines():
        parts = line.strip().split(None, 1)
        if len(parts) != 2:
            continue
        key, sub_path = parts
        sub_name = key[len("submodule.") : -len(".path")]
        rel_parts = Path(sub_path).parts
        if len(rel_parts) >= 2 and rel_parts[0] == "third_party":
            if rel_parts[1] in keep_tp:
                continue

        subprocess.run(
            ["git", "submodule", "deinit", "-f", "--", sub_path],
            cwd=target,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        subprocess.run(
            ["git", "rm", "-f", "--ignore-unmatch", "--", sub_path],
            cwd=target,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        mod_path_res = subprocess.run(
            ["git", "rev-parse", "--git-path", f"modules/{sub_name}"],
            cwd=target,
            capture_output=True,
            text=True,
        )
        if mod_path_res.returncode == 0 and mod_path_res.stdout.strip():
            mod_dir = Path(mod_path_res.stdout.strip())
            if not mod_dir.is_absolute():
                mod_dir = target / mod_dir
            _remove_path(mod_dir)

        _remove_path(target / sub_path)
        removed.append(Path(sub_path).name)

    if gitmodules.exists() and not gitmodules.read_text(encoding="utf-8").strip():
        subprocess.run(
            ["git", "rm", "-f", "--ignore-unmatch", "--", ".gitmodules"],
            cwd=target,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if gitmodules.exists():
            gitmodules.unlink()

    return removed


def _update_presets(target: Path, keep_presets: set[str]) -> None:
    presets_path = target / "CMakePresets.json"
    if not presets_path.exists():
        return
    data = json.loads(presets_path.read_text(encoding="utf-8"))
    if "configurePresets" in data:
        data["configurePresets"] = [
            p for p in data["configurePresets"] if p.get("name") in keep_presets
        ]
    if "buildPresets" in data:
        data["buildPresets"] = [
            p for p in data["buildPresets"] if p.get("name") in keep_presets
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


def _reset_app(target: Path, keep_rtos: bool) -> None:
    app_main = target / "app" / "app.c"
    app_rtos = target / "app" / "app_freertos.c"
    if app_rtos.exists():
        app_rtos.unlink()
    if app_main.exists():
        content = MINIMAL_APP_FREERTOS_C if keep_rtos else MINIMAL_APP_MAIN_C
        app_main.write_text(content, encoding="utf-8")


def init_project(
    target: Path,
    project_name: str,
    keep_app: bool,
    keep_rtos: bool,
    in_place: bool,
) -> int:
    keep_tp = {"freertos_kernel"} if keep_rtos else set()
    keep_presets = KEEP_PRESETS_RTOS if keep_rtos else KEEP_PRESETS_BASE

    if keep_rtos and not (target / "third_party" / "freertos_kernel" / "tasks.c").exists():
        print(
            "ERROR: --keep-rtos requires third_party/freertos_kernel/tasks.c "
            "(initialize submodules first)",
            file=sys.stderr,
        )
        return 1

    removed_boards = _prune_dir_by_whitelist(
        target / "bsp" / "boards", KEEP_BOARDS
    )
    removed_mcus = _prune_dir_by_whitelist(target / "bsp" / "mcu", KEEP_MCUS)

    removed_rtos: list[str] = []
    if not keep_rtos:
        removed_rtos = _prune_dir_by_whitelist(target / "bsp" / "rtos", set())
        if (target / "bsp" / "rtos").exists():
            shutil.rmtree(target / "bsp" / "rtos")

    removed_tp: list[str] = []
    gitmodules = target / ".gitmodules"
    removed_gitmodules = False

    if in_place and _is_git_repo(target):
        removed_tp.extend(_remove_git_submodules(target, keep_tp))
        removed_gitmodules = not gitmodules.exists()
    else:
        if gitmodules.exists():
            gitmodules.unlink()
            removed_gitmodules = True

    for name in _prune_dir_by_whitelist(target / "third_party", keep_tp):
        if name not in removed_tp:
            removed_tp.append(name)

    (target / "third_party").mkdir(exist_ok=True)
    if not keep_rtos:
        (target / "third_party" / ".gitkeep").write_text("", encoding="utf-8")

    build_dir = target / "build"
    if build_dir.exists():
        shutil.rmtree(build_dir)

    _update_presets(target, keep_presets)
    _update_project_name(target, project_name)
    if not keep_app:
        _reset_app(target, keep_rtos=keep_rtos)

    print(f"[init_project] Initialized '{project_name}' at {target}")
    if removed_boards:
        print(f"  Removed boards     : {', '.join(removed_boards)}")
    if removed_mcus:
        print(f"  Removed mcus       : {', '.join(removed_mcus)}")
    if removed_rtos:
        print(f"  Removed rtos       : {', '.join(removed_rtos)}")
    elif keep_rtos:
        print("  RTOS backend       : kept (freertos, native app/ API enabled)")
    if removed_tp:
        print(f"  Removed third_party: {', '.join(removed_tp)}")
    if removed_gitmodules:
        print("  Removed .gitmodules: yes")
    print(f"  App skeleton       : {'kept' if keep_app else ('minimal FreeRTOS' if keep_rtos else 'minimal baremetal')}")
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
        help="Strip demo boards/mcus/SDKs in the current repository",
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
        "--keep-rtos",
        action="store_true",
        help="Create a FreeRTOS-only project (keeps bsp/rtos/freertos & host_sim_freertos)",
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

    return init_project(
        target=target,
        project_name=args.name,
        keep_app=args.keep_app,
        keep_rtos=args.keep_rtos,
        in_place=args.in_place,
    )


if __name__ == "__main__":
    sys.exit(main())
