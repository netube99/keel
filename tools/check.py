#!/usr/bin/env python3
"""keel quality gates: format, include DAG/isolation, cross clang-tidy, CI, stack, hooks."""

from __future__ import annotations

import argparse
import concurrent.futures
import copy
import json
import os
import posixpath
import re
import shlex
import shutil
import stat
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SELF_DIRS = ("targets", "middleware", "core", "drivers", "bsp", "tests")
C_EXTENSIONS = {".c", ".h", ".cpp", ".hpp"}
ARCH_EXTENSIONS = C_EXTENSIONS

COMMENT_OR_STR_RE = re.compile(
    r'"(?:\\.|[^"\\\n])*"|(?:\bu8|(?<![0-9A-Fa-f]))\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/',
    re.DOTALL,
)
INCLUDE_RE = re.compile(r'^\s*(?:#|%:)\s*include\s*([<"])([^">]+)[">]', re.MULTILINE)
SU_LINE_RE = re.compile(r"^(.+?):(\d+):(\d+):(.+?)\t(\d+)\t(\S+)$")

# C17 standard headers (core/ is restricted to the freestanding subset + <string.h>).
C17_HEADERS = {
    "assert.h", "complex.h", "ctype.h", "errno.h", "fenv.h", "float.h", "inttypes.h",
    "iso646.h", "limits.h", "locale.h", "math.h", "setjmp.h", "signal.h", "stdalign.h",
    "stdarg.h", "stdatomic.h", "stdbool.h", "stddef.h", "stdint.h", "stdio.h", "stdlib.h",
    "stdnoreturn.h", "string.h", "tgmath.h", "time.h", "uchar.h", "wchar.h", "wctype.h",
}
CORE_ALLOWED_HEADERS = {
    "float.h", "iso646.h", "limits.h", "stdalign.h", "stdarg.h", "stdatomic.h",
    "stdbool.h", "stddef.h", "stdint.h", "stdnoreturn.h", "string.h",
}
# Non-allocating C++17 standard headers allowed in .cpp/.hpp translation units.
CXX_NOHEAP_HEADERS = {
    "array", "atomic", "bitset", "charconv", "cinttypes", "climits", "cmath",
    "cstddef", "cstdint", "cstring", "initializer_list", "iterator", "limits",
    "new", "numeric", "optional", "string_view", "tuple", "type_traits",
    "utility", "variant",
}
# File-level exception: the newlib-nano syscall shim needs POSIX struct stat / S_IFCHR.
SYS_STAT_SHIM = "bsp/mcu/common/newlib_noheap_syscalls.c"
# Native RTOS headers allowed in middleware/rtos/.
RTOS_NATIVE_HEADERS = {
    "FreeRTOS.h", "task.h", "queue.h", "semphr.h", "event_groups.h",
    "stream_buffer.h", "message_buffer.h", "timers.h", "projdefs.h",
    "portable.h", "list.h", "mpu_wrappers.h", "croutine.h", "portmacro.h",
}
@dataclass(frozen=True)
class Preset:
    name: str
    binary_dir: Path
    cache: dict
    requires: dict

def _preset_cache(preset: Preset, key: str, default: str = "") -> str:
    value = preset.cache.get(key)
    if isinstance(value, dict):
        value = value.get("value")
    text = "" if value is None else str(value).strip()
    return text or default

def _expand_vars(value: str, preset_name: str) -> str:
    return value.replace("${sourceDir}", str(ROOT)).replace("${presetName}", preset_name)

def _deep_merge(dst: dict, src: dict) -> None:
    for key, value in src.items():
        if isinstance(value, dict) and isinstance(dst.get(key), dict):
            _deep_merge(dst[key], value)
        else:
            dst[key] = copy.deepcopy(value)

def _resolve_preset(name: str, raw: dict[str, dict], stack: tuple[str, ...] = ()) -> dict:
    if name in stack:
        raise ValueError(f"cyclic preset inheritance at '{name}'")
    entry = raw[name]
    merged: dict = {}
    parents = entry.get("inherits", [])
    parent_list = [parents] if isinstance(parents, str) else parents
    for parent in reversed(parent_list):
        if parent not in raw:
            raise ValueError(f"preset '{name}' inherits unknown preset '{parent}'")
        _deep_merge(merged, _resolve_preset(parent, raw, stack + (name,)))
    own_fields = {k: v for k, v in entry.items() if k not in ("name", "hidden", "inherits")}
    _deep_merge(merged, own_fields)
    return merged

def discover_presets() -> list[Preset]:
    path = ROOT / "CMakePresets.json"
    if not path.is_file():
        return []
    entries = json.loads(path.read_text(encoding="utf-8")).get("configurePresets", [])
    raw = {entry["name"]: entry for entry in entries if entry.get("name")}
    presets: list[Preset] = []
    for entry in entries:
        name = entry.get("name", "")
        if not name or entry.get("hidden", False):
            continue
        resolved = _resolve_preset(name, raw)
        raw_dir = Path(_expand_vars(resolved.get("binaryDir", "${sourceDir}/build/${presetName}"), name))
        binary_dir = raw_dir if raw_dir.is_absolute() else ROOT / raw_dir
        vendor = resolved.get("vendor") or {}
        keel = vendor.get("keel") if isinstance(vendor, dict) else {}
        requires = keel.get("requires") if isinstance(keel, dict) else {}
        presets.append(Preset(name, binary_dir, dict(resolved.get("cacheVariables") or {}), dict(requires or {})))
    return presets

