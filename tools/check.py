#!/usr/bin/env python3
"""Lightweight BARR-C:2018 format, clang-tidy, and whitelist architecture gate for keel."""

from __future__ import annotations

import argparse
import concurrent.futures
import dataclasses
import json
import os
import posixpath
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent

SELF_DIRS = ("targets", "middleware", "core", "drivers", "bsp", "tests")
ARCH_ISOLATED_DIRS = ("targets", "middleware", "core", "drivers")
C_EXTENSIONS = {".c", ".h"}

COMMENT_OR_STR_RE = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.DOTALL)
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*([<"])([^">]+)[">]', re.MULTILINE)
FIND_PROGRAM_RE = re.compile(r"find_program\(\s*\w+\s+([^\s\)]+)")
GITMODULE_PATH_RE = re.compile(r"^\s*path\s*=\s*(\S+)", re.MULTILINE)
THIRD_PARTY_REF_RE = re.compile(r"third_party/[A-Za-z0-9_.-]+")
MCU_CMAKE_REF_RE = re.compile(r"bsp/mcu/[A-Za-z0-9_./-]+/mcu\.cmake")

# Hardware-free BSP contract header patterns:
# - bsp/keel_*.h : keel infrastructure hardware contracts (core/ only, zero drivers/demo)
# - bsp/bsp_*.h  : product custom hardware contracts (core/ + non-demo drivers/)
# - bsp/demo_*.h : demo-only hardware contracts (isolated to demo_* consumers)
KEEL_BSP_HEADER_RE = re.compile(r"^bsp/keel_[a-z0-9_]+\.h$")
PRODUCT_BSP_HEADER_RE = re.compile(r"^bsp/bsp(?:_[a-z0-9_]+)?\.h$")
DEMO_BSP_HEADER_RE = re.compile(r"^bsp/demo_[a-z0-9_]+\.h$")
SU_LINE_RE = re.compile(r"^(.+?):(\d+):(\d+):(.+?)\t(\d+)\t(\S+)$")

# Strict C17 standard headers (+ <atomic> for C++17 ringbuf.h interop guard)
C17_STD_HEADERS = {
    "assert.h",
    "complex.h",
    "ctype.h",
    "errno.h",
    "fenv.h",
    "float.h",
    "inttypes.h",
    "iso646.h",
    "limits.h",
    "locale.h",
    "math.h",
    "setjmp.h",
    "signal.h",
    "stdalign.h",
    "stdarg.h",
    "stdatomic.h",
    "stdbool.h",
    "stddef.h",
    "stdint.h",
    "stdio.h",
    "stdlib.h",
    "stdnoreturn.h",
    "string.h",
    "tgmath.h",
    "time.h",
    "uchar.h",
    "wchar.h",
    "wctype.h",
    "atomic",
}

CORE_GENERATED_HEADERS = {
    "fw_meta_gen.h",
    "keel_osal_cfg.h",
}

# Portable standalone third-party headers explicitly permitted in middleware/
PORTABLE_MIDDLEWARE_HEADERS: set[str] = set()

# FreeRTOS native headers permitted ONLY in Zone B (targets/<t>/ and middleware/rtos/)
FREERTOS_NATIVE_HEADERS = {
    "FreeRTOS.h",
    "task.h",
    "queue.h",
    "semphr.h",
    "event_groups.h",
    "stream_buffer.h",
    "message_buffer.h",
    "timers.h",
    "projdefs.h",
}


@dataclasses.dataclass(frozen=True)
class TargetPolicy:
    use_drivers: bool = True
    use_middleware: bool = True
    allow_freertos: bool = True


@dataclasses.dataclass(frozen=True)
class PresetInfo:
    name: str
    binary_dir: Path
    board: str
    board_rev: str
    target: str
    memory_slot: str
    osal_backend: str
    diag_backend: str
    sanitizer: str
    toolchain_file: Path | None


def _is_demo_path(rel_posix: str) -> bool:
    """Return True if a project-relative path belongs to isolated demo_* reference code."""
    parts = rel_posix.split("/")
    for part in parts:
        if part.startswith("demo_") or part.startswith("bsp_demo_") or part.startswith("test_demo_"):
            return True
    return False


def _is_demo_include(inc_norm: str) -> bool:
    """Return True if an #include path references any demo_* header."""
    parts = inc_norm.split("/")
    return any(p.startswith("demo_") for p in parts)


def _default_target_name() -> str:
    targets_root = ROOT_DIR / "targets"
    if targets_root.exists():
        found = sorted(
            p.name
            for p in targets_root.iterdir()
            if p.is_dir() and (p / "target.cmake").exists() and not p.name.startswith("demo_")
        )
        if len(found) == 1:
            return found[0]
        if "app" in found:
            return "app"
        if found:
            return found[0]
    return "demo_app"


def _parse_target_policy(target_name: str) -> TargetPolicy:
    cmake_path = ROOT_DIR / "targets" / target_name / "target.cmake"
    if not cmake_path.exists():
        return TargetPolicy()
    text = cmake_path.read_text(encoding="utf-8", errors="replace")

    use_drivers = True
    m = re.search(r"set\(\s*KEEL_TARGET_USE_DRIVERS\s+([^\s\)]+)", text)
    if m and m.group(1).strip('"\'').upper() in ("OFF", "0", "FALSE"):
        use_drivers = False

    use_middleware = True
    m = re.search(r"set\(\s*KEEL_TARGET_USE_MIDDLEWARE\s+([^\s\)]+)", text)
    if m and m.group(1).strip('"\'').upper() in ("OFF", "0", "FALSE"):
        use_middleware = False

    allow_freertos = True
    m = re.search(r"set\(\s*KEEL_TARGET_ALLOWED_OSAL\s+([^\)]+)\)", text)
    if m:
        tokens = [t.strip('"\'') for t in m.group(1).split()]
        allow_freertos = "freertos" in tokens

    return TargetPolicy(
        use_drivers=use_drivers,
        use_middleware=use_middleware,
        allow_freertos=allow_freertos,
    )


def _target_default_var(target_name: str, var_name: str, fallback: str) -> str:
    cmake_path = ROOT_DIR / "targets" / target_name / "target.cmake"
    if not cmake_path.exists():
        return fallback
    text = cmake_path.read_text(encoding="utf-8", errors="replace")
    m = re.search(rf"set\(\s*{re.escape(var_name)}\s+([^\s\)]+)", text)
    if m:
        val = m.group(1).strip('"\'')
        if val:
            return val
    return fallback


def _expand_preset_vars(value: str, preset_name: str) -> str:
    return value.replace("${sourceDir}", str(ROOT_DIR)).replace(
        "${presetName}", preset_name
    )


def _resolve_preset_entry(
    name: str,
    raw_map: dict[str, dict],
    visiting: set[str],
) -> dict:
    if name in visiting:
        raise ValueError(f"Cyclic preset inheritance detected at '{name}'")
    entry = raw_map[name]
    visiting.add(name)

    merged: dict = {"cacheVariables": {}}
    inherits = entry.get("inherits", [])
    if isinstance(inherits, str):
        inherits = [inherits]
    for parent_name in inherits:
        if parent_name not in raw_map:
            raise ValueError(f"Preset '{name}' inherits unknown preset '{parent_name}'")
        parent = _resolve_preset_entry(parent_name, raw_map, visiting)
        for k, v in parent.items():
            if k == "cacheVariables":
                merged["cacheVariables"].update(v)
            elif k not in ("name", "hidden", "inherits"):
                merged[k] = v

    for k, v in entry.items():
        if k == "cacheVariables":
            merged["cacheVariables"].update(v)
        else:
            merged[k] = v

    visiting.remove(name)
    return merged


def discover_presets() -> list[PresetInfo]:
    presets_path = ROOT_DIR / "CMakePresets.json"
    if not presets_path.exists():
        return []
    data = json.loads(presets_path.read_text(encoding="utf-8"))
    entries = data.get("configurePresets", [])
    raw_map = {e["name"]: e for e in entries if e.get("name")}
    result: list[PresetInfo] = []
    for raw_entry in entries:
        if raw_entry.get("hidden", False):
            continue
        name = raw_entry.get("name", "")
        if not name:
            continue
        entry = _resolve_preset_entry(name, raw_map, set())
        raw_bin = entry.get("binaryDir", f"${{sourceDir}}/build/{name}")
        binary_dir = Path(_expand_preset_vars(raw_bin, name))
        cache = entry.get("cacheVariables", {})
        raw_tc = cache.get("CMAKE_TOOLCHAIN_FILE")
        target_name = str(cache.get("KEEL_TARGET", "")).strip() or _default_target_name()
        mem_slot = str(cache.get("KEEL_MEMORY_SLOT", "")).strip() or _target_default_var(
            target_name, "KEEL_TARGET_DEFAULT_SLOT", "standalone"
        )
        osal_backend = str(cache.get("KEEL_OSAL_BACKEND", "")).strip() or _target_default_var(
            target_name, "KEEL_TARGET_DEFAULT_OSAL", "baremetal"
        )
        diag_backend = str(cache.get("KEEL_DIAG_BACKEND", "")).strip() or _target_default_var(
            target_name, "KEEL_TARGET_DEFAULT_DIAG", "uart"
        )
        result.append(
            PresetInfo(
                name=name,
                binary_dir=binary_dir,
                board=str(cache.get("BOARD", "host_sim")),
                board_rev=str(cache.get("BOARD_REV", "1_0")),
                target=target_name,
                memory_slot=mem_slot,
                osal_backend=osal_backend,
                diag_backend=diag_backend,
                sanitizer=str(cache.get("KEEL_SANITIZER", "none")),
                toolchain_file=(
                    Path(_expand_preset_vars(str(raw_tc), name)) if raw_tc else None
                ),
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


def _gitmodule_paths() -> set[str]:
    gm_path = ROOT_DIR / ".gitmodules"
    if not gm_path.exists():
        return set()
    text = gm_path.read_text(encoding="utf-8", errors="replace")
    return {m.group(1).strip() for m in GITMODULE_PATH_RE.finditer(text)}


def _is_submodule_initialized(rel_path: str) -> bool:
    sub_dir = ROOT_DIR / rel_path
    return sub_dir.is_dir() and any(sub_dir.iterdir())


def _board_required_submodules(board: str, known_submodules: set[str]) -> list[str]:
    board_cmake = ROOT_DIR / "bsp" / "boards" / board / "board.cmake"
    if not board_cmake.exists() or not known_submodules:
        return []
    texts = [board_cmake.read_text(encoding="utf-8", errors="replace")]
    for m in MCU_CMAKE_REF_RE.finditer(texts[0]):
        mcu_cmake = ROOT_DIR / m.group(0)
        if mcu_cmake.exists():
            texts.append(mcu_cmake.read_text(encoding="utf-8", errors="replace"))
    found: set[str] = set()
    for text in texts:
        for m in THIRD_PARTY_REF_RE.finditer(text):
            ref = m.group(0)
            if ref in known_submodules:
                found.add(ref)
    return sorted(found)


def preset_skip_reason(preset: PresetInfo) -> str | None:
    if not (ROOT_DIR / "targets" / preset.target / "target.cmake").exists():
        return f"target '{preset.target}' not present"
    if not (ROOT_DIR / "bsp" / "boards" / preset.board / "board.cmake").exists():
        return f"board '{preset.board}' not present"
    known_submodules = _gitmodule_paths()
    if preset.osal_backend == "freertos":
        if not (ROOT_DIR / "bsp" / "rtos" / "freertos").exists():
            return "bsp/rtos/freertos not present"
        if not _is_submodule_initialized("third_party/freertos_kernel"):
            return "third_party/freertos_kernel not initialized"
    if preset.diag_backend in ("rtt", "both"):
        if not _is_submodule_initialized("third_party/segger_rtt"):
            return "third_party/segger_rtt not initialized"
    for submod in _board_required_submodules(preset.board, known_submodules):
        if not _is_submodule_initialized(submod):
            return f"{submod} not initialized"
    if preset.toolchain_file is not None:
        prog = _required_toolchain_program(preset.toolchain_file)
        if prog and not shutil.which(prog):
            return f"cross-compiler '{prog}' not found in PATH"
    return None


VALID_SCOPES = ("all", "keel", "product")


def is_demo_preset(preset: PresetInfo) -> bool:
    """Return True if a preset exercises keel's built-in demo_* reference exemplars."""
    return (
        preset.target.startswith("demo_")
        or preset.board.startswith("demo_")
        or preset.name.startswith("demo_")
        or "_demo" in preset.name
    )


def preset_in_scope(preset: PresetInfo, scope: str) -> bool:
    if scope == "all":
        return True
    is_demo = is_demo_preset(preset)
    if scope == "keel":
        return is_demo
    if scope == "product":
        return not is_demo
    raise ValueError(f"Unsupported scope '{scope}'. Expected one of {VALID_SCOPES}")


def filter_presets_by_scope(presets: list[PresetInfo], scope: str) -> list[PresetInfo]:
    return [p for p in presets if preset_in_scope(p, scope)]


def find_primary_host_preset(
    presets: list[PresetInfo], scope: str = "all"
) -> PresetInfo | None:
    scoped = filter_presets_by_scope(presets, scope)
    eligible_host = [
        p
        for p in scoped
        if p.board == "host_sim"
        and p.sanitizer == "none"
        and preset_skip_reason(p) is None
    ]
    preferred_names = ("host_sim", "host_sim_app", "host_sim_demo")
    for preferred in preferred_names:
        for p in eligible_host:
            if p.name == preferred:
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


def _strip_comments(text: str) -> str:
    def _repl(match: re.Match[str]) -> str:
        tok = match.group(0)
        if tok.startswith('"'):
            return tok
        if tok.startswith("/*"):
            return "\n" * tok.count("\n")
        return ""

    return COMMENT_OR_STR_RE.sub(_repl, text)


def _is_include_allowed(
    top_layer: str,
    rel_posix: str,
    inc_norm: str,
    delim: str,
    has_freertos: bool,
    target_policies: dict[str, TargetPolicy] | None = None,
) -> bool:
    if inc_norm.startswith("../") or inc_norm.startswith("/"):
        return False
    if delim == "<" and inc_norm in C17_STD_HEADERS:
        return True
    # Strict demo_* isolation: non-demo files may NEVER include any demo_* header.
    if not _is_demo_path(rel_posix) and _is_demo_include(inc_norm):
        return False
    if inc_norm == "core/keel_osal_port.h":
        return rel_posix == "core/osal.c"
    if top_layer == "core":
        return inc_norm.startswith("core/") or inc_norm in CORE_GENERATED_HEADERS
    if top_layer == "drivers":
        return inc_norm.startswith(("core/", "drivers/"))
    if top_layer == "middleware":
        if inc_norm.startswith(("core/", "drivers/", "middleware/")):
            return True
        if inc_norm in PORTABLE_MIDDLEWARE_HEADERS:
            return True
        return (
            has_freertos
            and rel_posix.startswith("middleware/rtos/")
            and inc_norm in FREERTOS_NATIVE_HEADERS
        )
    if top_layer == "bsp_keel_contract":
        # Base keel_* BSP contracts must stay pure infrastructure (core/ + bsp/keel_*.h only).
        return inc_norm.startswith("core/") or KEEL_BSP_HEADER_RE.match(inc_norm) is not None
    if top_layer == "bsp_product_contract":
        return (
            inc_norm.startswith(("core/", "drivers/"))
            or KEEL_BSP_HEADER_RE.match(inc_norm) is not None
            or PRODUCT_BSP_HEADER_RE.match(inc_norm) is not None
        )
    if top_layer == "bsp_demo_contract":
        return (
            inc_norm.startswith(("core/", "drivers/"))
            or KEEL_BSP_HEADER_RE.match(inc_norm) is not None
            or DEMO_BSP_HEADER_RE.match(inc_norm) is not None
        )
    if top_layer == "targets":
        parts = rel_posix.split("/")
        if len(parts) < 3:
            return False
        tname = parts[1]
        is_demo_target = tname.startswith("demo_")
        policy = (
            target_policies.get(tname, TargetPolicy())
            if target_policies is not None
            else TargetPolicy()
        )
        if inc_norm.startswith("core/") or inc_norm.startswith(f"targets/{tname}/"):
            return True
        if KEEL_BSP_HEADER_RE.match(inc_norm) is not None:
            return True
        if is_demo_target and DEMO_BSP_HEADER_RE.match(inc_norm) is not None:
            return True
        if not is_demo_target and PRODUCT_BSP_HEADER_RE.match(inc_norm) is not None:
            return True
        if inc_norm.startswith("drivers/"):
            return policy.use_drivers
        if inc_norm.startswith("middleware/"):
            return policy.use_middleware
        return has_freertos and policy.allow_freertos and inc_norm in FREERTOS_NATIVE_HEADERS
    return False


def check_arch_boundaries() -> int:
    """Strict source-level whitelist DAG check across isolated layers, targets, demo_*, and bsp."""
    violations: list[str] = []
    has_freertos = (ROOT_DIR / "bsp" / "rtos" / "freertos").exists()
    target_policies: dict[str, TargetPolicy] = {}
    targets_root = ROOT_DIR / "targets"
    if targets_root.exists():
        for entry in sorted(targets_root.iterdir()):
            if entry.is_dir():
                target_policies[entry.name] = _parse_target_policy(entry.name)

    files = iter_self_files(ARCH_ISOLATED_DIRS, C_EXTENSIONS)

    for path in files:
        rel = path.relative_to(ROOT_DIR)
        rel_posix = rel.as_posix()
        top_layer = rel.parts[0]
        clean_text = _strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        for match in INCLUDE_RE.finditer(clean_text):
            delim, raw_inc = match.group(1), match.group(2)
            inc_norm = posixpath.normpath(raw_inc)
            if not _is_include_allowed(
                top_layer, rel_posix, inc_norm, delim, has_freertos, target_policies
            ):
                violations.append(
                    f"{rel}: include '{raw_inc}' not permitted by {top_layer}/ whitelist"
                )

    bsp_contract_files = sorted(
        p
        for p in (ROOT_DIR / "bsp").iterdir()
        if p.is_file() and p.suffix in C_EXTENSIONS
    )
    for path in bsp_contract_files:
        rel = path.relative_to(ROOT_DIR)
        rel_posix = rel.as_posix()
        if path.name.startswith("keel_"):
            contract_kind = "bsp_keel_contract"
        elif path.name.startswith("demo_"):
            contract_kind = "bsp_demo_contract"
        else:
            contract_kind = "bsp_product_contract"
        clean_text = _strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        for match in INCLUDE_RE.finditer(clean_text):
            delim, raw_inc = match.group(1), match.group(2)
            inc_norm = posixpath.normpath(raw_inc)
            if not _is_include_allowed(
                contract_kind, rel_posix, inc_norm, delim, has_freertos, target_policies
            ):
                violations.append(
                    f"{rel}: include '{raw_inc}' not permitted in hardware-free {contract_kind}"
                )

    mcu_files = iter_self_files(("bsp/mcu",), C_EXTENSIONS)
    for path in mcu_files:
        rel = path.relative_to(ROOT_DIR)
        rel_posix = rel.as_posix()
        clean_text = _strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        for match in INCLUDE_RE.finditer(clean_text):
            inc_norm = posixpath.normpath(match.group(2))
            if not _is_demo_path(rel_posix) and _is_demo_include(inc_norm):
                violations.append(
                    f"{rel}: non-demo bsp/mcu/ must not include demo header '{match.group(2)}'"
                )
            if inc_norm.startswith("bsp/boards/") or inc_norm == "board_rev_cfg.h":
                violations.append(
                    f"{rel}: bsp/mcu/ must not depend on board header '{match.group(2)}'"
                )
            if inc_norm.startswith("targets/"):
                violations.append(
                    f"{rel}: bsp/mcu/ must not depend on target header '{match.group(2)}'"
                )

    board_files = iter_self_files(("bsp/boards",), C_EXTENSIONS)
    for path in board_files:
        rel = path.relative_to(ROOT_DIR)
        rel_posix = rel.as_posix()
        board_name = rel.parts[2] if len(rel.parts) >= 3 else ""
        clean_text = _strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        for match in INCLUDE_RE.finditer(clean_text):
            inc_norm = posixpath.normpath(match.group(2))
            if not _is_demo_path(rel_posix) and _is_demo_include(inc_norm):
                violations.append(
                    f"{rel}: non-demo board file must not include demo header '{match.group(2)}'"
                )
            if inc_norm.startswith("targets/"):
                violations.append(
                    f"{rel}: bsp/boards/ must not depend on target header '{match.group(2)}' (use core/entry.h)"
                )
            if inc_norm.startswith("bsp/boards/"):
                inc_parts = inc_norm.split("/")
                if len(inc_parts) < 3 or inc_parts[2] != board_name:
                    violations.append(
                        f"{rel}: bsp/boards/{board_name}/ must not include sibling board header '{match.group(2)}'"
                    )

    rtos_files = iter_self_files(("bsp/rtos",), C_EXTENSIONS)
    for path in rtos_files:
        rel = path.relative_to(ROOT_DIR)
        rel_posix = rel.as_posix()
        clean_text = _strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        for match in INCLUDE_RE.finditer(clean_text):
            inc_norm = posixpath.normpath(match.group(2))
            if not _is_demo_path(rel_posix) and _is_demo_include(inc_norm):
                violations.append(
                    f"{rel}: non-demo bsp/rtos/ must not include demo header '{match.group(2)}'"
                )
            if inc_norm.startswith("bsp/boards/") or inc_norm == "board_rev_cfg.h":
                violations.append(
                    f"{rel}: bsp/rtos/ must not depend on board header '{match.group(2)}'"
                )
            if inc_norm.startswith("bsp/mcu/"):
                violations.append(
                    f"{rel}: bsp/rtos/ must not depend on MCU header '{match.group(2)}'"
                )
            if inc_norm.startswith("targets/"):
                violations.append(
                    f"{rel}: bsp/rtos/ must not depend on target header '{match.group(2)}'"
                )

    test_files = iter_self_files(("tests",), {".c", ".h", ".cpp"})
    for path in test_files:
        rel = path.relative_to(ROOT_DIR)
        rel_posix = rel.as_posix()
        if _is_demo_path(rel_posix):
            continue
        clean_text = _strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        for match in INCLUDE_RE.finditer(clean_text):
            inc_norm = posixpath.normpath(match.group(2))
            if _is_demo_include(inc_norm):
                violations.append(
                    f"{rel}: core/non-demo test must not include demo header '{match.group(2)}'"
                )

    if violations:
        print("[arch-boundary] FAILED:", file=sys.stderr)
        for v in violations:
            print(f"  {v}", file=sys.stderr)
        return 1

    total_checked = (
        len(files)
        + len(bsp_contract_files)
        + len(mcu_files)
        + len(board_files)
        + len(rtos_files)
        + len(test_files)
    )
    print(f"[arch-boundary] OK ({total_checked} files checked)")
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


_CROSS_TIDY_EXTRA_ARGS: dict[str, list[str]] = {}


def _get_cross_tidy_extra_args(compiler_prog: str) -> list[str]:
    if compiler_prog in _CROSS_TIDY_EXTRA_ARGS:
        return _CROSS_TIDY_EXTRA_ARGS[compiler_prog]

    args: list[str] = []
    compiler = shutil.which(compiler_prog)
    if compiler:
        triple_res = subprocess.run(
            [compiler, "-dumpmachine"],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
        )
        triple = triple_res.stdout.strip()
        if triple.startswith("riscv-"):
            # Clang requires explicit XLEN (riscv32-*/riscv64-*) instead of generic riscv-*.
            triple = "riscv32-" + triple[len("riscv-") :]
        if triple.startswith(("arm", "thumb", "riscv")):
            args.append(f"--extra-arg=--target={triple}")

        res = subprocess.run(
            [compiler, "-E", "-x", "c", "-v", "/dev/null"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            text=True,
        )
        in_inc = False
        for line in res.stderr.splitlines():
            if "#include <...> search starts here:" in line:
                in_inc = True
                continue
            if in_inc:
                if line.startswith("End of search list."):
                    break
                inc = Path(line.strip()).resolve()
                # Skip GCC internal headers (/lib/gcc/...) so Clang uses its own builtins.
                if inc.exists() and "/lib/gcc/" not in inc.as_posix():
                    args.append(f"--extra-arg=-isystem{inc}")
    elif "arm-none-eabi" in compiler_prog:
        args.append("--extra-arg=--target=arm-none-eabi")
    _CROSS_TIDY_EXTRA_ARGS[compiler_prog] = args
    return args


GCC_ONLY_TIDY_STRIP_FLAGS = ("-fanalyzer", "-Wno-analyzer-infinite-loop")


def _prepare_tidy_db_dir(build_dir: Path) -> Path:
    cc_db = build_dir / "compile_commands.json"
    text = cc_db.read_text(encoding="utf-8")
    if not any(flag in text for flag in GCC_ONLY_TIDY_STRIP_FLAGS):
        return build_dir
    entries = json.loads(text)
    for item in entries:
        if "command" in item and isinstance(item["command"], str):
            cmd = item["command"]
            for flag in GCC_ONLY_TIDY_STRIP_FLAGS:
                cmd = re.sub(rf"(?:^|\s){re.escape(flag)}(?=\s|$)", "", cmd)
            item["command"] = cmd
        if "arguments" in item and isinstance(item["arguments"], list):
            item["arguments"] = [
                a for a in item["arguments"] if a not in GCC_ONLY_TIDY_STRIP_FLAGS
            ]
    tidy_dir = build_dir / ".tidy_db"
    tidy_dir.mkdir(parents=True, exist_ok=True)
    (tidy_dir / "compile_commands.json").write_text(json.dumps(entries, indent=2), encoding="utf-8")
    return tidy_dir


def _tidy_one(
    clang_tidy: str,
    build_dir: Path,
    c_file: Path,
    werror: bool,
    extra_args: list[str],
) -> tuple[int, str, str]:
    cmd = [
        clang_tidy,
        "-p",
        str(build_dir),
        "--quiet",
        "--extra-arg=-Wno-unknown-warning-option",
    ]
    cmd.extend(extra_args)
    if werror:
        cmd.append("--warnings-as-errors=*")
    cmd.append(str(c_file))

    res = subprocess.run(
        cmd,
        cwd=ROOT_DIR,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    return res.returncode, res.stdout, res.stderr


def run_lint(
    build_dir: Path | None,
    werror: bool,
    strict: bool = False,
    preset_name: str | None = None,
    jobs: int = 0,
    scope: str = "all",
) -> int:
    arch_rc = check_arch_boundaries()
    if arch_rc != 0:
        return arch_rc

    clang_tidy = shutil.which("clang-tidy")
    if not clang_tidy:
        print("ERROR: clang-tidy not found in PATH", file=sys.stderr)
        return 1

    presets = discover_presets()
    selected: list[tuple[PresetInfo, Path]] = []

    if preset_name is not None:
        preset_map = {p.name: p for p in presets}
        if preset_name not in preset_map:
            avail = ", ".join(sorted(preset_map)) or "(none)"
            print(
                f"ERROR: unknown preset '{preset_name}'. Available: {avail}",
                file=sys.stderr,
            )
            return 1
        preset = preset_map[preset_name]
        reason = preset_skip_reason(preset)
        if reason is not None:
            print(f"[lint] ERROR: preset '{preset.name}' unavailable: {reason}", file=sys.stderr)
            return 1
        selected.append((preset, build_dir if build_dir is not None else preset.binary_dir))
    else:
        scoped_presets = [
            p for p in filter_presets_by_scope(presets, scope) if p.sanitizer == "none"
        ]
        if not scoped_presets:
            if strict:
                print(f"[lint] ERROR (strict): no presets matched scope='{scope}'", file=sys.stderr)
                return 1
            print(f"[lint] SKIP: no presets matched scope='{scope}'")
            return 0
        primary = find_primary_host_preset(presets, scope=scope)
        if primary is not None:
            ordered = [primary] + [p for p in scoped_presets if p.name != primary.name]
        else:
            ordered = scoped_presets
        for preset in ordered:
            reason = preset_skip_reason(preset)
            if reason is not None:
                if strict:
                    print(
                        f"[lint] ERROR (strict): {preset.name} skipped: {reason}",
                        file=sys.stderr,
                    )
                    return 1
                print(f"[lint] SKIP {preset.name}: {reason}")
                continue
            p_dir = (
                build_dir
                if (build_dir is not None and primary is not None and preset.name == primary.name)
                else preset.binary_dir
            )
            selected.append((preset, p_dir))

    self_prefixes = tuple(f"{d}/" for d in SELF_DIRS)
    seen_keys: set[tuple[str, str, str, str, str, str, Path]] = set()
    tasks: list[tuple[str, Path, Path, list[str]]] = []
    counts_by_preset: dict[str, int] = {}

    for preset, p_dir in selected:
        cc_db = ensure_compile_commands(p_dir, preset.name)
        if cc_db is None:
            return 1
        tidy_db_dir = _prepare_tidy_db_dir(p_dir)
        cross_compiler = (
            _required_toolchain_program(preset.toolchain_file)
            if preset.toolchain_file is not None
            else None
        )
        compiler_key = cross_compiler if cross_compiler is not None else "host"
        slot_mode = "standalone" if preset.memory_slot == "standalone" else "multi"
        extra_args = (
            _get_cross_tidy_extra_args(cross_compiler) if cross_compiler is not None else []
        )
        c_files = c_files_from_compile_db(cc_db, include_prefixes=self_prefixes)
        preset_count = 0
        for c_file in c_files:
            dedup_key = (
                compiler_key,
                preset.board,
                preset.target,
                preset.osal_backend,
                preset.diag_backend,
                slot_mode,
                c_file,
            )
            if dedup_key in seen_keys:
                continue
            seen_keys.add(dedup_key)
            tasks.append((preset.name, tidy_db_dir, c_file, extra_args))
            preset_count += 1
        if preset_count > 0:
            counts_by_preset[preset.name] = preset_count

    if not tasks:
        print("[lint:clang-tidy] OK (0 translation units)")
        return 0

    max_workers = jobs if jobs > 0 else max(1, os.cpu_count() or 1)
    max_workers = min(max_workers, len(tasks))
    failed = False

    with concurrent.futures.ThreadPoolExecutor(max_workers=max_workers) as pool:
        future_map = {
            pool.submit(_tidy_one, clang_tidy, p_dir, c_file, werror, extra_args): (
                p_name,
                c_file,
            )
            for p_name, p_dir, c_file, extra_args in tasks
        }
        for fut in concurrent.futures.as_completed(future_map):
            rc, out, err = fut.result()
            if out:
                sys.stdout.write(out)
            if err:
                sys.stderr.write(err)
            if rc != 0:
                failed = True

    if failed:
        return 1

    for preset, _ in selected:
        cnt = counts_by_preset.get(preset.name, 0)
        if cnt > 0:
            print(f"[lint:clang-tidy] OK ({cnt} translation units in {preset.name})")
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


def run_stack_report(build_dir: Path | None, preset_name: str | None, top_n: int) -> int:
    if preset_name is not None and build_dir is not None:
        print("ERROR: specify either --preset or --build-dir, not both", file=sys.stderr)
        return 1

    if preset_name is not None:
        presets = {p.name: p for p in discover_presets()}
        if preset_name not in presets:
            avail = ", ".join(sorted(presets)) or "(none)"
            print(
                f"ERROR: unknown preset '{preset_name}'. Available: {avail}",
                file=sys.stderr,
            )
            return 1
        build_dir = presets[preset_name].binary_dir

    search_root = build_dir if build_dir is not None else (ROOT_DIR / "build")
    if not search_root.exists():
        print(f"ERROR: build directory not found: {search_root}", file=sys.stderr)
        return 1

    su_files = sorted(search_root.rglob("*.su"))
    if not su_files:
        print(f"No .su stack-usage files found under {search_root}. Build a GCC preset first.")
        return 0

    grouped: dict[str, list[tuple[int, str, str]]] = {}
    for su_path in su_files:
        rel_parts = su_path.relative_to(search_root).parts
        group_label = (
            rel_parts[0] if build_dir is None and len(rel_parts) > 1 else search_root.name
        )
        bucket = grouped.setdefault(group_label, [])
        for line in su_path.read_text(encoding="utf-8", errors="replace").splitlines():
            m = SU_LINE_RE.match(line.strip())
            if not m:
                continue
            src, lineno, _col, func, size_s, kind = m.groups()
            bucket.append((int(size_s), kind, f"{Path(src).name}:{lineno} {func}"))

    limit = max(1, top_n)
    for group_label in sorted(grouped):
        records = grouped[group_label]
        records.sort(key=lambda r: (-r[0], r[2]))
        print(
            f"[stack] {group_label}: Top {min(limit, len(records))} of {len(records)} functions:"
        )
        for size, kind, loc in records[:limit]:
            print(f"  {size:5d} B  [{kind:<15}]  {loc}")
    return 0


LD_ASSIGN_RE = re.compile(r"^\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(0x[0-9a-fA-F]+|\d+)\s*;")
LD_FLASH_ORIGIN_RE = re.compile(r"FLASH\s*\([^)]*\)\s*:\s*ORIGIN\s*=\s*(0x[0-9a-fA-F]+|\d+)")
READELF_SEC_RE = re.compile(
    r"^\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+([0-9a-fA-F]+)"
)
NM_SYM_RE = re.compile(r"^\s*(?:[0-9a-fA-F]+)?\s+([A-Za-z\?])\s+(\S+)\s*$")
OBJDUMP_FUNC_RE = re.compile(r"^[0-9a-fA-F]+\s+<([^>]+)>:")
OBJDUMP_CALL_RE = re.compile(r"\b(?:bl|blx|b|b\.w|b\.n)\s+[0-9a-fA-F]+\s+<([^+>]+)>")

HARDFAULT_MSP_HEADROOM_BYTES = 256
HARDFAULT_MAX_CHAIN_BYTES = 192
EMBEDDED_TASK_STACK_BUDGET_BYTES = 768
EMBEDDED_TASK_CONTEXT_RESERVE_BYTES = 128

FORBIDDEN_HEAP_SYMBOLS = frozenset(
    {"malloc", "calloc", "realloc", "free", "_malloc_r", "_calloc_r", "_realloc_r", "_free_r"}
)


def parse_memory_regions_ld(text: str) -> dict[str, int]:
    values: dict[str, int] = {}
    for line in text.splitlines():
        m = LD_ASSIGN_RE.match(line)
        if m:
            values[m.group(1)] = int(m.group(2), 0)
    m_flash = LD_FLASH_ORIGIN_RE.search(text)
    if m_flash:
        values["FLASH_ORIGIN"] = int(m_flash.group(1), 0)
    return values


def parse_readelf_sections(text: str) -> dict[str, tuple[int, int]]:
    sections: dict[str, tuple[int, int]] = {}
    for line in text.splitlines():
        m = READELF_SEC_RE.match(line)
        if m:
            sections[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))
    return sections


def parse_nm_symbols(text: str) -> dict[str, str]:
    symbols: dict[str, str] = {}
    for line in text.splitlines():
        m = NM_SYM_RE.match(line)
        if m:
            sym_type, sym_name = m.group(1), m.group(2)
            # Prefer strong global definition if multiple entries exist.
            if sym_name not in symbols or sym_type == "T":
                symbols[sym_name] = sym_type
    return symbols


def parse_objdump_call_graph(text: str) -> dict[str, set[str]]:
    graph: dict[str, set[str]] = {}
    current_func: str | None = None
    for line in text.splitlines():
        m_fn = OBJDUMP_FUNC_RE.match(line)
        if m_fn:
            current_func = m_fn.group(1)
            graph.setdefault(current_func, set())
            continue
        if current_func is not None:
            m_call = OBJDUMP_CALL_RE.search(line)
            if m_call:
                callee = m_call.group(1)
                if callee != current_func:
                    graph[current_func].add(callee)
    return graph


def _normalize_su_func_name(func_name: str) -> str:
    return re.sub(r"\.(?:constprop|isra|part)(?:\.\d+)?$", "", func_name)


def compute_call_graph_max_stack(
    root: str,
    frame_sizes: dict[str, int],
    call_graph: dict[str, set[str]],
) -> int:
    memo: dict[str, int] = {}

    def _dfs(fn: str, visiting: set[str]) -> int:
        if fn in memo:
            return memo[fn]
        if fn in visiting:
            return 0
        visiting.add(fn)
        own = frame_sizes.get(fn, frame_sizes.get(_normalize_su_func_name(fn), 0))
        max_child = 0
        for callee in call_graph.get(fn, ()):
            child_cost = _dfs(callee, visiting)
            if child_cost > max_child:
                max_child = child_cost
        visiting.remove(fn)
        total = own + max_child
        memo[fn] = total
        return total

    return _dfs(root, set())


def _collect_su_records(build_dir: Path) -> list[tuple[str, int, str, str]]:
    records: list[tuple[str, int, str, str]] = []
    for su_path in sorted(build_dir.rglob("*.su")):
        for line in su_path.read_text(encoding="utf-8", errors="replace").splitlines():
            m = SU_LINE_RE.match(line.strip())
            if not m:
                continue
            src, lineno, _col, func, size_s, kind = m.groups()
            records.append((func, int(size_s), kind, f"{Path(src).name}:{lineno} {func}"))
    return records


def _tool_prefix_from_compiler(compiler_prog: str) -> str:
    for suffix in ("gcc", "clang"):
        if compiler_prog.endswith(suffix):
            return compiler_prog[: -len(suffix)]
    return ""


def verify_embedded_artifacts(preset: PresetInfo) -> int:
    if preset.toolchain_file is None:
        return 0
    compiler = _required_toolchain_program(preset.toolchain_file)
    if compiler is None:
        return 0
    prefix = _tool_prefix_from_compiler(compiler)
    readelf = shutil.which(f"{prefix}readelf") or shutil.which("readelf")
    nm_tool = shutil.which(f"{prefix}nm") or shutil.which("nm")
    objdump = shutil.which(f"{prefix}objdump") or shutil.which("objdump")
    if not readelf or not nm_tool or not objdump:
        print(
            f"[verify-elf] ERROR: binutils ({prefix}readelf/nm/objdump) not found",
            file=sys.stderr,
        )
        return 1

    elf_path = preset.binary_dir / f"{preset.board}_rev{preset.board_rev}_{preset.target}.elf"
    ld_path = preset.binary_dir / "generated" / "keel_memory_regions.ld"
    if not elf_path.exists() or not ld_path.exists():
        print(
            f"[verify-elf] ERROR: missing ELF or memory_regions.ld for {preset.name}",
            file=sys.stderr,
        )
        return 1

    ld_vals = parse_memory_regions_ld(ld_path.read_text(encoding="utf-8", errors="replace"))
    sec_out = subprocess.check_output([readelf, "-S", "-W", str(elf_path)], text=True)
    sections = parse_readelf_sections(sec_out)
    nm_out = subprocess.check_output([nm_tool, "-n", str(elf_path)], text=True)
    symbols = parse_nm_symbols(nm_out)

    errors: list[str] = []

    # 1. Fixed-offset .fw_info and top-of-SRAM retained section invariants
    if "FLASH_ORIGIN" in ld_vals and "_keel_fw_info_offset" in ld_vals:
        expected_fw_addr = ld_vals["FLASH_ORIGIN"] + ld_vals["_keel_fw_info_offset"]
        fw_sec = sections.get(".fw_info")
        if fw_sec is None:
            errors.append("missing .fw_info section")
        else:
            fw_addr, fw_size = fw_sec
            if fw_addr != expected_fw_addr:
                errors.append(
                    f".fw_info VMA 0x{fw_addr:08x} != expected 0x{expected_fw_addr:08x}"
                )
            if fw_size < 128:
                errors.append(f".fw_info size {fw_size} B < 128 B")

    fault_sec = sections.get(".ram_fault")
    if fault_sec is None:
        errors.append("missing .ram_fault section")
    else:
        fault_addr, fault_size = fault_sec
        exp_fault_addr = ld_vals.get("_keel_fault_ram_origin", fault_addr)
        exp_fault_size = ld_vals.get("_keel_fault_ram_size", 64)
        if fault_addr != exp_fault_addr or (fault_addr % 32) != 0:
            errors.append(
                f".ram_fault VMA 0x{fault_addr:08x} invalid (expected 0x{exp_fault_addr:08x}, 32B aligned)"
            )
        if fault_size == 0 or fault_size > exp_fault_size:
            errors.append(f".ram_fault size {fault_size} B out of bounds (max {exp_fault_size} B)")

    handoff_cfg_size = ld_vals.get("_keel_handoff_ram_size", 0)
    if handoff_cfg_size > 0:
        handoff_sec = sections.get(".ram_handoff")
        if handoff_sec is None:
            errors.append("missing .ram_handoff section in multi-firmware build")
        else:
            h_addr, h_size = handoff_sec
            exp_h_addr = ld_vals.get("_keel_handoff_ram_origin", h_addr)
            if h_addr != exp_h_addr or (h_addr % 32) != 0:
                errors.append(
                    f".ram_handoff VMA 0x{h_addr:08x} invalid (expected 0x{exp_h_addr:08x}, 32B aligned)"
                )
            if h_size == 0 or h_size > handoff_cfg_size:
                errors.append(
                    f".ram_handoff size {h_size} B out of bounds (max {handoff_cfg_size} B)"
                )

    # 2. Link-time symbol, weak-override, LOG_LEVEL=NONE, and zero-heap invariants
    is_arm_cortex_m = compiler.startswith("arm-") or ("cortex_m_hardfault_save" in symbols)
    if is_arm_cortex_m:
        for req_isr in ("HardFault_Handler", "SysTick_Handler"):
            if symbols.get(req_isr) != "T":
                errors.append(
                    f"{req_isr} must be strong 'T' symbol (got {symbols.get(req_isr)!r})"
                )
        if preset.osal_backend == "freertos":
            for rtos_isr in ("SVC_Handler", "PendSV_Handler"):
                if symbols.get(rtos_isr) != "T":
                    errors.append(
                        f"{rtos_isr} must be strong 'T' in FreeRTOS build "
                        f"(got {symbols.get(rtos_isr)!r})"
                    )
    if preset.memory_slot != "standalone":
        for boot_sym in ("keel_boot_handoff_read", "keel_boot_slot_inspect"):
            if boot_sym in symbols and symbols[boot_sym] != "T":
                errors.append(
                    f"{boot_sym} unexpectedly weak ({symbols[boot_sym]}) in multi-firmware build"
                )

    target_log_level = _target_default_var(preset.target, "KEEL_TARGET_LOG_LEVEL", "").upper()
    if target_log_level == "NONE":
        if "keel_log_printf" in symbols:
            errors.append("keel_log_printf leaked into ELF despite KEEL_TARGET_LOG_LEVEL=NONE")

    linked_heap = sorted(FORBIDDEN_HEAP_SYMBOLS.intersection(symbols))
    if linked_heap:
        errors.append(f"forbidden dynamic heap symbols linked: {', '.join(linked_heap)}")

    # 3. Single-function .su gate + static call-graph worst-case stack gate
    su_records = _collect_su_records(preset.binary_dir)
    if not su_records:
        errors.append("no .su stack-usage files found")
    else:
        limit_str = _target_default_var(preset.target, "KEEL_TARGET_STACK_LIMIT", "320")
        single_limit = int(limit_str, 0)
        frame_sizes: dict[str, int] = {}
        for func, size, kind, loc in su_records:
            if "dynamic" in kind:
                errors.append(f"unbounded dynamic stack frame in {loc} ({kind})")
            if size > single_limit:
                errors.append(f"stack frame {size} B > {single_limit} B limit in {loc}")
            norm = _normalize_su_func_name(func)
            frame_sizes[func] = max(frame_sizes.get(func, 0), size)
            frame_sizes[norm] = max(frame_sizes.get(norm, 0), size)

        disasm = subprocess.check_output([objdump, "-d", str(elf_path)], text=True)
        call_graph = parse_objdump_call_graph(disasm)

        if "cortex_m_hardfault_save" in call_graph:
            hf_stack = compute_call_graph_max_stack(
                "cortex_m_hardfault_save", frame_sizes, call_graph
            )
            if hf_stack > HARDFAULT_MAX_CHAIN_BYTES:
                errors.append(
                    f"cortex_m_hardfault_save call-chain stack {hf_stack} B > "
                    f"{HARDFAULT_MAX_CHAIN_BYTES} B (MSP headroom={HARDFAULT_MSP_HEADROOM_BYTES} B)"
                )

        if preset.osal_backend == "freertos":
            # Account for indirect log sink callback when keel_log_printf is reachable from a task.
            max_sink_chain = 0
            for fn in call_graph:
                if fn.endswith("_sink"):
                    max_sink_chain = max(
                        max_sink_chain,
                        compute_call_graph_max_stack(fn, frame_sizes, call_graph),
                    )
            if "keel_log_printf" in call_graph and max_sink_chain > 0:
                frame_sizes["keel_log_printf"] = (
                    frame_sizes.get("keel_log_printf", 0) + max_sink_chain
                )

            task_budget_str = _target_default_var(
                preset.target,
                "KEEL_TARGET_TASK_STACK_LIMIT",
                str(EMBEDDED_TASK_STACK_BUDGET_BYTES),
            )
            task_budget = int(task_budget_str, 0)
            max_task_stack = max(0, task_budget - EMBEDDED_TASK_CONTEXT_RESERVE_BYTES)
            for fn in sorted(call_graph):
                if fn.endswith("_task_fn"):
                    task_stack = compute_call_graph_max_stack(fn, frame_sizes, call_graph)
                    if task_stack > max_task_stack:
                        errors.append(
                            f"FreeRTOS task {fn} call-chain stack {task_stack} B > "
                            f"{max_task_stack} B (budget={task_budget} B)"
                        )

    if errors:
        print(f"[verify-elf] FAILED ({preset.name}):", file=sys.stderr)
        for e in errors:
            print(f"  - {e}", file=sys.stderr)
        return 1

    print(
        f"[verify-elf] OK ({preset.name}: .fw_info, retained RAM, strong ISRs, "
        f"no-heap, {len(su_records)} .su & call-graph stack checks)"
    )
    return 0


def verify_noheap_link_rejection(strict: bool = False) -> int:
    """Negative test: verify keel_newlib_noheap rejects direct malloc() at link time."""
    arm_gcc = shutil.which("arm-none-eabi-gcc")
    if not arm_gcc:
        if strict:
            print("[noheap-neg] ERROR (strict): arm-none-eabi-gcc not found", file=sys.stderr)
            return 1
        print("[noheap-neg] SKIP: arm-none-eabi-gcc not found")
        return 0

    with tempfile.TemporaryDirectory(prefix="keel_noheap_") as tmp:
        tmp_dir = Path(tmp)
        probe_c = tmp_dir / "probe_malloc.c"
        probe_c.write_text(
            "#include <stdlib.h>\n"
            "#include \"bsp/keel_bsp.h\"\n"
            "KEEL_NORETURN void keel_bsp_fatal(keel_err_t err) { (void)err; for (;;) {} }\n"
            "int main(void) { void *p = malloc(16u); return (p != NULL) ? 0 : 1; }\n",
            encoding="utf-8",
        )
        out_elf = tmp_dir / "probe.elf"
        cmd = [
            arm_gcc,
            "-mcpu=cortex-m0plus",
            "-mthumb",
            "-std=c17",
            "--specs=nano.specs",
            f"-I{ROOT_DIR}",
            "-Wl,--wrap=malloc",
            "-Wl,--wrap=calloc",
            "-Wl,--wrap=realloc",
            "-Wl,--wrap=free",
            str(probe_c),
            str(ROOT_DIR / "bsp" / "mcu" / "common" / "newlib_noheap_syscalls.c"),
            "-o",
            str(out_elf),
        ]
        res = subprocess.run(
            cmd, cwd=ROOT_DIR, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
        )
        if res.returncode == 0 or "__wrap_malloc" not in res.stderr:
            print(
                "[noheap-neg] FAILED: expected link failure referencing __wrap_malloc",
                file=sys.stderr,
            )
            if res.stderr:
                sys.stderr.write(res.stderr)
            return 1

    print("[noheap-neg] OK (direct malloc() rejected at link time via --wrap=malloc)")
    return 0


def verify_cortex_m_variants(strict: bool = False) -> int:
    """Compile-check Cortex-M3+/M7/Cache/MPU/DWT branches in bsp/mcu/common/."""
    arm_gcc = shutil.which("arm-none-eabi-gcc")
    if not arm_gcc:
        if strict:
            print("[cm7-check] ERROR (strict): arm-none-eabi-gcc not found", file=sys.stderr)
            return 1
        print("[cm7-check] SKIP: arm-none-eabi-gcc not found")
        return 0

    mock_cmsis = """\
#ifndef MOCK_CMSIS_CM7_H
#define MOCK_CMSIS_CM7_H
#include <stdint.h>
#define __CORTEX_M       7U
#define __MPU_PRESENT    1U
#define __DCACHE_PRESENT 1U
#define __ICACHE_PRESENT 1U
#define __VTOR_PRESENT   1U
#define SysTick_CTRL_ENABLE_Msk    (1UL << 0U)
#define SysTick_CTRL_COUNTFLAG_Msk (1UL << 16U)
#define SCB_ICSR_PENDSTCLR_Msk     (1UL << 25U)
#define SCB_ICSR_PENDSVCLR_Msk     (1UL << 27U)
#define SCnSCB_ICTR_INTLINESNUM_Msk 0xFUL
#define CoreDebug_DEMCR_TRCENA_Msk (1UL << 24U)
#define DWT_CTRL_CYCCNTENA_Msk     (1UL << 0U)
typedef struct { volatile uint32_t CTRL; volatile uint32_t LOAD; volatile uint32_t VAL; } mock_systick_t;
typedef struct {
    volatile uint32_t ICSR; volatile uint32_t VTOR; volatile uint32_t CFSR;
    volatile uint32_t HFSR; volatile uint32_t MMFAR; volatile uint32_t BFAR;
} mock_scb_t;
typedef struct { volatile uint32_t ICTR; } mock_scnscb_t;
typedef struct { volatile uint32_t ICER[16]; volatile uint32_t ICPR[16]; } mock_nvic_t;
typedef struct { volatile uint32_t CTRL; } mock_mpu_t;
typedef struct { volatile uint32_t DEMCR; } mock_coredebug_t;
typedef struct { volatile uint32_t CTRL; volatile uint32_t CYCCNT; volatile uint32_t LAR; } mock_dwt_t;
extern mock_systick_t g_mock_systick;
extern mock_scb_t g_mock_scb;
extern mock_scnscb_t g_mock_scnscb;
extern mock_nvic_t g_mock_nvic;
extern mock_mpu_t g_mock_mpu;
extern mock_coredebug_t g_mock_coredebug;
extern mock_dwt_t g_mock_dwt;
#define SysTick   (&g_mock_systick)
#define SCB       (&g_mock_scb)
#define SCnSCB    (&g_mock_scnscb)
#define NVIC      (&g_mock_nvic)
#define MPU       (&g_mock_mpu)
#define CoreDebug (&g_mock_coredebug)
#define DWT       (&g_mock_dwt)
static inline uint32_t __get_PRIMASK(void) { return 0u; }
static inline void __set_PRIMASK(uint32_t v) { (void)v; }
static inline void __disable_irq(void) {}
static inline void __set_BASEPRI(uint32_t v) { (void)v; }
static inline void __set_FAULTMASK(uint32_t v) { (void)v; }
static inline void __set_CONTROL(uint32_t v) { (void)v; }
static inline uint32_t __get_MSP(void) { return 0x20001000u; }
static inline void __DSB(void) {}
static inline void __ISB(void) {}
static inline void __WFI(void) {}
static inline uint32_t SysTick_Config(uint32_t ticks) { return (ticks == 0u) ? 1u : 0u; }
static inline void NVIC_SystemReset(void) { for (;;) {} }
static inline void SCB_CleanDCache_by_Addr(uint32_t *addr, int32_t dsize) { (void)addr; (void)dsize; }
static inline void SCB_CleanInvalidateDCache(void) {}
static inline void SCB_InvalidateICache(void) {}
#endif
"""

    mock_mem_map = """\
#ifndef KEEL_MEMORY_MAP_H
#define KEEL_MEMORY_MAP_H
#include <stdbool.h>
#define KEEL_MEM_ACTIVE_SLOT_ID 2u
#define KEEL_MEM_VTOR_ALIGN 0x100u
#define KEEL_MEM_FW_INFO_OFFSET 0x100u
#define KEEL_MEM_PHYS_RAM_ORIGIN 0x20000000u
#define KEEL_MEM_USABLE_RAM_SIZE 0x00010000u
#define KEEL_MEM_HANDOFF_RAM_SIZE 0x80u
#define KEEL_MEM_LOOKUP_EXEC_SLOT(id, org, sz, fwid, found) \\
    do { *(org) = 0x08004000u; *(sz) = 0x10000u; *(fwid) = 2u; *(found) = ((id) == 2u); } while (0)
#endif
"""

    dwt_probe = """\
#include "mock_cmsis_cm7.h"
#include "cortex_m_dwt.h"
uint32_t probe_dwt(uint32_t cpu_hz);
uint32_t probe_dwt(uint32_t cpu_hz)
{
    cortex_m_dwt_init();
    uint32_t start = cortex_m_dwt_cycles();
    return cortex_m_dwt_elapsed_us(start, cpu_hz);
}
"""

    with tempfile.TemporaryDirectory(prefix="keel_cm7_") as tmp:
        tmp_dir = Path(tmp)
        (tmp_dir / "mock_cmsis_cm7.h").write_text(mock_cmsis, encoding="utf-8")
        (tmp_dir / "keel_memory_map.h").write_text(mock_mem_map, encoding="utf-8")
        dwt_c = tmp_dir / "probe_dwt.c"
        dwt_c.write_text(dwt_probe, encoding="utf-8")

        cm_dir = ROOT_DIR / "bsp" / "mcu" / "common"
        srcs = [
            cm_dir / "cortex_m_osal.c",
            cm_dir / "cortex_m_systick.c",
            cm_dir / "cortex_m_fault.c",
            cm_dir / "cortex_m_jump.c",
            cm_dir / "cortex_m_boot.c",
            dwt_c,
        ]
        base_flags = [
            arm_gcc,
            "-mcpu=cortex-m7",
            "-mthumb",
            "-Os",
            "-std=c17",
            "-Wall",
            "-Wextra",
            "-Wshadow",
            "-Wundef",
            "-Wconversion",
            "-Wno-sign-conversion",
            "-Werror",
            "-DKEEL_CMSIS_HEADER=\"mock_cmsis_cm7.h\"",
            f"-I{tmp_dir}",
            f"-I{cm_dir}",
            f"-I{ROOT_DIR}",
            "-c",
        ]
        for src in srcs:
            res = subprocess.run(
                base_flags + [str(src), "-o", str(tmp_dir / f"{src.stem}.o")],
                cwd=ROOT_DIR,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
            if res.returncode != 0:
                print(f"[cm7-check] FAILED compiling {src.name}:", file=sys.stderr)
                sys.stderr.write(res.stderr)
                return 1

    print("[cm7-check] OK (Cortex-M3+/M7 + MPU + D-Cache/I-Cache + DWT compile verified)")
    return 0


BOOT_FEAT_MACRO_RE = re.compile(
    r"\bBOOT_FEAT_(?:MULTI_SLOT|FAST_WAKEUP|ROLLBACK)\b"
)


def discover_boot_feat_sources(scope: str = "all") -> list[Path]:
    """Auto-discover target C sources using BOOT_FEAT_* flags within the selected scope."""
    targets_root = ROOT_DIR / "targets"
    if not targets_root.exists():
        return []
    found: list[Path] = []
    for tdir in sorted(targets_root.iterdir()):
        if not tdir.is_dir():
            continue
        is_demo = tdir.name.startswith("demo_")
        if scope == "keel" and not is_demo:
            continue
        if scope == "product" and is_demo:
            continue
        for c_path in sorted(tdir.rglob("*.c")):
            text = c_path.read_text(encoding="utf-8", errors="replace")
            if BOOT_FEAT_MACRO_RE.search(text):
                found.append(c_path)
    return found


def verify_boot_feat_matrix(scope: str = "all") -> int:
    """Compile-check discovered BOOT_FEAT_* bootloader sources across feature combinations."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        print("[boot-matrix] SKIP: host C compiler not found")
        return 0

    srcs = discover_boot_feat_sources(scope=scope)
    if not srcs:
        print(f"[boot-matrix] SKIP: no BOOT_FEAT_* target sources in scope='{scope}'")
        return 0

    combos = [
        (0, 0, 0),
        (1, 0, 0),
        (0, 1, 0),
        (0, 0, 1),
        (1, 1, 1),
    ]
    with tempfile.TemporaryDirectory(prefix="keel_boot_matrix_") as tmp:
        tmp_dir = Path(tmp)
        for src in srcs:
            rel_src = src.relative_to(ROOT_DIR).as_posix()
            for multi, fast, rollback in combos:
                cmd = [
                    cc,
                    "-std=c17",
                    "-Wall",
                    "-Wextra",
                    "-Wshadow",
                    "-Wundef",
                    "-Werror",
                    f"-I{ROOT_DIR}",
                    f"-DBOOT_FEAT_MULTI_SLOT={multi}",
                    f"-DBOOT_FEAT_FAST_WAKEUP={fast}",
                    f"-DBOOT_FEAT_ROLLBACK={rollback}",
                    "-c",
                    str(src),
                    "-o",
                    str(tmp_dir / f"{src.stem}_{multi}_{fast}_{rollback}.o"),
                ]
                res = subprocess.run(
                    cmd, cwd=ROOT_DIR, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
                )
                if res.returncode != 0:
                    print(
                        f"[boot-matrix] FAILED for {rel_src} BOOT_FEAT=({multi},{fast},{rollback}):",
                        file=sys.stderr,
                    )
                    sys.stderr.write(res.stderr)
                    return 1

    print(
        f"[boot-matrix] OK ({len(srcs)} target(s) x {len(combos)} BOOT_FEAT_* combinations verified)"
    )
    return 0


def run_selftest() -> int:
    """Run Python unittest suite for tools/check.py itself."""
    test_file = ROOT_DIR / "tests" / "test_check_tool.py"
    if not test_file.exists():
        print("[selftest] SKIP: tests/test_check_tool.py not found")
        return 0
    res = subprocess.run(
        [sys.executable, "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py"],
        cwd=ROOT_DIR,
    )
    if res.returncode == 0:
        print("[selftest] OK (tools/check.py unit tests passed)")
    return res.returncode


def _parse_gcov_file(gcov_path: Path) -> tuple[dict[int, int], int, int]:
    """Parse a .gcov file into ({lineno: exec_count}, branches_taken, branches_total)."""
    line_hits: dict[int, int] = {}
    branches_taken = 0
    branches_total = 0
    for line in gcov_path.read_text(encoding="utf-8", errors="replace").splitlines():
        if line.startswith("branch "):
            branches_total += 1
            if "taken " in line and "taken 0" not in line:
                branches_taken += 1
            continue
        parts = line.split(":", 2)
        if len(parts) < 3:
            continue
        cnt_s = parts[0].strip()
        lineno_s = parts[1].strip()
        if not lineno_s.isdigit():
            continue
        lineno = int(lineno_s)
        if lineno == 0:
            continue
        if cnt_s in ("-", "====="):
            continue
        if cnt_s.startswith("#"):
            line_hits[lineno] = 0
        else:
            digits = cnt_s.rstrip("*")
            if digits.isdigit():
                line_hits[lineno] = int(digits)
    return line_hits, branches_taken, branches_total


def discover_coverage_presets(
    presets: list[PresetInfo], scope: str = "all"
) -> list[PresetInfo]:
    """Select eligible non-sanitizer host_sim presets for coverage, deduplicated by (target, osal)."""
    selected: list[PresetInfo] = []
    seen_pairs: set[tuple[str, str]] = set()
    for p in filter_presets_by_scope(presets, scope):
        if p.board != "host_sim" or p.sanitizer != "none":
            continue
        if preset_skip_reason(p) is not None:
            continue
        key = (p.target, p.osal_backend)
        if key in seen_pairs:
            continue
        seen_pairs.add(key)
        selected.append(p)
    return selected


def run_coverage(min_core_line_pct: float = 0.0, scope: str = "all") -> int:
    """Build host_sim presets with --coverage, run ctest, and aggregate gcov line/branch stats."""
    gcov = shutil.which("gcov")
    if not gcov:
        print("ERROR: gcov not found in PATH", file=sys.stderr)
        return 1

    cov_presets = discover_coverage_presets(discover_presets(), scope=scope)
    if not cov_presets:
        print(f"[coverage] SKIP: no eligible host_sim presets in scope='{scope}'")
        return 0

    cov_root = ROOT_DIR / "build" / "_coverage"
    merged_lines: dict[str, dict[int, int]] = {}
    merged_branches: dict[str, list[int]] = {}
    tracked_prefixes = ("core/", "drivers/", "middleware/", "targets/", "bsp/rtos/")

    for p in cov_presets:
        pname = p.name
        bdir = cov_root / pname
        if bdir.exists():
            for gcda in bdir.rglob("*.gcda"):
                gcda.unlink()
        cfg_cmd = [
            "cmake",
            "-S",
            str(ROOT_DIR),
            "-B",
            str(bdir),
            "-G",
            "Ninja",
            "-DBOARD=host_sim",
            f"-DBOARD_REV={p.board_rev}",
            "-DCMAKE_BUILD_TYPE=Debug",
            f"-DKEEL_TARGET={p.target}",
            f"-DKEEL_MEMORY_SLOT={p.memory_slot}",
            f"-DKEEL_OSAL_BACKEND={p.osal_backend}",
            "-DENABLE_COVERAGE=ON",
            "-DENABLE_WERROR=ON",
        ]
        res = subprocess.run(cfg_cmd, cwd=ROOT_DIR, stdout=subprocess.DEVNULL)
        if res.returncode != 0:
            print(f"[coverage] ERROR: configure failed for {pname}", file=sys.stderr)
            return res.returncode
        res = subprocess.run(["cmake", "--build", str(bdir)], cwd=ROOT_DIR, stdout=subprocess.DEVNULL)
        if res.returncode != 0:
            print(f"[coverage] ERROR: build failed for {pname}", file=sys.stderr)
            return res.returncode
        res = subprocess.run(
            ["ctest", "--test-dir", str(bdir), "--output-on-failure", "--timeout", "30"],
            cwd=ROOT_DIR,
            stdout=subprocess.DEVNULL,
        )
        if res.returncode != 0:
            print(f"[coverage] ERROR: ctest failed for {pname}", file=sys.stderr)
            return res.returncode

        with tempfile.TemporaryDirectory(prefix="keel_gcov_") as gcov_tmp:
            gcov_dir = Path(gcov_tmp)
            for gcda in sorted(bdir.rglob("*.gcda")):
                subprocess.run(
                    [gcov, "-b", "-c", "-p", str(gcda)],
                    cwd=gcov_dir,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            for gcov_file in sorted(gcov_dir.glob("*.gcov")):
                first_line = gcov_file.read_text(encoding="utf-8", errors="replace").splitlines()[:1]
                if not first_line or "Source:" not in first_line[0]:
                    continue
                raw_src = first_line[0].split("Source:", 1)[1].strip()
                src_path = Path(raw_src)
                if not src_path.is_absolute():
                    src_path = (ROOT_DIR / src_path).resolve()
                else:
                    src_path = src_path.resolve()
                try:
                    rel = src_path.relative_to(ROOT_DIR.resolve()).as_posix()
                except ValueError:
                    continue
                if not rel.startswith(tracked_prefixes) or not rel.endswith(".c"):
                    continue
                hits, b_taken, b_total = _parse_gcov_file(gcov_file)
                file_map = merged_lines.setdefault(rel, {})
                for ln, cnt in hits.items():
                    file_map[ln] = max(file_map.get(ln, 0), cnt)
                br = merged_branches.setdefault(rel, [0, 0])
                if b_taken > br[0]:
                    br[0] = b_taken
                if b_total > br[1]:
                    br[1] = b_total

    total_cov = 0
    total_exec = 0
    core_cov = 0
    core_exec = 0
    preset_list_str = ", ".join(p.name for p in cov_presets)
    print(f"[coverage] Unified host line & branch coverage (scope={scope}: {preset_list_str}):")
    for rel in sorted(merged_lines):
        fmap = merged_lines[rel]
        exec_cnt = len(fmap)
        cov_cnt = sum(1 for v in fmap.values() if v > 0)
        pct = (100.0 * cov_cnt / exec_cnt) if exec_cnt else 100.0
        b_taken, b_total = merged_branches.get(rel, [0, 0])
        b_pct = (100.0 * b_taken / b_total) if b_total else 100.0
        print(
            f"  {rel:<40} lines: {cov_cnt:4d}/{exec_cnt:<4d} ({pct:5.1f}%)  "
            f"branches: {b_taken:3d}/{b_total:<3d} ({b_pct:5.1f}%)"
        )
        total_cov += cov_cnt
        total_exec += exec_cnt
        if rel.startswith("core/"):
            core_cov += cov_cnt
            core_exec += exec_cnt

    overall_pct = (100.0 * total_cov / total_exec) if total_exec else 0.0
    core_pct = (100.0 * core_cov / core_exec) if core_exec else 0.0
    print(
        f"[coverage] TOTAL: {total_cov}/{total_exec} lines ({overall_pct:.1f}%) | "
        f"core/: {core_cov}/{core_exec} lines ({core_pct:.1f}%)"
    )

    if min_core_line_pct > 0.0 and core_exec > 0 and core_pct < min_core_line_pct:
        print(
            f"[coverage] FAILED: core/ line coverage {core_pct:.1f}% < {min_core_line_pct:.1f}%",
            file=sys.stderr,
        )
        return 1
    return 0


def _presets_use_arm_gcc(presets: list[PresetInfo]) -> bool:
    for p in presets:
        if p.toolchain_file is not None:
            prog = _required_toolchain_program(p.toolchain_file)
            if prog == "arm-none-eabi-gcc":
                return True
    return False


def run_ci(strict: bool = False, jobs: int = 0, scope: str = "all") -> int:
    rc = run_format(check_only=True)
    if rc != 0:
        return rc

    if scope in ("all", "keel"):
        rc = run_selftest()
        if rc != 0:
            return rc

    scoped_presets = filter_presets_by_scope(discover_presets(), scope)
    if not scoped_presets:
        rc = check_arch_boundaries()
        if rc != 0:
            return rc
        if strict:
            print(f"[ci] ERROR (strict): no presets matched scope='{scope}'", file=sys.stderr)
            return 1
        print(f"[ci] OK (no presets matched scope='{scope}'; format & arch boundaries verified)")
        return 0

    eligible_presets: list[PresetInfo] = []
    for preset in scoped_presets:
        reason = preset_skip_reason(preset)
        if reason is not None:
            if strict:
                print(
                    f"[ci] ERROR (strict): {preset.name} skipped: {reason}",
                    file=sys.stderr,
                )
                return 1
            print(f"[ci] SKIP {preset.name}: {reason}")
            continue
        eligible_presets.append(preset)

    # Refresh CMake configure first so compile_commands.json reflects latest .cmake edits before lint.
    for preset in eligible_presets:
        cfg_cmd = ["cmake", "--preset", preset.name, "-DENABLE_WERROR=ON"]
        if preset.sanitizer == "none":
            cfg_cmd.append("-DENABLE_ANALYZER=ON")
        res = subprocess.run(cfg_cmd, cwd=ROOT_DIR)
        if res.returncode != 0:
            return res.returncode

    rc = run_lint(build_dir=None, werror=True, strict=strict, jobs=jobs, scope=scope)
    if rc != 0:
        return rc

    for preset in eligible_presets:
        res = subprocess.run(["cmake", "--build", "--preset", preset.name], cwd=ROOT_DIR)
        if res.returncode != 0:
            return res.returncode

        if preset.board == "host_sim":
            cycles = "--cycles=3" if preset.osal_backend == "freertos" else "--cycles=2"
            host_bin = preset.binary_dir / f"host_sim_rev{preset.board_rev}_{preset.target}"
            for cmd in (
                [str(host_bin), cycles],
                [
                    "ctest",
                    "--test-dir",
                    str(preset.binary_dir),
                    "--output-on-failure",
                    "--timeout",
                    "30",
                ],
            ):
                try:
                    res = subprocess.run(cmd, cwd=ROOT_DIR, timeout=30)
                except subprocess.TimeoutExpired:
                    print(f"[ci] TIMEOUT running {' '.join(cmd)}", file=sys.stderr)
                    return 1
                if res.returncode != 0:
                    return res.returncode
        else:
            rc = verify_embedded_artifacts(preset)
            if rc != 0:
                return rc

    arm_strict = strict and _presets_use_arm_gcc(scoped_presets)
    extra_checks = []
    if scope in ("all", "keel"):
        extra_checks.extend(
            [
                lambda: verify_noheap_link_rejection(strict=arm_strict),
                lambda: verify_cortex_m_variants(strict=arm_strict),
            ]
        )
    elif _presets_use_arm_gcc(eligible_presets):
        extra_checks.append(lambda: verify_noheap_link_rejection(strict=arm_strict))

    extra_checks.extend(
        [
            lambda: verify_boot_feat_matrix(scope=scope),
            lambda: run_coverage(min_core_line_pct=85.0, scope=scope),
        ]
    )

    for extra_check in extra_checks:
        rc = extra_check()
        if rc != 0:
            return rc

    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="BARR-C:2018 & architecture check runner for keel"
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p_fmt = sub.add_parser("format", help="Format self-written C/H files")
    p_fmt.add_argument("--check", action="store_true", help="Check without modifying")
    p_fmt.add_argument("--staged", action="store_true", help="Only staged git files")

    sub.add_parser("arch", help="Run fast whitelist architecture boundary check")

    p_lint = sub.add_parser(
        "lint", help="Run clang-tidy (all eligible presets or --preset) and whitelist arch check"
    )
    p_lint.add_argument("--preset", default=None, help="Run clang-tidy for a single preset")
    p_lint.add_argument("--build-dir", default=None, help="Primary host build dir override")
    p_lint.add_argument("--no-werror", action="store_true", help="Allow clang-tidy warnings")
    p_lint.add_argument("--strict", action="store_true", help="Fail if any preset is skipped")
    p_lint.add_argument("-j", "--jobs", type=int, default=0, help="Parallel clang-tidy workers")
    p_lint.add_argument(
        "--scope",
        choices=VALID_SCOPES,
        default="all",
        help="Verification scope: all (default), keel (infra+demo), or product (non-demo only)",
    )

    p_all = sub.add_parser("all", help="Run format --check and lint")
    p_all.add_argument("--build-dir", default=None, help="Primary host build dir override")
    p_all.add_argument("--strict", action="store_true", help="Fail if any preset is skipped")
    p_all.add_argument("-j", "--jobs", type=int, default=0, help="Parallel clang-tidy workers")
    p_all.add_argument(
        "--scope",
        choices=VALID_SCOPES,
        default="all",
        help="Verification scope: all (default), keel (infra+demo), or product (non-demo only)",
    )

    p_ci = sub.add_parser("ci", help="Run all checks, -Werror builds, host_sim, and ctest")
    p_ci.add_argument("--strict", action="store_true", help="Fail if any preset is skipped")
    p_ci.add_argument("-j", "--jobs", type=int, default=0, help="Parallel clang-tidy workers")
    p_ci.add_argument(
        "--scope",
        choices=VALID_SCOPES,
        default="all",
        help="Verification scope: all (default), keel (infra+demo), or product (non-demo only)",
    )

    p_stack = sub.add_parser(
        "stack", help="Report top-N stack-consuming functions from GCC .su files"
    )
    p_stack.add_argument("--preset", default=None, help="CMake preset name to scan")
    p_stack.add_argument("--build-dir", default=None, help="Specific build directory to scan")
    p_stack.add_argument("--top", type=int, default=10, help="Number of functions per build dir")

    p_cov = sub.add_parser(
        "coverage", help="Run host_sim gcov line/branch coverage report and threshold check"
    )
    p_cov.add_argument(
        "--min-core-line",
        type=float,
        default=85.0,
        help="Minimum required core/ line coverage percentage (0 to disable gate)",
    )
    p_cov.add_argument(
        "--scope",
        choices=VALID_SCOPES,
        default="all",
        help="Verification scope: all (default), keel (infra+demo), or product (non-demo only)",
    )

    sub.add_parser("selftest", help="Run unit tests for tools/check.py")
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

    if args.command == "arch":
        return check_arch_boundaries()

    if args.command == "lint":
        bdir = (ROOT_DIR / args.build_dir) if args.build_dir else None
        return run_lint(
            bdir,
            werror=not args.no_werror,
            strict=args.strict,
            preset_name=args.preset,
            jobs=args.jobs,
            scope=args.scope,
        )

    if args.command == "all":
        rc = run_format(check_only=True)
        if rc != 0:
            return rc
        bdir = (ROOT_DIR / args.build_dir) if args.build_dir else None
        return run_lint(bdir, werror=True, strict=args.strict, jobs=args.jobs, scope=args.scope)

    if args.command == "ci":
        return run_ci(strict=args.strict, jobs=args.jobs, scope=args.scope)

    if args.command == "stack":
        bdir = (ROOT_DIR / args.build_dir) if args.build_dir else None
        return run_stack_report(bdir, preset_name=args.preset, top_n=args.top)

    if args.command == "coverage":
        return run_coverage(min_core_line_pct=args.min_core_line, scope=args.scope)

    if args.command == "selftest":
        return run_selftest()

    if args.command == "install-hooks":
        return install_hooks()

    return 1


if __name__ == "__main__":
    sys.exit(main())
