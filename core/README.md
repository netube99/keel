# core/ — OS- & ISA-Agnostic C17 Primitives (Zone A)

- **Scope & Include Boundary**: 32-bit flat-address-space ISO C17 primitives (`types`, `err`, `assert`, `port`, lock-free SPSC `ringbuf`, 32-bit `log`, `crc`, `reset`, `fw_info`). `#include` only C17 freestanding headers plus `<string.h>`, `core/*`, and generated `fw_meta_gen.h` — never `bsp/`, RTOS, vendor SDKs, or ISA-specific logic.
- **Link-Time Port Contract**: `core/port.h` (5 IRQ/tick primitives) and `core/assert.h` (`keel_assert_fail`) are declared here and strong-defined by `bsp/` (or `tests/keel/host_port.c` on host) — no weak defaults, no runtime registration.
- **Runtime & ABI Invariants**: Zero heap, zero recursion, no 64-bit software division on hot paths, identical C17/C++17 struct ABI. Upstream `core/*` SLOC and header-count budgets are tracked as soft warnings by `tools/check.py arch --upstream`.

## Orthogonal Versioning & `.fw_info` Identity Card

`keel_fw_info_t` (`core/fw_info.h`, fixed 64 B in `.fw_info`, zero build timestamps) identifies every image by `(target, board, ver)` across three strictly independent version axes:

| Axis | Source of Truth | Scope & Lifecycle |
| :--- | :--- | :--- |
| **`keel` baseline** | Root `CMakeLists.txt` (`PROJECT_VERSION`) & upstream git tag | Infrastructure skeleton only; never flows into firmware `.fw_info`. Downstream products bootstrap from a release tag and keep this as a traceability anchor. |
| **Firmware version** | `KEEL_TARGET_VERSION` in `targets/<t>/target.cmake` → `fw_info.ver_*` | Owned per executable target (`boot` and `app` evolve independently; required for firmware builds, `0.0.0` on host). Never encode hardware revisions here. |
| **Hardware revision** | `KEEL_BOARD_TAG` in `bsp/boards/<b>/board.cmake` → `fw_info.board[16]` | Distinguishes incompatible board revisions (≤15 chars + NUL). Compatible minor revs share one board via runtime `HW_REV`; incompatible revs split `bsp/boards/` and share `bsp/boards/common/` (see [bsp/README.md](../bsp/README.md)). |

OTA/bootloader verification must match `board` first, then compare `ver_*`. Release artifacts follow `<target>_<board>_v<ver>.bin` with `git_dirty == 0`.