def skip_reason(preset: Preset) -> str | None:
    """Return why a preset is unavailable, using only vendor.keel.requires."""
    for tool in preset.requires.get("tools") or []:
        if not shutil.which(str(tool)):
            return f"tool '{tool}' not found in PATH"
    for rel in preset.requires.get("submodules") or []:
        sub = ROOT / str(rel)
        if not sub.is_dir() or not any(sub.iterdir()):
            return f"{rel} not initialized"
    return None

def iter_files(dirs: tuple[str, ...], exts: set[str]) -> list[Path]:
    return [path for name in dirs if (ROOT / name).is_dir()
            for path in sorted((ROOT / name).rglob("*"))
            if path.is_file() and path.suffix in exts]

# --- format
def run_format(check_only: bool, staged: bool = False) -> int:
    clang_format = shutil.which("clang-format")
    if not clang_format:
        print("ERROR: clang-format not found in PATH", file=sys.stderr)
        return 1
    if staged:
        res = subprocess.run(["git", "diff", "--cached", "--name-only", "-z", "--diff-filter=ACMR"],
                             cwd=ROOT, capture_output=True)
        if res.returncode != 0:
            sys.stderr.write(res.stderr.decode("utf-8", errors="replace"))
            return res.returncode
        rels = [line for line in res.stdout.decode("utf-8", errors="surrogateescape").split("\0")
                if line and line.split("/", 1)[0] in SELF_DIRS
                and Path(line).suffix in C_EXTENSIONS]
        if check_only:
            failed = []
            for rel in rels:
                blob = subprocess.run(["git", "show", f":{rel}"], cwd=ROOT, capture_output=True)
                if blob.returncode != 0:
                    sys.stderr.write(blob.stderr.decode("utf-8", errors="replace"))
                    return blob.returncode
                chk = subprocess.run([clang_format, "--dry-run", "--Werror",
                                      f"--assume-filename={ROOT / rel}"],
                                     input=blob.stdout, cwd=ROOT, capture_output=True)
                if chk.returncode != 0:
                    failed.append(rel)
                    err = chk.stderr.decode("utf-8", errors="replace").replace("<stdin>", rel)
                    sys.stderr.write(err)
            if failed:
                return 1
            print(f"[format:check] OK ({len(rels)} files)")
            return 0
        files = [ROOT / rel for rel in rels if (ROOT / rel).is_file()]
    else:
        files = iter_files(SELF_DIRS, C_EXTENSIONS)
    if files:
        args = ["--dry-run", "--Werror"] if check_only else ["-i"]
        res = subprocess.run([clang_format, *args, *(str(path) for path in files)], cwd=ROOT)
        if res.returncode != 0:
            return res.returncode
    print(f"[format:{'check' if check_only else 'in-place'}] OK ({len(files)} files)")
    return 0

# --- arch: include DAG + demo isolation + build-input checks
def _strip_comments(text: str) -> str:
    # Join C line continuations first; literal #include scan only (macro includes not covered).
    text = text.replace("\\\r\n", "").replace("\\\n", "")
    out: list[str] = []
    i = 0
    n = len(text)
    state = "normal"
    raw_end = ""
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == "line":
            if ch == "\n":
                state = "normal"
                out.append(ch)
            i += 1
            continue
        if state == "block":
            if ch == "*" and nxt == "/":
                state = "normal"
                i += 2
            else:
                if ch == "\n":
                    out.append(ch)
                i += 1
            continue
        if state in ("string", "char"):
            out.append(ch)
            if ch == "\\" and i + 1 < n:
                out.append(text[i + 1])
                i += 2
                continue
            if (state == "string" and ch == '"') or (state == "char" and ch == "'"):
                state = "normal"
            i += 1
            continue
        if state == "raw":
            if text.startswith(raw_end, i):
                out.append(raw_end)
                i += len(raw_end)
                state = "normal"
                continue
            out.append(ch)
            i += 1
            continue
        # normal state
        if ch == "/" and nxt == "/":
            state = "line"
            i += 2
            continue
        if ch == "/" and nxt == "*":
            state = "block"
            i += 2
            continue
        if ch == '"':
            state = "string"
            out.append(ch)
            i += 1
            continue
        if ch == "'":
            # Avoid C++14 digit separators (1'000) being treated as char literals.
            prev = text[i - 1] if i > 0 else ""
            if prev.isalnum():
                out.append(ch)
                i += 1
                continue
            state = "char"
            out.append(ch)
            i += 1
            continue
        if ch in ("R", "u", "U", "L") or ch == "u":
            # C++ raw string prefix: R"delim(...)delim" (optionally u8/u/U/L).
            j = i
            if text.startswith("u8", j):
                j += 2
            elif ch in ("u", "U", "L"):
                j += 1
            if j < n and text[j] == "R" and j + 1 < n and text[j + 1] == '"':
                k = j + 2
                delim = []
                while k < n and text[k] != "(" and text[k] != "\n" and len(delim) < 16:
                    delim.append(text[k])
                    k += 1
                if k < n and text[k] == "(":
                    out.append(text[i:k + 1])
                    raw_end = ")" + "".join(delim) + '"'
                    state = "raw"
                    i = k + 1
                    continue
        if ch == "<":
            line_start = "".join(out).rsplit("\n", 1)[-1]
            if re.search(r"(?:^|\n)\s*(?:#|%:)\s*include\s*$", "\n" + line_start):
                # Preserve header-name token verbatim so // inside <...> is not a comment.
                j = i + 1
                while j < n and text[j] not in ">\n":
                    j += 1
                if j < n and text[j] == ">":
                    out.append(text[i:j + 1])
                    i = j + 1
                    continue
        out.append(ch)
        i += 1
    return "".join(out)

