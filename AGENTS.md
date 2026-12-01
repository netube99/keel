# AGENTS.md — AI & Developer Collaboration Baseline

Before submitting or completing any change in this repository:

1. **Architecture**: Follow [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Keep `third_party/` strictly read-only; keep `core/`, `drivers/`, and portable `middleware/` free of vendor SDK, RTOS, or board/MCU-specific headers; keep reusable `drivers/` self-contained via injected `*_ops_t` callbacks (no global `hal/` layer); in FreeRTOS projects, `app/` (and opt-in `middleware/rtos/`) may use native FreeRTOS APIs while remaining free of vendor SDK or board/MCU headers.
2. **Coding Standard**: Follow **BARR-C:2018** as documented in [docs/CODING_STYLE.md](docs/CODING_STYLE.md).
3. **Mandatory Verification Gates**:
   - `python3 tools/check.py all` (format check + layered DAG boundary + `clang-tidy` across all eligible presets)
   - `python3 tools/check.py ci` (full `-DENABLE_WERROR=ON` build & test matrix auto-discovered from `CMakePresets.json`, plus `tools/init_project.py` baremetal & `--keep-rtos` template verification)
