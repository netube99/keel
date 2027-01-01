#!/usr/bin/env python3
"""Self-tests for tools/check.py arch/format helper logic (no build artifacts needed)."""

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

import check  # noqa: E402


class CheckHelperTests(unittest.TestCase):
    def test_include_violation_matrix(self):
        cases = [
            ("core/foo.c", "stdio.h", "<", True),
            ("core/foo.c", "string.h", "<", False),
            ("core/foo.c", "stdint.h", "<", False),
            ("targets/demo_app/main.c", "lwip/opt.h", '"', False),
            ("targets/demo_app/main.c", "nanoprintf.h", '"', False),
            ("targets/demo_app/main.c", "bsp/boards/other/board.h", '"', True),
            ("targets/demo_app/main.c", "bsp/boards/common/board.h", '"', True),
            ("targets/demo_app/main.c", "bsp/mcu/common/cortex_m.h", '"', False),
            ("targets/demo_app/main.c", "bsp/keel_bsp.h", '"', False),
            ("targets/demo_app/main.c", "FreeRTOS.h", '"', False),
            ("middleware/foo.c", "nanoprintf.h", "<", True),
            ("middleware/foo.c", "vendor_hal.h", '"', True),
            ("middleware/foo.c", "FreeRTOS.h", '"', True),
            ("middleware/rtos/foo.c", "FreeRTOS.h", '"', False),
            ("bsp/mcu/foo/x.c", "bsp/foo.h", '"', True),
            ("bsp/mcu/foo/x.c", "bsp/keel_bsp.h", '"', False),
            ("bsp/mcu/foo/x.c", "vendor/sdk/hal.h", '"', False),
            ("bsp/mcu/foo/x.c", "portable.h", '"', True),
            ("bsp/rtos/freertos/x.c", "bsp/foo.h", '"', True),
            ("tests/keel/test_core.c", "stdio.h", "<", False),
        ]
        for rel, inc, delim, want in cases:
            with self.subTest(rel=rel, inc=inc):
                got = check._include_violation(rel, inc, delim)
                self.assertEqual(got is not None, want, f"got={got!r}")

    def test_strip_comments_and_include_regex(self):
        text = (
            '#include <targets//demo_app/foo.h>\n'
            '%:include "targets/demo_app/bar.h"\n'
            '#include \\\r\n"core/err.h"\n'
            '/* block #include "core/bad.h" */\n'
            'const char *s = "/* string */";\n'
        )
        stripped = check._strip_comments(text)
        found = [(m.group(1), m.group(2)) for m in check.INCLUDE_RE.finditer(stripped)]
        self.assertEqual(
            found,
            [
                ("<", "targets//demo_app/foo.h"),
                ('"', "targets/demo_app/bar.h"),
                ('"', "core/err.h"),
            ],
        )

    def test_upstream_allowed(self):
        self.assertTrue(check._upstream_allowed("core/err.c"))
        self.assertTrue(check._upstream_allowed("bsp/mcu/common/cortex_m_fault.c"))
        self.assertTrue(check._upstream_allowed("targets/demo_app/main.c"))
        self.assertTrue(check._upstream_allowed("drivers/demo_sensor.c"))
        self.assertFalse(check._upstream_allowed("drivers/sensor/imu.c"))
        self.assertFalse(check._upstream_allowed("targets/product/main.c"))
        self.assertFalse(check._upstream_allowed("bsp/boards/product/board.c"))
        self.assertFalse(check._upstream_allowed("middleware/proto/frame.c"))

    def test_raw_string_multiline_comment_is_ignored(self):
        text = 'const char *s = R"x\n/* not a comment */\n)x";\n#include "core/err.h"\n'
        stripped = check._strip_comments(text)
        self.assertIn('#include "core/err.h"', stripped)

    def test_fw_info_linker_assert_scan(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_root = Path(tmp)
            (tmp_root / "sections.ld.inc").write_text(
                'ASSERT(SIZEOF(.fw_info) == 64, ".fw_info")\n', encoding="utf-8"
            )
            for name, text in (("quote", '#include "sections.ld.inc"\n'),
                               ("angle", '#include <sections.ld.inc>\n')):
                path = tmp_root / f"{name}.ld.S"
                path.write_text(text, encoding="utf-8")
                self.assertTrue(check._ld_template_has_fw_info_assert(path))
            cases = (
                ("missing", '/* ASSERT(SIZEOF(.fw_info) == 64, "x") */\n', False),
                ("wrong_size", 'ASSERT(SIZEOF(.fw_info) == 128, "x")\n', False),
            )
            for name, text, expected in cases:
                with self.subTest(name=name):
                    path = tmp_root / f"{name}.ld.S"
                    path.write_text(text, encoding="utf-8")
                    self.assertEqual(check._ld_template_has_fw_info_assert(path), expected)

    def test_dependency_direction_scan(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "CMakeLists.txt").write_text("# tools/foo.py\n", encoding="utf-8")
            (root / "cmake").mkdir()
            (root / "cmake" / "x.cmake").write_text(
                "set(Y \"mytools/foo\")\n"
                "set(Z \"my-tools/bar\")\n"
                "# line tools/foo\n"
                "#[[ tools/foo ]]\n"
                "#[=[ tools/foo ]=]\n"
                "set(C \"keep # tools/foo\")\n",
                encoding="utf-8",
            )
            old_root = check.ROOT
            try:
                check.ROOT = root
                violations = check._dependency_violations()
                self.assertEqual(len(violations), 1)
                self.assertIn("cmake/x.cmake:6:", violations[0])
            finally:
                check.ROOT = old_root

    def test_baseline_version_scan(self):
        good = (
            '# project(keel VERSION 9.9.9)\n'
            'set(KEEL_BASELINE_VERSION "v1.2.3") # synced\n'
            'project(keel VERSION 1.2.3 LANGUAGES C ASM)\n'
        )
        self.assertEqual(check._baseline_violations(good), [])
        mismatch = 'set(KEEL_BASELINE_VERSION "v1.2.3")\nproject(keel VERSION 1.2.4)\n'
        violations = check._baseline_violations(mismatch)
        self.assertEqual(len(violations), 1)
        self.assertIn("1.2.4", violations[0])
        missing = "project(keel VERSION 1.2.3)\n"
        self.assertTrue(any("missing" in v for v in check._baseline_violations(missing)))
        bad_format = 'set(KEEL_BASELINE_VERSION "1.2.3")\nproject(keel VERSION 1.2.3)\n'
        self.assertTrue(any("upstream tag" in v for v in check._baseline_violations(bad_format)))


if __name__ == "__main__":
    unittest.main()