def _has_demo_component(path: str | tuple[str, ...]) -> bool:
    parts = path.split("/") if isinstance(path, str) else path
    return any(part.startswith(("demo_", "bsp_demo_")) for part in parts)

# target -> board mapping comes from CMakePresets.json (config data, never .cmake parsing).
_TARGET_BOARDS: dict[str, set[str]] = {}

def _load_target_boards() -> None:
    _TARGET_BOARDS.clear()
    for preset in discover_presets():
        board, target = _preset_cache(preset, "KEEL_BOARD"), _preset_cache(preset, "KEEL_TARGET")
        if board and target:
            _TARGET_BOARDS.setdefault(target, set()).add(board)

def _include_violation(rel: str, raw_inc: str, delim: str) -> str | None:
    """Return a violation reason for one include, or None when permitted."""
    if raw_inc.startswith("/") or ".." in raw_inc.split("/"):
        return "path rules (absolute or '..' includes are forbidden)"
    inc = posixpath.normpath(raw_inc)
    parts = rel.split("/")
    layer = parts[0]
    is_external = not inc.startswith(tuple(f"{d}/" for d in SELF_DIRS))
    if delim == "<" and inc in C17_HEADERS:
        if layer == "core" and inc not in CORE_ALLOWED_HEADERS:
            return "core/ freestanding header rules"
        return None
    if delim == "<" and rel.endswith((".cpp", ".hpp")) and inc in CXX_NOHEAP_HEADERS:
        return None
    # File-level exception: newlib-nano syscall shim needs POSIX <sys/stat.h> (struct stat).
    if delim == "<" and rel == SYS_STAT_SHIM and inc == "sys/stat.h":
        return None
    if not _has_demo_component(rel) and _has_demo_component(inc):
        return "demo isolation (non-demo files may not include demo_* headers)"
    no_slash = "/" not in inc
    rtos_hdr = inc in RTOS_NATIVE_HEADERS
    if layer == "core":
        return None if inc.startswith("core/") or inc == "fw_meta_gen.h" else "core/ layer rules"
    if layer == "drivers":
        return None if inc.startswith(("core/", "drivers/")) else "drivers/ layer rules"
    if layer == "middleware":
        if inc.startswith("middleware/rtos/") and not rel.startswith("middleware/rtos/"):
            return "middleware/ isolation (Zone A may not include middleware/rtos/)"
        if inc.startswith(("core/", "drivers/", "middleware/")):
            return None
        if rtos_hdr:
            return None if rel.startswith("middleware/rtos/") else "middleware/ layer rules"
        return "middleware/ layer rules"
    if layer == "bsp":
        if len(parts) == 2 and parts[1].endswith(".h"):  # bsp/*.h contract headers
            if parts[1].startswith("keel_"):
                ok = inc.startswith("core/") or (inc.startswith("bsp/keel_") and inc.endswith(".h"))
                return None if ok else "bsp/keel_* contract header rules"
            is_bsp_contract = inc.startswith("bsp/") and inc.count("/") == 1 and inc.endswith(".h")
            ok = inc.startswith(("core/", "drivers/")) or is_bsp_contract
            return None if ok else "bsp/ contract header rules"
        sub = parts[1]
        if sub not in ("mcu", "boards", "rtos"):
            return f"bsp/ unknown subdirectory '{sub}'"
        if sub == "mcu" and (rtos_hdr or inc in ("board.h", "board_memmap.h", "FreeRTOSConfig.h", "portmacro.h")):
            return "bsp/mcu/ isolation (board/RTOS headers forbidden)"
        if sub == "rtos" and inc in ("board.h", "board_memmap.h"):
            return "bsp/rtos/ isolation (board headers forbidden)"
        if sub in ("mcu", "rtos") and inc.startswith("bsp/") and inc.count("/") == 1 and \
                inc.endswith(".h") and inc != "bsp/keel_bsp.h":
            return f"bsp/{sub}/ isolation (only bsp/keel_bsp.h is permitted at bsp/ root)"
        forbidden = {
            "mcu": ("bsp/boards/", "bsp/rtos/", "bsp/bsp_", "targets/"),
            "boards": ("targets/",),
            "rtos": ("bsp/boards/", "bsp/mcu/", "bsp/bsp_", "targets/"),
        }[sub]
        if inc.startswith(forbidden):
            return "bsp/boards/ isolation" if sub == "boards" else f"bsp/{sub}/ isolation"
        if sub == "mcu" and inc.startswith("bsp/mcu/"):
            own_mcu = parts[2] if len(parts) >= 4 else ""
            if inc.split("/")[2] not in ("common", own_mcu):
                return "bsp/mcu/<mcu>/ isolation (cross-MCU include)"
        if sub == "boards" and inc.startswith("bsp/boards/"):
            own_board = parts[2] if len(parts) >= 4 else ""
            if inc.split("/")[2] not in ("common", own_board):
                return "bsp/boards/<board>/ isolation (sibling board include)"
        prefixes = ("core/", "drivers/", "bsp/") if sub == "boards" else ("core/", "bsp/")
        return None if inc.startswith(prefixes) or is_external else f"bsp/{sub}/ rules"
    if layer == "targets":
        target = parts[1] if len(parts) >= 3 else ""
        if inc.startswith("bsp/boards/"):
            board = inc.split("/")[2] if inc.count("/") >= 2 else ""
            ok = board in _TARGET_BOARDS.get(target, set())
            return None if ok else "targets/<t>/ isolation (foreign board header)"
        if inc.startswith(("core/", "drivers/", "middleware/", f"targets/{target}/")):
            return None
        if inc.startswith("targets/"):
            return "targets/<t>/ isolation (cross-target includes are forbidden)"
        if inc.startswith(("bsp/keel_", "bsp/bsp_", "bsp/mcu/common/")):
            return None
        return None if (inc in ("board.h", "board_memmap.h") or rtos_hdr or is_external) else "targets/<t>/ rules"
    if layer == "tests":
        if inc.startswith("targets/"):
            return "tests/ isolation (targets/ includes are forbidden)"
        if delim == "<" or inc.startswith(("core/", "drivers/", "middleware/", "bsp/", "tests/")) or rtos_hdr or no_slash:
            return None
        return "tests/ rules"
    return "known layer rules"

