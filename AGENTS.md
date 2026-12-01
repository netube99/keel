# AGENTS.md — AI & Developer Collaboration Baseline

Before submitting or completing any change in this repository:

1. **Architecture**: Follow [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Keep `third_party/` strictly read-only and keep `app/`, `middleware/`, `core/`, `hal/`, `drivers/` free of vendor SDK, RTOS, or board/MCU-specific headers.
2. **Coding Standard**: Follow **BARR-C:2018** as documented in [docs/CODING_STYLE.md](docs/CODING_STYLE.md).
3. **Mandatory Verification Gates**:
   - `python3 tools/check.py all` (format check + layered DAG boundary + `clang-tidy` across all eligible presets)
   - `python3 tools/check.py ci` (full `-DENABLE_WERROR=ON` build & test matrix auto-discovered from `CMakePresets.json`, plus `tools/init_project.py` baremetal & `--keep-rtos` template verification)
