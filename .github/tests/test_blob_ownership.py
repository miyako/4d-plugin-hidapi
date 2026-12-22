"""Exercise BLOB ownership through the actual SDK and HID command wrappers."""

import os
from pathlib import Path
import platform
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


@unittest.skipUnless(platform.system() == "Darwin", "native SDK harness requires macOS")
class BlobOwnershipTests(unittest.TestCase):
    def test_blob_commands(self):
        with tempfile.TemporaryDirectory(prefix="hidapi-blob-") as temp:
            out = Path(temp)
            flags = ["-g", "-O1", "-fsanitize=address,undefined",
                     "-fno-omit-frame-pointer", "-ffunction-sections",
                     "-I", str(ROOT), "-I", str(ROOT / "include"),
                     "-I", str(ROOT / "4D Plugin API"),
                     "-I", str(ROOT / "4D Plugin API/Classes"), "-I", str(ROOT / "support")]
            commands = [
                ["xcrun", "clang", "-Wno-int-conversion", *flags, "-c",
                 str(ROOT / "4D Plugin API/4DPluginAPI.c"), "-o", str(out / "sdk.o")],
                ["xcrun", "clang++", "-std=c++11", *flags, "-x", "objective-c++",
                 str(ROOT / ".github/tests/blob_ownership.cpp"),
                 str(ROOT / "4DPlugin-HIDAPI.cpp"),
                 str(ROOT / "support/4DPlugin-JSON.cpp"),
                 str(ROOT / "4D Plugin API/Classes/ARRAY_TEXT.cpp"),
                 str(ROOT / "4D Plugin API/Classes/C_TEXT.cpp"),
                 str(ROOT / "4D Plugin API/Classes/C_LONGINT.cpp"),
                 str(ROOT / "4D Plugin API/Classes/C_BLOB.cpp"),
                 "-x", "none", str(out / "sdk.o"), "-Wl,-dead_strip",
                 "-framework", "Cocoa", "-framework", "CoreFoundation",
                 "-framework", "CoreGraphics", "-o", str(out / "blob")],
                [str(out / "blob")],
            ]
            for command in commands:
                result = subprocess.run(command, capture_output=True, text=True,
                                        env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0",
                                             "UBSAN_OPTIONS": "halt_on_error=1"})
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