def _repo_files() -> list[str]:
    res = subprocess.run(["git", "ls-files", "-z", "-co", "--exclude-standard"],
                         cwd=ROOT, capture_output=True)
    if res.returncode == 0:
        return sorted(rel for rel in res.stdout.decode("utf-8", "surrogateescape").split("\0") if rel)
    skip = {".git", "build", "third_party", "tmp", ".cache", "__pycache__"}
    files: list[str] = []
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = sorted(name for name in dirnames if name not in skip)
        for filename in sorted(filenames):
            files.append((Path(dirpath) / filename).relative_to(ROOT).as_posix())
    return files


def _upstream_allowed(rel: str) -> bool:
    """Return True when a repo-relative path is allowed in the upstream keel skeleton."""
    parts = rel.split("/")
    if _has_demo_component(parts):
        return True
    if len(parts) == 1:
        return rel in {
            "AGENTS.md", "README.md", "LICENSE", "CMakeLists.txt", "CMakePresets.json",
            ".clang-format", ".clang-format-ignore", ".clang-tidy", ".gitignore", ".gitmodules",
        }
    if rel.startswith((".github/", "third_party/", "cmake/", "core/", "docs/", "tools/", "tests/keel/", "bsp/mcu/common/", "bsp/rtos/")):
        return True
    if rel in {"tests/CMakeLists.txt", "bsp/keel_bsp.h", "bsp/README.md",
               "drivers/README.md", "middleware/README.md", "core/README.md"}:
        return True
    return False


def _arch_sources(staged: bool) -> list[tuple[str, str]]:
    if not staged:
        return [(path.relative_to(ROOT).as_posix(),
                 path.read_text(encoding="utf-8", errors="replace"))
                for path in iter_files(SELF_DIRS, ARCH_EXTENSIONS)]
    res = subprocess.run(["git", "diff", "--cached", "--name-only", "-z", "--diff-filter=ACMR"],
                         cwd=ROOT, capture_output=True)
    if res.returncode != 0:
        sys.stderr.write(res.stderr.decode("utf-8", errors="replace"))
        return []
    out = []
    for rel in res.stdout.decode("utf-8", errors="surrogateescape").split("\0"):
        if not rel or rel.split("/", 1)[0] not in SELF_DIRS or Path(rel).suffix not in ARCH_EXTENSIONS:
            continue
        blob = subprocess.run(["git", "show", f":{rel}"], cwd=ROOT, capture_output=True)
        if blob.returncode == 0:
            out.append((rel, blob.stdout.decode("utf-8", errors="replace")))
    return out

