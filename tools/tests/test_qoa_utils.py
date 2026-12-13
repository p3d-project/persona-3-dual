import struct
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.converters.qoa_utils import _is_native_linux_executable


def elf_header(machine: int) -> bytes:
    header = bytearray(20)
    header[:4] = b"\x7fELF"
    header[5] = 1
    header[18:20] = struct.pack("<H", machine)
    return bytes(header)


class NativeExecutableTests(unittest.TestCase):
    @patch("tools.converters.qoa_utils.platform.machine", return_value="aarch64")
    @patch("tools.converters.qoa_utils.sys.platform", "linux")
    def test_accepts_matching_elf_machine(self, _machine):
        with patch.object(Path, "read_bytes", return_value=elf_header(183)):
            self.assertTrue(_is_native_linux_executable(Path("qoaconv")))

    @patch("tools.converters.qoa_utils.platform.machine", return_value="aarch64")
    @patch("tools.converters.qoa_utils.sys.platform", "linux")
    def test_rejects_elf_for_a_different_machine(self, _machine):
        with patch.object(Path, "read_bytes", return_value=elf_header(62)):
            self.assertFalse(_is_native_linux_executable(Path("qoaconv")))

    @patch("tools.converters.qoa_utils.platform.machine", return_value="aarch64")
    @patch("tools.converters.qoa_utils.sys.platform", "linux")
    def test_rejects_non_elf_binary_on_linux(self, _machine):
        with patch.object(Path, "read_bytes", return_value=b"MZ"):
            self.assertFalse(_is_native_linux_executable(Path("qoaconv")))


if __name__ == "__main__":
    unittest.main()
