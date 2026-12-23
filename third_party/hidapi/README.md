# hidapi 0.16.0 (Windows source)

Unmodified files from [libusb/hidapi](https://github.com/libusb/hidapi), tag
`hidapi-0.16.0`, commit `750c87abb03282a237297052b84522e6bb3c0616`.

`HIDAPI.vcxproj` compiles `windows/hid.c`, which includes
`hidapi_descriptor_reconstruct.c` itself; do not add that file to the project.

This replaces the prebuilt `lib/windows64/hidapi.lib`. In that build,
`hid_close()` could free a device while a timed-out read was still pending, so
Windows could later write to freed memory. Since 0.16.0, `hid_close()` cancels
the read and waits for it to finish first.

To update, replace every file from one upstream release tag, then update this
file and the hashes in `.github/tests/test_windows_hidapi.py`.