CMAKE_COMMENT_RE = re.compile(r'"(?:\\.|[^"\\])*"|#\[(=*)\[.*?\]\1\]|#[^\n]*', re.DOTALL)
LD_INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)
FW_INFO_LD_ASSERT_RE = re.compile(r"ASSERT\s*\(\s*SIZEOF\s*\(\s*\.fw_info\s*\)\s*==\s*64\s*,")
TOOL_PATH_RE = re.compile(r"(?<![A-Za-z0-9_.-])tools/")
BUILD_INPUT_EXTS = {".c", ".h", ".cpp", ".hpp", ".cmake", ".txt", ".json", ".ld", ".S", ".s", ".inc"}
BUILD_INPUT_DIRS = ("cmake", "core", "drivers", "middleware", "bsp", "targets")
BASELINE_RE = re.compile(r'(?m)^[ \t]*set\([ \t]*KEEL_BASELINE_VERSION[ \t]+"([^"]+)"[ \t]*\)[ \t]*$')
PROJECT_VERSION_RE = re.compile(r"(?m)^[ \t]*project\([ \t]*keel[ \t]+VERSION[ \t]+([^\s)]+)")

def _strip_cmake_comments(text: str) -> str:
    return CMAKE_COMMENT_RE.sub(
        lambda m: m.group(0) if m.group(0).startswith('"') else "\n" * m.group(0).count("\n"),
        text,
    )

def _ld_template_has_fw_info_assert(path: Path, seen: set[Path] | None = None) -> bool:
    if seen is None:
        seen = set()
    path = path.resolve()
    if path in seen or not path.is_file():
        return False
    seen.add(path)
    text = _strip_comments(path.read_text(encoding="utf-8", errors="replace"))
    if FW_INFO_LD_ASSERT_RE.search(text):
        return True
    for include in LD_INCLUDE_RE.findall(text):
        for candidate in (path.parent / include, ROOT / include):
            if _ld_template_has_fw_info_assert(candidate, seen):
                return True
    return False

def _dependency_violations() -> list[str]:
    """Firmware build inputs must not depend on tools/ scripts."""
    paths = [ROOT / "CMakeLists.txt", ROOT / "CMakePresets.json"]
    for directory in BUILD_INPUT_DIRS:
        base = ROOT / directory
        if base.is_dir():
            paths.extend(p for p in sorted(base.rglob("*"))
                         if p.is_file() and p.suffix in BUILD_INPUT_EXTS)
    violations: list[str] = []
    for path in paths:
        if not path.is_file():
            continue
        rel = path.relative_to(ROOT).as_posix()
        text = path.read_text(encoding="utf-8", errors="replace")
        if path.suffix in {".c", ".h", ".cpp", ".hpp", ".ld", ".S", ".s", ".inc"}:
            text = _strip_comments(text)
        elif path.suffix in {".cmake", ".txt"}:
            text = _strip_cmake_comments(text)
        for match in TOOL_PATH_RE.finditer(text):
            line = text.count("\n", 0, match.start()) + 1
            violations.append(f"{rel}:{line}: build input must not reference tool path '{match.group(0)}'")
    return violations

def _baseline_violations(cmake_text: str) -> list[str]:
    text = _strip_cmake_comments(cmake_text)
    baseline_match = BASELINE_RE.search(text)
    project_match = PROJECT_VERSION_RE.search(text)
    if not baseline_match:
        return ['[upstream] missing set(KEEL_BASELINE_VERSION "vX.Y.Z") in CMakeLists.txt']
    baseline = baseline_match.group(1)
    violations: list[str] = []
    if not re.fullmatch(r"v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)", baseline):
        violations.append("[upstream] KEEL_BASELINE_VERSION must be an upstream tag vMAJOR.MINOR.PATCH")
    actual = project_match.group(1) if project_match else "(missing)"
    if not project_match or ("v" + actual) != baseline:
        violations.append(
            f"[upstream] KEEL_BASELINE_VERSION '{baseline}' must match project(keel VERSION {actual}) in CMakeLists.txt"
        )
    return violations

def run_arch(upstream: bool = False, staged: bool = False) -> int:
    files = iter_files(SELF_DIRS, ARCH_EXTENSIONS)
    violations: list[str] = []
    _load_target_boards()
    for rel, raw_text in _arch_sources(staged):
        text = _strip_comments(raw_text)
        for match in INCLUDE_RE.finditer(text):
            reason = _include_violation(rel, match.group(2), match.group(1))
            if reason:
                violations.append(f"{rel}: include '{match.group(2)}' not permitted by {reason}")
    if not staged:
        for ld_path in sorted((ROOT / "bsp" / "boards").glob("demo_*/board.ld.S")):
            if not _ld_template_has_fw_info_assert(ld_path):
                rel = ld_path.relative_to(ROOT).as_posix()
                violations.append(f"{rel}: linker template missing ASSERT(SIZEOF(.fw_info) == 64)")
        violations.extend(_dependency_violations())
        if upstream:
            cmake_text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8", errors="replace")
            violations.extend(_baseline_violations(cmake_text))
            for rel in _repo_files():
                if not _upstream_allowed(rel):
                    violations.append(
                        f"[upstream] FAILED: non-demo product-zone file '{rel}' not allowed in upstream keel"
                    )
    if violations:
        for line in violations:
            print(line, file=sys.stderr)
        return 1
    print(f"[arch] OK ({len(files)} files)")
    return 0

