# Guest filesystem probe

Build this project with the Open C Streams runtime from the same checkout.
It checks drive-qualified paths, both separators, directory creation and
iteration, file metadata, and single-entry removal. It also exercises narrow
file streams and floating-point `std::to_chars`. It uses a scratch
directory within the probe's private directory on drive E.

```sh
cmake -S probes/filesystem_probe -B .symbian/filesystem-probe -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$SYMBIAN_SDK_PREFIX/cmake/symbian-arm.cmake" \
  -DSYMBIAN_SDK_PREFIX="$SYMBIAN_SDK_PREFIX"
cmake --build .symbian/filesystem-probe
```

Run `.symbian/filesystem-probe/e32/filesystem_probe.exe` on an EKA2 device
or emulator with drive E available. A zero exit code indicates success.
