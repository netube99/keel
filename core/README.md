# core/ — OS- & ISA-Agnostic C17 Primitives (Zone A)

- **Scope & Include Boundary**: 32-bit flat-address-space ISO C17 primitives (`types`, `err`, `assert`, `port`, lock-free SPSC `ringbuf`, 32-bit `log`, `crc`, `reset`, `fw_info`). `#include` only C17 freestanding headers plus `<string.h>`, `core/*`, and generated `fw_meta_gen.h` — never `bsp/`, RTOS, vendor SDKs, or ISA-specific logic.
- **Link-Time Port Contract**: `core/port.h` (5 IRQ/tick primitives) and `core/assert.h` (`keel_assert_fail`) are declared here and strong-defined by `bsp/` (or `tests/keel/host_port.c` on host) — no weak defaults, no runtime registration.
- **Runtime & ABI Invariants**: Zero heap, zero recursion, no 64-bit software division on hot paths, identical C17/C++17 struct ABI.

## Orthogonal Versioning & `.fw_info` Identity Card

`keel_fw_info_t` (`core/fw_info.h`, **frozen 64 B little-endian ABI** in `.fw_info`: no growth/reordering, no `reserved` reuse, zero build timestamps) identifies every image by `(target, board, ver)` across three strictly independent version axes:

| Axis | Source of Truth | Scope & Lifecycle |
| :--- | :--- | :--- |
| **`keel` baseline** | Upstream release tag declared in root `CMakeLists.txt` (`KEEL_BASELINE_VERSION`) | Infrastructure skeleton only; never flows into firmware `.fw_info`. Update when syncing upstream; self-declared, not cryptographically verifiable after re-init. Upstream `arch --upstream` verifies it matches `project(keel VERSION ...)`; downstream project versions/tags are independent. |
| **Firmware version** | `KEEL_TARGET_VERSION` in `targets/<t>/target.cmake` → `fw_info.ver_*` | Strict numeric `MAJOR.MINOR.PATCH` (3×`uint16_t`, no leading zeros) per executable target (`boot` and `app` evolve independently; `0.0.0` on host). Compare by numeric field, never strings; never encode hardware revisions here. |
| **Hardware revision** | `KEEL_BOARD_TAG` in `bsp/boards/<b>/board.cmake` → `fw_info.board[16]` | Distinguishes incompatible board revisions (1–15 ASCII chars `[A-Za-z0-9._-]` + NUL). Compatible minor revs share one board via runtime `HW_REV`; incompatible revs split `bsp/boards/` and share `bsp/boards/common/` (see [bsp/README.md](../bsp/README.md)). |

**Build metadata**: `cmake/fw_meta.cmake` derives `.fw_info` at configure/build time. Source root must be the git repository root (nested subdirs are treated as no-git). `git_hash` is the first 8 lowercase hex chars of `HEAD`; tracked edits, non-ignored untracked files and dirty/mismatched initialized submodules set `git_dirty=1`; missing git/unreadable `HEAD` gives `git_hash="nogit"` and `git_dirty=1` (build still succeeds). `build_type` maps standard CMake types or custom types (case-insensitive, stored lowercase as 1–7 chars `[a-z0-9_]`), rejected at configure time rather than truncated. The card is guarded by `_Static_assert` (size/offsets), little-endian check where available, and linker `ASSERT(SIZEOF(.fw_info) == 64)` in the shared Cortex-M linker template. **Migration rule**: this 64 B layout is permanent; new identity needs use a new magic/independent section or the product's signed image header, never in-place growth or `reserved` reuse.

**Product boundary**: signing, OTA, anti-rollback, compatibility matrices, NVM schema, channels, SBOM/compliance and slot naming are product-owned. `.fw_info` is unsigned; verify the product signature before trusting it for security decisions, and never use unsigned `ver_*`/`git_dirty` for anti-rollback. "No wall-clock timestamp" gives deterministic identity fields, not bit-identical whole-image reproducibility.