# --- lint: cross-toolchain clang-tidy
_TIDY_BRIDGE_CACHE: dict[str, list[str]] = {}

def _c_files_from_db(cc_db: Path) -> dict[Path, str | None]:
    root, files = ROOT.resolve(), {}
    for item in json.loads(cc_db.read_text(encoding="utf-8")):
        raw = item.get("file", "")
        if not raw:
            continue
        path = Path(raw)
        path = (path if path.is_absolute() else Path(item.get("directory", str(ROOT))) / path).resolve()
        if path.suffix not in (".c", ".cpp") or not path.is_file() or root not in path.parents:
            continue
        rel = path.relative_to(root).as_posix()
        if rel.split("/", 1)[0] not in SELF_DIRS:
            continue
        argv = item.get("arguments") or shlex.split(item.get("command", ""))
        compiler = None
        if argv:
            launcher = Path(argv[0]).name in ("ccache", "sccache", "distcc")
            compiler = argv[1] if launcher and len(argv) > 1 else argv[0]
        files[path] = compiler
    return files

def _tidy_bridge(compiler: str, language: str) -> list[str]:
    """Cross-compiler bridge: --target triple plus target C/C++ system include dirs."""
    key = f"{compiler}|{language}"
    if key in _TIDY_BRIDGE_CACHE:
        return _TIDY_BRIDGE_CACHE[key]
    args: list[str] = []
    exe = shutil.which(compiler)
    if exe:
        triple = subprocess.run([exe, "-dumpmachine"], capture_output=True, text=True).stdout.strip()
        if triple.startswith("riscv-"):
            triple = "riscv32-" + triple[len("riscv-") :]  # Clang needs explicit XLEN
        if triple.startswith(("arm", "thumb", "riscv")):
            args.append(f"--extra-arg=--target={triple}")
        lang_flag = "c++" if language == "c++" else "c"
        res = subprocess.run([exe, "-E", "-x", lang_flag, "-v", "/dev/null"],
                             capture_output=True, text=True, env={**os.environ, "LC_ALL": "C"})
        enabled = False
        for line in res.stderr.splitlines():
            if "#include <...> search starts here:" in line:
                enabled = True
            elif enabled and line.startswith("End of search list."):
                break
            elif enabled:
                inc_dir = Path(line.strip()).resolve()
                # Skip GCC internal headers (/lib/gcc/...) so Clang uses its own builtins.
                if inc_dir.exists() and "/lib/gcc/" not in inc_dir.as_posix():
                    args.append(f"--extra-arg=-isystem{inc_dir}")
    elif "arm-none-eabi" in compiler:
        args.append("--extra-arg=--target=arm-none-eabi")
    _TIDY_BRIDGE_CACHE[key] = args
    return args

def _tidy_one(clang_tidy: str, tidy_dir: Path, c_file: Path, werror: bool,
              extra_args: list[str]) -> tuple[int, str, str]:
    cmd = [clang_tidy, "-p", str(tidy_dir), "--quiet", "--extra-arg=-Wno-unknown-warning-option", *extra_args]
    if werror:
        cmd.append("--warnings-as-errors=*")
    res = subprocess.run([*cmd, str(c_file)], cwd=ROOT, capture_output=True, text=True)
    return res.returncode, res.stdout, res.stderr

