"""Sanity checks for the review estimates. These do not assert project size."""
import unittest

from cpp_metrics import definitions


class MetricsTest(unittest.TestCase):
    def test_scoped_function(self):
        sample = """namespace basalt {
struct Session {
    bool check(int n, bool ready) const noexcept {
        if (n && ready) { return true; }
        return false;
    }
};
}
"""
        self.assertEqual(list(definitions(sample)), [
            ("function", "check", 3, 4, 3, 1, 2),
            ("class", "Session", 2, 6, 0, 0, 0),
        ])

    def test_noise_and_declarations(self):
        sample = """
enum class State { on, off };
void action();
void reset() {
    // if (foo) { }
    const char *s = "/* ? */";
    /* } while (...) */
}
"""
        self.assertEqual(list(definitions(sample)), [
            ("function", "reset", 4, 5, 1, 0, 0),
        ])


if __name__ == "__main__":
    unittest.main()
