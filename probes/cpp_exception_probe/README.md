# Guest C++ exception probe

Build this project with the EKA2 SDK built from the same checkout. The probe
throws a type derived from `std::exception` across source files, checks that
unwinding executes a destructor, and catches `std::runtime_error` through its
base class. The process returns zero only when both checks pass.

```sh
cmake -S probes/cpp_exception_probe -B .symbian/cpp-exception-probe -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$SYMBIAN_SDK_PREFIX/cmake/symbian-arm.cmake" \
  -DSYMBIAN_SDK_PREFIX="$SYMBIAN_SDK_PREFIX"
cmake --build .symbian/cpp-exception-probe
```

Run `.symbian/cpp-exception-probe/e32/cpp_exception_probe.exe` in a compatible
EKA2 emulator and check its native exit reason.