def run_lint(preset_name: str | None = None, werror: bool = True, jobs: int = 0) -> int:
    clang_tidy = shutil.which("clang-tidy")
    if not clang_tidy:
        print("ERROR: clang-tidy not found in PATH", file=sys.stderr)
        return 1
    presets = discover_presets()
    if preset_name is not None:
        preset = next((item for item in presets if item.name == preset_name), None)
        if preset is None:
            available = ", ".join(item.name for item in presets) or "(none)"
            print(f"ERROR: unknown preset '{preset_name}'. Available: {available}", file=sys.stderr)
            return 1
        reason = skip_reason(preset)
        sanitizer = _preset_cache(preset, "KEEL_SANITIZER", "none")
        if reason is not None:
            print(f"[lint] ERROR: preset '{preset_name}' unavailable: {reason}", file=sys.stderr)
            return 1
        if sanitizer != "none":
            print(f"[lint] ERROR: preset '{preset_name}' uses sanitizer '{sanitizer}'", file=sys.stderr)
            return 1
        selected = [preset]
    else:
        selected = []
        for preset in presets:
            if _preset_cache(preset, "KEEL_SANITIZER", "none") != "none":
                continue  # sanitizer presets are not linted
            reason = skip_reason(preset)
            if reason is not None:
                print(f"[lint] SKIP {preset.name}: {reason}")
            else:
                selected.append(preset)
    tasks, counts, seen = [], {}, set()
    for preset in selected:
        cc_db = preset.binary_dir / "compile_commands.json"
        if not cc_db.is_file():
            print(f"[lint] {cc_db} not found; configuring {preset.name} preset...")
            rc = subprocess.run(["cmake", "--preset", preset.name], cwd=ROOT).returncode
            if rc != 0 or not cc_db.is_file():
                print(f"ERROR: failed to generate compile_commands.json for '{preset.name}'", file=sys.stderr)
                return 1
        c_files = _c_files_from_db(cc_db)
        is_cross = bool(_preset_cache(preset, "KEEL_BOARD") or _preset_cache(preset, "CMAKE_TOOLCHAIN_FILE"))
        cache_sig = tuple(sorted(
            (k, _preset_cache(preset, k)) for k in preset.cache
            if k not in ("CMAKE_TOOLCHAIN_FILE", "KEEL_SANITIZER")
        ))
        for c_file, compiler in sorted(c_files.items()):
            language = "c++" if c_file.suffix == ".cpp" else "c"
            extra_args = _tidy_bridge(compiler, language) if (is_cross and compiler) else []
            dedup = (compiler or "host", language, cache_sig)
            key = (*dedup, c_file)
            if key not in seen:
                seen.add(key)
                tasks.append((preset.binary_dir, c_file, extra_args))
                counts[preset.name] = counts.get(preset.name, 0) + 1
    if not tasks:
        print("[lint:clang-tidy] OK (0 translation units)")
        return 0
    workers = min(jobs if jobs > 0 else max(1, os.cpu_count() or 1), len(tasks))
    failed = False
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        futures = [pool.submit(_tidy_one, clang_tidy, tidy_dir, c_file, werror, extra_args)
                   for tidy_dir, c_file, extra_args in tasks]
        for future in concurrent.futures.as_completed(futures):
            rc, out, err = future.result()
            sys.stdout.write(out)
            sys.stderr.write(err)
            failed = failed or rc != 0
    if failed:
        return 1
    for preset in selected:
        if counts.get(preset.name):
            print(f"[lint:clang-tidy] OK ({counts[preset.name]} translation units in {preset.name})")
    return 0

# --- stack / hooks
def run_stack(preset_name: str | None, top_n: int, include_tests: bool = False,
              fail_dynamic: bool = False) -> int:
    search_root, by_subdir = ROOT / "build", True
    if preset_name is not None:
        presets = {preset.name: preset for preset in discover_presets()}
        if preset_name not in presets:
            available = ", ".join(sorted(presets)) or "(none)"
            print(f"ERROR: unknown preset '{preset_name}'. Available: {available}", file=sys.stderr)
            return 1
        search_root, by_subdir = presets[preset_name].binary_dir, False
    if not search_root.is_dir():
        print(f"ERROR: build directory not found: {search_root}", file=sys.stderr)
        return 1
    excluded_dirs: set[Path] = set()
    if preset_name is None:
        for _preset in discover_presets():
            if not _preset_cache(_preset, "KEEL_BOARD"):
                excluded_dirs.add(_preset.binary_dir.resolve())
    su_files = []
    for su_path in sorted(search_root.rglob("*.su")):
        resolved = su_path.resolve()
        if any(ex in resolved.parents for ex in excluded_dirs):
            continue
        su_files.append(su_path)
    if not su_files:
        msg = f"No .su stack-usage files found under {search_root}. Build a GCC preset first."
        if preset_name is not None or fail_dynamic:
            print(f"ERROR: {msg}", file=sys.stderr)
            return 1
        print(msg)
        return 0
    grouped: dict[str, set[tuple[int, str, str]]] = {}
    for su_path in su_files:
        rel_parts = su_path.relative_to(search_root).parts
        group = rel_parts[0] if by_subdir and len(rel_parts) > 1 else search_root.name
        for line in su_path.read_text(encoding="utf-8", errors="replace").splitlines():
            match = SU_LINE_RE.match(line.strip())
            if match:
                src, lineno, _col, func, size, kind = match.groups()
                if not include_tests:
                    try:
                        src_path = Path(src)
                        src_path = (src_path if src_path.is_absolute() else ROOT / src_path).resolve()
                        if src_path.relative_to(ROOT).parts[0] == "tests":
                            continue
                    except ValueError:
                        pass
                grouped.setdefault(group, set()).add((int(size), kind, f"{Path(src).name}:{lineno} {func}"))
    limit = max(1, top_n)
    dyn_hits: list[str] = []
    for group in sorted(grouped):
        records = sorted(grouped[group], key=lambda record: (-record[0], record[2]))
        dyn_hits.extend(f"{group}: {loc} [{kind}]" for _, kind, loc in records if "dynamic" in kind)
        print(f"[stack] {group}: Top {min(limit, len(records))} of {len(records)} functions:")
        for size, kind, loc in records[:limit]:
            print(f"  {size:5d} B  [{kind:<15}]  {loc}")
    if fail_dynamic and dyn_hits:
        print("\n".join(f"[stack] FAIL dynamic frame: {h}" for h in dyn_hits), file=sys.stderr)
        return 1
    return 0

