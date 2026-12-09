"""The range-to-int_size rule of gen_nanopb.py.

    python tools/test_gen_nanopb.py
"""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from devicecontract.schema import IntRange  # noqa: E402
from gen_nanopb import _int_size_line  # noqa: E402


def size(signed: bool, low, high):
    line = _int_size_line(IntRange("m", "f", signed, low, high))
    return line.split("int_size:")[1] if line else None


class IntSize(unittest.TestCase):
    def test_a_signed_field_needs_a_signed_width(self):
        self.assertEqual(size(True, 0, 127), "IS_8")
        self.assertEqual(size(True, 0, 128), "IS_16")
        self.assertEqual(size(True, 0, 255), "IS_16")
        self.assertEqual(size(True, -128, 127), "IS_8")
        self.assertEqual(size(True, -129, 0), "IS_16")
        self.assertEqual(size(True, -2147483648, 2147483647), "IS_32")
        self.assertIsNone(size(True, -2147483649, 0))

    def test_an_unsigned_field_an_unsigned_width(self):
        self.assertEqual(size(False, 0, 255), "IS_8")
        self.assertEqual(size(False, 0, 256), "IS_16")
        self.assertEqual(size(False, 0, 65535), "IS_16")
        self.assertEqual(size(False, 0, 65536), "IS_32")
        self.assertIsNone(size(False, 0, 4294967296))

    def test_an_open_range_keeps_the_full_size(self):
        self.assertIsNone(size(True, None, 10))
        self.assertIsNone(size(True, 0, None))


if __name__ == "__main__":
    unittest.main()
