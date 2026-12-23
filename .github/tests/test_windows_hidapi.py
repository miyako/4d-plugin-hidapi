"""Windows must compile the pinned hidapi source, not link the old prebuilt library."""

import hashlib
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
VENDOR = ROOT / "third_party/hidapi"
NS = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
MINGW = shutil.which("x86_64-w64-mingw32-gcc")
# libusb/hidapi tag hidapi-0.16.0
HASHES = {
    "LICENSE-bsd.txt":
        "30eb1bef29b46f8ba7ab8b416035dbd93cb034a45481dd97815b944284582cd2",
    "LICENSE-gpl3.txt":
        "8ceb4b9ee5adedde47b31e975c1d90c73ad27b6b165a1dcd80c7c545eb65b903",
    "LICENSE-orig.txt":
        "fb5436aa63d1b71a8dfbf74ecaf1a5b4e1ec4df7f80074d11fec99284f69ca5f",
    "LICENSE.txt":
        "7d3b087c34f35d4d538e3bcddd1ff8f66e92f9ef336881999482800ddf840913",
    "hidapi/hidapi.h":
        "027a44f931a4160c40fd4c063ce29cec9032ea8185e54d1b336f58acd92ba7cd",
    "windows/hid.c":
        "65f6190037f71e2667c6a97d16412ac0f4cce9185a80e857c7f72fa6679e82e9",
    "windows/hidapi_cfgmgr32.h":
        "24ff3ec9afe0427b8e6567112109ee8d448d8583e50c9450bfe9c03044f1c7a0",
    "windows/hidapi_descriptor_reconstruct.c":
        "29b9f332bcae585a17657c3b7dcb1ae5a2723a4959b967a02f818c92c1fa21b9",
    "windows/hidapi_descriptor_reconstruct.h":
        "7144a676ef0b51d17fe121bda4a008cef4e2975b023f105a78c77b462e353a99",
    "windows/hidapi_hidclass.h":
        "f71f97ac3841884b54928623f931868735703cfe4b33cdaba77ad32ba189bf6f",
    "windows/hidapi_hidpi.h":
        "19b6de0dc54a1e0ac9668b1fd3a28a604c2062f32c485d46ff40394e7b29e4fb",
    "windows/hidapi_hidsdi.h":
        "d2bf3100b316b1991efc1343a2947b2601b658e9ea45a4e58e653f5e67aa52a7",
    "windows/hidapi_winapi.h":
        "3cece59e59ca7f781b46871cb775a04fbdcf187eda5632f3a0d6ca10e312e17e",
}


class WindowsHidapiTests(unittest.TestCase):
    def test_vendored_source_is_unmodified_release(self):
        actual = {path.relative_to(VENDOR).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                  for path in VENDOR.rglob("*")
                  if path.is_file() and path.name not in ("README.md", ".DS_Store")}
        self.assertEqual(actual, HASHES)

    def test_close_waits_for_pending_read_before_freeing(self):
        source = (VENDOR / "windows/hid.c").read_text(encoding="utf-8")
        body = re.search(r"HID_API_CALL hid_close\(.*?\n}", source, re.S).group()
        cancel = body.index("CancelIoEx(dev->device_handle, &dev->ol)")
        wait = body.index("GetOverlappedResult(dev->device_handle, &dev->ol, &bytes_read, TRUE)")
        self.assertLess(cancel, wait)
        self.assertLess(wait, body.index("free_hid_device(dev)"))

    def test_project_compiles_source_and_does_not_link_prebuilt_library(self):
        project = ET.parse(ROOT / "HIDAPI.vcxproj").getroot()
        compiled = [item.get("Include") for item in project.iterfind(".//m:ClCompile", NS)]
        self.assertEqual(compiled.count("third_party\\hidapi\\windows\\hid.c"), 1)
        self.assertFalse([name for name in compiled if name and "descriptor_reconstruct" in name])
        for item in project.iterfind(".//m:AdditionalDependencies", NS):
            self.assertNotIn("hidapi.lib", item.text.lower().split(";"))

    @unittest.skipUnless(MINGW, "requires the MinGW-w64 cross compiler")
    def test_source_compiles_for_windows(self):
        with tempfile.TemporaryDirectory(prefix="hidapi-win-") as temp:
            result = subprocess.run(
                [MINGW, "-Wall", "-Wextra", "-Werror", "-I", str(VENDOR / "hidapi"),
                 "-I", str(VENDOR / "windows"), "-c", str(VENDOR / "windows/hid.c"),
                 "-o", str(Path(temp) / "hid.o")], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