def install_hooks() -> int:
    res = subprocess.run(["git", "rev-parse", "--git-path", "hooks"], cwd=ROOT,
                         capture_output=True, text=True)
    if res.returncode != 0:
        sys.stderr.write(res.stderr)
        return res.returncode
    hooks_dir = Path(res.stdout.strip())
    if not hooks_dir.is_absolute():
        hooks_dir = ROOT / hooks_dir
    if not hooks_dir.is_dir():
        print(f"ERROR: {hooks_dir} directory not found", file=sys.stderr)
        return 1
    dst = hooks_dir / "pre-commit"
    shutil.copy2(ROOT / "tools" / "pre-commit", dst)
    dst.chmod(dst.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    print(f"[hooks] Installed pre-commit hook -> {dst.relative_to(ROOT)}")
    return 0

# --- ci / all
def run_ci(strict: bool = False, jobs: int = 0) -> int:
    rc = run_format(check_only=True) or run_arch()
    if rc != 0:
        return rc
    presets = discover_presets()
    eligible: list[Preset] = []
    skipped: list[str] = []
    for preset in presets:
        reason = skip_reason(preset)
        if reason is None:
            eligible.append(preset)
        elif strict:
            print(f"[ci] ERROR (strict): {preset.name} skipped: {reason}", file=sys.stderr)
            return 1
        else:
            skipped.append(preset.name)
            print(f"[ci] SKIP {preset.name}: {reason}")
    if strict and not presets:
        print("[ci] ERROR (strict): no configure presets found", file=sys.stderr)
        return 1
    for preset in eligible:
        for cmd in (["cmake", "--preset", preset.name, "-DENABLE_WERROR=ON"],
                    ["cmake", "--build", "--preset", preset.name]):
            rc = subprocess.run(cmd, cwd=ROOT).returncode
            if rc != 0:
                return rc
        if _preset_cache(preset, "KEEL_BOARD"):
            rc = run_stack(preset.name, top_n=5, fail_dynamic=True)
            if rc != 0:
                return rc
            continue
        ctest_cmd = ["ctest", "--test-dir", str(preset.binary_dir), "--output-on-failure", "--timeout", "60"]
        rc = subprocess.run(ctest_cmd, cwd=ROOT).returncode
        if rc != 0:
            return rc
    rc = run_lint(werror=True, jobs=jobs)
    if skipped:
        tag = "PARTIAL PASS" if rc == 0 else "WARN"
        print(f"[ci] {tag}: {len(eligible)}/{len(presets)} presets, skipped: {', '.join(skipped)}", file=sys.stderr)
    return rc

def run_all() -> int:
    return run_format(check_only=True) or run_arch() or run_lint(werror=True)

# --- CLI
def main() -> int:
    parser = argparse.ArgumentParser(description="keel quality gates")
    sub = parser.add_subparsers(dest="command", required=True)
    jobs = argparse.ArgumentParser(add_help=False)
    jobs.add_argument("-j", "--jobs", type=int, default=0, help="Parallel clang-tidy workers")
    p_format = sub.add_parser("format", help="Format project C/H files with clang-format")
    p_format.add_argument("--check", action="store_true", help="Check without modifying")
    p_format.add_argument("--staged", action="store_true", help="Only staged git files")
    p_arch = sub.add_parser("arch", help="Check include DAG/isolation and upstream purity")
    p_arch.add_argument("--upstream", action="store_true",
                        help="Enforce upstream skeleton purity (no non-demo product files)")
    p_arch.add_argument("--staged", action="store_true", help="Scan staged include DAG only (pre-commit fast path)")
    p_lint = sub.add_parser("lint", parents=[jobs], help="Run cross-toolchain clang-tidy")
    p_lint.add_argument("--preset", default=None, help="Lint a single preset")
    p_lint.add_argument("--no-werror", action="store_true", help="Allow clang-tidy warnings")
    sub.add_parser("all", help="Run format --check, arch, and lint")
    p_ci = sub.add_parser("ci", parents=[jobs], help="Run format, arch, -Werror builds/ctest, lint")
    p_ci.add_argument("--strict", action="store_true", help="Fail if any preset is skipped")
    p_stack = sub.add_parser("stack", help="Report top-N stack usage from GCC .su files")
    p_stack.add_argument("--preset", default=None, help="CMake preset to scan")
    p_stack.add_argument("--top", type=int, default=10, help="Functions shown per preset")
    p_stack.add_argument("--include-tests", action="store_true", help="Include tests/ functions")
    p_stack.add_argument("--fail-dynamic", action="store_true", help="Fail on dynamic stack frames")
    sub.add_parser("install-hooks", help="Install git pre-commit hook")
    args = parser.parse_args()
    dispatch = {
        "format": lambda: run_format(args.check, args.staged),
        "arch": lambda: run_arch(args.upstream, args.staged),
        "lint": lambda: run_lint(args.preset, not args.no_werror, args.jobs),
        "all": run_all,
        "ci": lambda: run_ci(args.strict, args.jobs),
        "stack": lambda: run_stack(args.preset, args.top, args.include_tests, args.fail_dynamic),
        "install-hooks": install_hooks,
    }
    return dispatch[args.command]()

if __name__ == "__main__":
    sys.exit(main())
