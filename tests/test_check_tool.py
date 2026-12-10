#!/usr/bin/env python3
"""Unit tests for tools/check.py governance, ELF, stack, and parser gates."""

from __future__ import annotations

import importlib.util
import sys
import unittest
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent


def _load_check_module():
    mod_path = ROOT_DIR / "tools" / "check.py"
    spec = importlib.util.spec_from_file_location("keel_check", mod_path)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["keel_check"] = mod
    spec.loader.exec_module(mod)
    return mod


check = _load_check_module()


class CheckToolTests(unittest.TestCase):
    def test_strip_comments_preserves_strings_and_newlines(self) -> None:
        src = '/* #include "evil.h"\n */\n#include "core/err.h" // #include "bad.h"\nconst char *s = "/* keep */";\n'
        stripped = check._strip_comments(src)
        self.assertNotIn("evil.h", stripped)
        self.assertNotIn("bad.h", stripped)
        self.assertIn('#include "core/err.h"', stripped)
        self.assertIn('"/* keep */"', stripped)

    def test_arch_whitelist_and_demo_isolation(self) -> None:
        policies = {
            "demo_boot": check.TargetPolicy(use_drivers=False, use_middleware=False, allow_freertos=False),
            "demo_app": check.TargetPolicy(use_drivers=True, use_middleware=True, allow_freertos=True),
            "prod_app": check.TargetPolicy(use_drivers=True, use_middleware=True, allow_freertos=True),
        }
        # core/ stays strictly OS/HW/demo-free
        self.assertTrue(check._is_include_allowed("core", "core/log.c", "core/log.h", '"', True, policies))
        self.assertTrue(check._is_include_allowed("core", "core/log.c", "stdint.h", "<", True, policies))
        self.assertFalse(check._is_include_allowed("core", "core/log.c", "FreeRTOS.h", '"', True, policies))
        self.assertFalse(check._is_include_allowed("core", "core/log.c", "drivers/demo_led.h", '"', True, policies))
        self.assertFalse(check._is_include_allowed("core", "core/log.c", "../bsp/keel_bsp.h", '"', True, policies))

        # core/keel_osal_port.h restricted to core/osal.c
        self.assertTrue(check._is_include_allowed("core", "core/osal.c", "core/keel_osal_port.h", '"', True, policies))
        self.assertFalse(check._is_include_allowed("core", "core/log.c", "core/keel_osal_port.h", '"', True, policies))

        # Non-demo target may never include demo_* headers
        self.assertFalse(
            check._is_include_allowed("targets", "targets/prod_app/main.c", "bsp/demo_led.h", '"', True, policies)
        )
        self.assertFalse(
            check._is_include_allowed("targets", "targets/prod_app/main.c", "drivers/demo_led.h", '"', True, policies)
        )
        self.assertTrue(
            check._is_include_allowed("targets", "targets/prod_app/main.c", "bsp/keel_bsp.h", '"', True, policies)
        )

        # Boot target policy forbids drivers, middleware, and FreeRTOS
        self.assertFalse(
            check._is_include_allowed("targets", "targets/demo_boot/demo_boot_main.c", "FreeRTOS.h", '"', True, policies)
        )
        self.assertFalse(
            check._is_include_allowed(
                "targets", "targets/demo_boot/demo_boot_main.c", "drivers/demo_led.h", '"', True, policies
            )
        )
        self.assertTrue(
            check._is_include_allowed(
                "targets", "targets/demo_boot/demo_boot_main.c", "bsp/keel_boot.h", '"', True, policies
            )
        )

        # Horizontal target isolation
        self.assertFalse(
            check._is_include_allowed(
                "targets", "targets/demo_app/demo_app.c", "targets/demo_boot/foo.h", '"', True, policies
            )
        )

    def test_parse_memory_regions_and_readelf_and_nm(self) -> None:
        ld_text = """
_keel_fw_info_offset = 0x100;
_keel_fault_ram_origin = 0x200023c0;
_keel_fault_ram_size = 0x40;
MEMORY
{
  FLASH (rx) : ORIGIN = 0x08003000, LENGTH = 0xd000
}
"""
        ld = check.parse_memory_regions_ld(ld_text)
        self.assertEqual(ld["FLASH_ORIGIN"], 0x08003000)
        self.assertEqual(ld["_keel_fw_info_offset"], 0x100)
        self.assertEqual(ld["_keel_fault_ram_origin"], 0x200023C0)

        readelf_text = """
  [ 1] .isr_vector       PROGBITS        08003000 001000 0000bc 00   A  0   0  1
  [ 2] .fw_info          PROGBITS        08003100 001100 000080 00   A  0   0  4
  [14] .ram_fault        NOBITS          200023c0 000000 000038 00  WA  0   0  4
"""
        secs = check.parse_readelf_sections(readelf_text)
        self.assertEqual(secs[".fw_info"], (0x08003100, 0x80))
        self.assertEqual(secs[".ram_fault"], (0x200023C0, 0x38))

        nm_text = """
08003c88 T HardFault_Handler
08003c90 W Default_Handler
08003ca0 t local_helper
"""
        syms = check.parse_nm_symbols(nm_text)
        self.assertEqual(syms["HardFault_Handler"], "T")
        self.assertEqual(syms["Default_Handler"], "W")
        self.assertEqual(syms["local_helper"], "t")

    def test_call_graph_max_stack_handles_branches_and_cycles(self) -> None:
        disasm = """
08001000 <root_fn>:
 8001004: f7ff fffe bl 8001020 <child_a>
 8001008: f7ff fffe bl 8001040 <child_b>
 800100c: e7fe      b.n 800100c <root_fn+0xc>

08001020 <child_a>:
 8001024: f7ff fffe bl 8001060 <leaf>

08001040 <child_b>:
 8001044: f7ff fffe bl 8001000 <root_fn>

08001060 <leaf>:
 8001064: 4770      bx lr
"""
        graph = check.parse_objdump_call_graph(disasm)
        self.assertEqual(graph["root_fn"], {"child_a", "child_b"})
        self.assertEqual(graph["child_a"], {"leaf"})
        self.assertEqual(graph["child_b"], {"root_fn"})
        frames = {"root_fn": 32, "child_a": 48, "child_b": 16, "leaf": 24}
        self.assertEqual(check.compute_call_graph_max_stack("root_fn", frames, graph), 104)

    def test_discover_presets_includes_sanitizers_and_embedded(self) -> None:
        presets = {p.name: p for p in check.discover_presets()}
        for expected in (
            "host_sim_demo",
            "host_sim_demo_freertos",
            "host_sim_demo_asan",
            "host_sim_demo_freertos_asan",
            "host_sim_demo_tsan",
            "host_sim_demo_boot",
            "host_sim_demo_boot_asan",
            "demo_at_start_l021_boot",
            "demo_at_start_l021_app",
        ):
            self.assertIn(expected, presets)
        self.assertEqual(presets["host_sim_demo_tsan"].sanitizer, "tsan")
        self.assertEqual(presets["host_sim_demo_freertos_asan"].sanitizer, "asan")
        self.assertEqual(presets["host_sim_demo_boot_asan"].sanitizer, "asan")

    def test_scope_isolation_and_generic_product_discovery(self) -> None:
        arm_tc = ROOT_DIR / "cmake" / "arm-none-eabi-gcc.cmake"
        riscv_tc = ROOT_DIR / "cmake" / "riscv32-unknown-elf-gcc.cmake"
        mixed = [
            check.PresetInfo(
                name="host_sim_demo",
                binary_dir=ROOT_DIR / "build" / "host_sim_demo",
                board="host_sim",
                board_rev="1_0",
                target="demo_app",
                memory_slot="standalone",
                osal_backend="baremetal",
                diag_backend="uart",
                sanitizer="none",
                toolchain_file=None,
            ),
            check.PresetInfo(
                name="demo_at_start_l021_app",
                binary_dir=ROOT_DIR / "build" / "demo_at_start_l021_app",
                board="demo_at_start_l021",
                board_rev="1_0",
                target="demo_app",
                memory_slot="app",
                osal_backend="freertos",
                diag_backend="both",
                sanitizer="none",
                toolchain_file=arm_tc,
            ),
            check.PresetInfo(
                name="host_sim_motor",
                binary_dir=ROOT_DIR / "build" / "host_sim_motor",
                board="host_sim",
                board_rev="1_0",
                target="motor_app",
                memory_slot="standalone",
                osal_backend="baremetal",
                diag_backend="uart",
                sanitizer="none",
                toolchain_file=None,
            ),
            check.PresetInfo(
                name="host_sim_motor_b",
                binary_dir=ROOT_DIR / "build" / "host_sim_motor_b",
                board="host_sim",
                board_rev="1_0",
                target="motor_app",
                memory_slot="app_b",
                osal_backend="baremetal",
                diag_backend="uart",
                sanitizer="none",
                toolchain_file=None,
            ),
            check.PresetInfo(
                name="host_sim_motor_asan",
                binary_dir=ROOT_DIR / "build" / "host_sim_motor_asan",
                board="host_sim",
                board_rev="1_0",
                target="motor_app",
                memory_slot="standalone",
                osal_backend="baremetal",
                diag_backend="uart",
                sanitizer="asan",
                toolchain_file=None,
            ),
            check.PresetInfo(
                name="prod_riscv_board_app",
                binary_dir=ROOT_DIR / "build" / "prod_riscv_board_app",
                board="prod_riscv_board",
                board_rev="1_0",
                target="motor_app",
                memory_slot="app",
                osal_backend="freertos",
                diag_backend="uart",
                sanitizer="none",
                toolchain_file=riscv_tc,
            ),
        ]

        keel_only = [p.name for p in check.filter_presets_by_scope(mixed, "keel")]
        prod_only = [p.name for p in check.filter_presets_by_scope(mixed, "product")]
        self.assertEqual(keel_only, ["host_sim_demo", "demo_at_start_l021_app"])
        self.assertEqual(
            prod_only,
            ["host_sim_motor", "host_sim_motor_b", "host_sim_motor_asan", "prod_riscv_board_app"],
        )

        # Pure RISC-V product scope must not require arm-none-eabi-gcc
        self.assertTrue(check._presets_use_arm_gcc(check.filter_presets_by_scope(mixed, "keel")))
        self.assertFalse(check._presets_use_arm_gcc(check.filter_presets_by_scope(mixed, "product")))

        # Auto-discovered boot feature sources respect scope isolation
        keel_boots = [p.name for p in check.discover_boot_feat_sources("keel")]
        prod_boots = [p.name for p in check.discover_boot_feat_sources("product")]
        self.assertIn("demo_boot_main.c", keel_boots)
        self.assertEqual(prod_boots, [])

        # Real repo coverage presets auto-discover baremetal, freertos, and boot (deduping app_b)
        real_cov = [p.name for p in check.discover_coverage_presets(check.discover_presets(), "keel")]
        self.assertEqual(real_cov, ["host_sim_demo", "host_sim_demo_freertos", "host_sim_demo_boot"])


if __name__ == "__main__":
    unittest.main()
