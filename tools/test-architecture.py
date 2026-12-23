"""Boundary checks with small in-memory trees independent of the current inventory."""
import unittest

from check_architecture import audit


class ArchitectureTest(unittest.TestCase):
    def assert_rejected(self, files, reason):
        errors, _, _ = audit(files)
        self.assertIn(reason, "\n".join(errors))

    def test_allowed_directions(self):
        files = {
            "core/include/basalt/card.hpp": "#include <array>",
            "ui/include/basalt/pixel_ui.hpp": '#include "basalt/card.hpp"',
            "ui/src/render.cpp": '#include "teide_asset.hpp"\n#include "render_internal.hpp"',
            "ui/src/render_internal.hpp": "#include <basalt/pixel_ui.hpp>",
            "firmware/main.cpp": '#include "esp_log.h"\n#include "basalt/pixel_ui.hpp"',
            "simulator/main.cpp": '#include <windows.h>\n#include "basalt/card.hpp"',
            "tests/unit.cpp": '#include "../ui/src/render_internal.hpp"',
        }
        errors, edges, external = audit(files)
        self.assertEqual(errors, [])
        self.assertEqual(edges, {("ui", "ui"): 2, ("ui", "core"): 1,
                                 ("firmware", "ui"): 1, ("simulator", "core"): 1})
        self.assertEqual(external, {"array", "teide_asset.hpp", "esp_log.h", "windows.h"})

    def test_reverse_and_cross_platform(self):
        for origin, target, name in (
            ("core/src/a.cpp", "ui/include/basalt/view.hpp", "basalt/view.hpp"),
            ("simulator/src/a.cpp", "firmware/main/device.hpp", "../../firmware/main/device.hpp"),
            ("firmware/main/a.cpp", "simulator/src/demo.hpp", "../../simulator/src/demo.hpp"),
            ("ui/src/a.cpp", "tests/mock.hpp", "../../tests/mock.hpp"),
        ):
            with self.subTest(origin=origin):
                self.assert_rejected({origin: f'# include "{name}"', target: ""},
                                     f"{origin}: forbidden dependency on {target}")

    def test_no_private_header_leak(self):
        for path in ("ui/include/basalt/view.hpp", "simulator/src/main.cpp"):
            with self.subTest(path=path):
                self.assert_rejected({path: '#include "ui/src/render_internal.hpp"',
                                      "ui/src/render_internal.hpp": ""}, "private dependency")

    def test_shared_platform_leaks_and_generated_header(self):
        for name in ("windows.h", "driver/gpio.h", "freertos/task.h", "teide_asset.hpp"):
            with self.subTest(name=name):
                self.assert_rejected({"core/src/x.cpp": f'#include <{name}>'},
                                     "unreviewed shared dependency")
        self.assert_rejected({"ui/include/basalt/view.hpp": '#include "teide_asset.hpp"'},
                             "unreviewed shared dependency")

    def test_cycle_including_conditional_edge(self):
        self.assert_rejected({
            "core/a.hpp": '#ifdef LOCAL\n#include "b.hpp"\n#endif',
            "core/b.hpp": '#include "c.hpp"',
            "core/c.hpp": '#include "a.hpp"',
        }, "include cycle")
        self.assert_rejected({"core/a.hpp": '#include "a.hpp"'}, "include cycle")

    def test_comments_continuations_and_macros(self):
        source = '/*\n#include <windows.h>\n*/\n// #include "bad.hpp"\n#include <array>'
        self.assertEqual(audit({"core/src/main.cpp": source})[0], [])
        self.assert_rejected({"core/x.cpp": "#/**/include \\\n<windows.h>"}, "windows.h")
        self.assert_rejected({"core/x.cpp": "#include PLATFORM_HEADER"}, "nonliteral")


if __name__ == "__main__":
    unittest.main()
