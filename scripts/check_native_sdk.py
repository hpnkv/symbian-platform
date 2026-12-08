"""Builds GUI and shared-startup E32 images from a Python-free SDK."""

import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

CMAKE = """cmake_minimum_required(VERSION 3.28)
project(hello_time LANGUAGES CXX ASM)
include(SymbianApp)
symbian_add_executable(hello_time app.cc)
target_link_libraries(hello_time PRIVATE
  Symbian::AbseilStatusOr Symbian::Stackless
  Symbian::WindowServer Symbian::Gdi)
target_compile_definitions(hello_time PRIVATE SYMBIAN_ENABLE_ABSEIL_STATUS=1
  SYMBIAN_ENABLE_TIMER_TASKS=1)
set(modern_cpp "${SYMBIAN_SDK_PREFIX}/cmake/modern_cpp.h")
target_compile_options(hello_time PRIVATE
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include \\"${modern_cpp}\\">")
target_link_options(hello_time PRIVATE --gc-sections)
symbian_publish_executable(hello_time UID3 0xe0000830)
"""


STARTUP_CMAKE = """
symbian_add_executable(startup_check startup_check.cc)
target_link_libraries(startup_check PRIVATE Symbian::Runtime)
target_link_options(startup_check PRIVATE --gc-sections)
symbian_publish_executable(startup_check UID3 0xe0000831)
"""

STARTUP_SOURCE = """#include <string>
#include <vector>

namespace {
const std::string label = "native SDK startup";
}

int main() {
  const std::vector<int> values = {3, 5, 8};
  if (label != "native SDK startup" || values.size() != 3) {
    return 1;
  }
  return values[0] + values[1] == values[2] ? 0 : 2;
}
"""

LEGACY_CMAKE = """cmake_minimum_required(VERSION 3.28)
project(older_eka2 LANGUAGES CXX ASM)
include(SymbianApp)
symbian_add_executable(older_eka2 main.cc)
target_link_libraries(older_eka2 PRIVATE Symbian::LegacyEka2 Symbian::Threads
  Symbian::AbseilStatusOr)
symbian_publish_executable(older_eka2 UID3 0xe0000839)
symbian_add_executable(older_sdl2 sdl2.cc)
target_link_libraries(older_sdl2 PRIVATE Symbian::PortableSdl2)
symbian_publish_executable(older_sdl2 UID3 0xe000083a)
symbian_add_executable(older_sdl3 sdl3.cc)
target_link_libraries(older_sdl3 PRIVATE Symbian::PortableSdl3)
symbian_publish_executable(older_sdl3 UID3 0xe000083b)
"""

LEGACY_SOURCE = """#include <atomic>
#include <sstream>
#include <thread>
#include "absl/strings/str_format.h"
#include "symbian/api/text/utf8.h"

static_assert(!_LIBCPP_HAS_FILESYSTEM);

std::atomic<int> initialized{0};
int Local() {
  static int value = [] { initialized.fetch_add(1); return 7; }();
  return value;
}
int main() {
  int worker = 0;
  std::thread thread([&] { worker = Local(); });
  int main_value = Local();
  thread.join();
  std::ostringstream text;
  text << worker + main_value;
  auto wide = symbian::api::text::Utf8ToUtf16("\\xC3\\xA9");
  return initialized.load() == 1 && text.str() == "14" &&
         absl::StrFormat("%s %d", "n", 14) == "n 14" && wide.ok() &&
         *wide == u"\\xE9" ? 0 : 1;
}
"""

SDL2_SOURCE = """#include "SDL.h"
int main() {
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    return 1;
  }
  SDL_Quit();
  return 0;
}
"""

SDL3_SOURCE = """#include "SDL3/SDL.h"
int main() {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    return 1;
  }
  SDL_Quit();
  return 0;
}
"""

QT_CMAKE = """
symbian_add_executable(qt_check qt_check.cc)
target_link_libraries(qt_check PRIVATE Symbian::Runtime Symbian::QtGui)
symbian_publish_executable(qt_check UID3 0xe0000832)
"""

GL_CMAKE = """
add_subdirectory(gl_source)
"""

ZLIB_CMAKE = """
symbian_add_executable(zlib_check zlib_check.cc ui.cc)
target_link_libraries(zlib_check PRIVATE Symbian::PortableZlib
  Symbian::WindowServer Symbian::Gdi)
symbian_publish_executable(zlib_check UID3 0xe0000834)
symbian_add_executable(png_check png_check.cc ui.cc)
target_link_libraries(png_check PRIVATE Symbian::PortablePng
  Symbian::WindowServer Symbian::Gdi)
symbian_publish_executable(png_check UID3 0xe0000835)
symbian_add_executable(jpeg_check jpeg_check.cc ui.cc)
target_link_libraries(jpeg_check PRIVATE Symbian::PortableJpeg
  Symbian::WindowServer Symbian::Gdi)
symbian_publish_executable(jpeg_check UID3 0xe0000836)
symbian_add_executable(freetype_check freetype_check.cc ui.cc)
target_link_libraries(freetype_check PRIVATE Symbian::PortableFreeType
  Symbian::WindowServer Symbian::Gdi)
symbian_publish_executable(freetype_check UID3 0xe0000837)
"""

EKA1_CMAKE = """cmake_minimum_required(VERSION 3.28)
project(eka1_check LANGUAGES CXX ASM)
include(SymbianPic)
symbian_add_executable(eka1_check main.cc)
target_link_libraries(eka1_check PRIVATE Symbian::Eka1EUser)
symbian_publish_executable(eka1_check UID3 0xe0000833)
"""

EKA1_SOURCE = """extern "C" void* Alloc(int size) asm("Alloc__4Useri");
extern "C" void Free(void* data) asm("Free__4UserPv");

int main() {
  void* allocation = Alloc(16);
  if (allocation == nullptr) {
    return -4;
  }
  Free(allocation);
  return 0;
}
"""


def write_example(directory: Path, root: Path) -> None:
    """Includes a complete GUI application's owned source in the archive."""
    directory.mkdir(parents=True)
    for name in ("app.cc",):
        shutil.copy2(
            root / "symbian/project/templates" / name, directory / name
        )
    (directory / "CMakeLists.txt").write_text(CMAKE)
    (directory / "README.md").write_text(
        "# Build the native GUI example\n\n"
        "From the extracted SDK directory:\n\n```sh\n"
        "bin/cmake -S examples/hello_time -B build/hello_time -G Ninja "
        '-DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/symbian-arm.cmake" '
        '-DSYMBIAN_SDK_PREFIX="$PWD" '
        '-DCMAKE_MAKE_PROGRAM="$PWD/bin/ninja"\n'
        "bin/cmake --build build/hello_time\n```\n\n"
        "The output contains `e32/hello_time.exe` and its debug ELF. Add "
        "`-DSYMBIAN_TARGET_ARCH=armv5t` to select ARMv5T. "
        "This is an EKA2 application; compatible system DLLs must be supplied "
        "by the device firmware. Use the installed `symbian-platform` Python "
        "package to package, sign, stage, and run it.\n"
    )


def check(sdk: Path) -> None:
    """Moves the SDK before building both targets with only bundled tools."""
    with tempfile.TemporaryDirectory(prefix="native SDK relocation ") as d:
        root = Path(d)
        moved = root / "SDK with spaces"
        shutil.copytree(sdk, moved, symlinks=True)
        # Build another main() target through the same SDK startup machinery.
        example = moved / "examples/hello_time"
        (example / "startup_check.cc").write_text(STARTUP_SOURCE)
        shutil.copyfile(
            moved / "examples/qt_app_classic/app.cc", example / "qt_check.cc"
        )
        shutil.copytree(moved / "examples/gl_app", example / "gl_source")
        shutil.copyfile(
            moved / "examples/zlib_app_classic/main.cc",
            example / "zlib_check.cc",
        )
        for name in ("ui.h", "ui.cc"):
            shutil.copyfile(
                moved / "examples/zlib_app_classic" / name,
                example / name,
            )
        shutil.copyfile(
            moved / "examples/png_app_classic/main.cc",
            example / "png_check.cc",
        )
        shutil.copyfile(
            moved / "examples/jpeg_app_classic/main.cc",
            example / "jpeg_check.cc",
        )
        shutil.copyfile(
            moved / "examples/freetype_app_classic/main.cc",
            example / "freetype_check.cc",
        )
        with (example / "CMakeLists.txt").open("a") as cmake:
            cmake.write(STARTUP_CMAKE + QT_CMAKE + GL_CMAKE + ZLIB_CMAKE)
        eka1 = root / "eka1 application"
        eka1.mkdir()
        (eka1 / "CMakeLists.txt").write_text(EKA1_CMAKE)
        (eka1 / "main.cc").write_text(EKA1_SOURCE)
        (eka1 / "symbian.toml").write_text(
            '[project]\nkind = "e32-eka1-import"\n'
        )
        legacy = root / "older EKA2 application"
        legacy.mkdir()
        (legacy / "CMakeLists.txt").write_text(LEGACY_CMAKE)
        (legacy / "main.cc").write_text(LEGACY_SOURCE)
        (legacy / "sdl2.cc").write_text(SDL2_SOURCE)
        (legacy / "sdl3.cc").write_text(SDL3_SOURCE)
        env = {
            key: value
            for key, value in os.environ.items()
            if key
            not in (
                "SYMBIAN_LLVM_BIN",
                "LD_LIBRARY_PATH",
                "DYLD_LIBRARY_PATH",
                "CMAKE_PREFIX_PATH",
                "SYMBIAN_APP_SDK",
                "SYMBIAN_SDK_MANIFEST",
            )
        }
        env["PATH"] = f"{moved / 'bin'}:/usr/bin:/bin"
        env["HOME"] = str(root)
        env["XDG_CONFIG_HOME"] = str(root / "config")
        for architecture in ("armv5t", "armv6"):
            build = root / architecture
            subprocess.run(
                [
                    str(moved / "bin/cmake"),
                    "-S",
                    str(moved / "examples/hello_time"),
                    "-B",
                    str(build),
                    "-G",
                    "Ninja",
                    "-DCMAKE_TOOLCHAIN_FILE="
                    + str(moved / "cmake/symbian-arm.cmake"),
                    f"-DSYMBIAN_SDK_PREFIX={moved}",
                    f"-DSYMBIAN_TARGET_ARCH={architecture}",
                    f"-DCMAKE_MAKE_PROGRAM={moved / 'bin/ninja'}",
                ],
                env=env,
                check=True,
                timeout=120,
            )
            subprocess.run(
                [str(moved / "bin/cmake"), "--build", str(build)],
                env=env,
                check=True,
                timeout=180,
            )
            for name in (
                "hello_time",
                "startup_check",
                "qt_check",
                "gl_app",
                "zlib_check",
                "png_check",
                "jpeg_check",
                "freetype_check",
            ):
                image_dir = (
                    build / "gl_source/e32"
                    if name == "gl_app"
                    else build / "e32"
                )
                image = (image_dir / f"{name}.exe").read_bytes()
                if image[16:20] != b"EPOC":
                    raise RuntimeError(f"Missing E32 signature in {name}")
        legacy_build = root / "older EKA2 build"
        subprocess.run(
            [
                str(moved / "bin/cmake"),
                "-S",
                str(legacy),
                "-B",
                str(legacy_build),
                "-G",
                "Ninja",
                f"-DCMAKE_TOOLCHAIN_FILE={moved}/cmake/symbian-arm.cmake",
                f"-DSYMBIAN_SDK_PREFIX={moved}",
                "-DSYMBIAN_TARGET_ARCH=armv5t",
                "-DSYMBIAN_RUNTIME_LEGACY_EKA2=ON",
                f"-DCMAKE_MAKE_PROGRAM={moved}/bin/ninja",
            ],
            env=env,
            check=True,
            timeout=120,
        )
        subprocess.run(
            [str(moved / "bin/cmake"), "--build", str(legacy_build)],
            env=env,
            check=True,
            timeout=180,
        )
        for name in ("older_eka2", "older_sdl2", "older_sdl3"):
            if (legacy_build / "e32" / f"{name}.exe").read_bytes()[
                16:20
            ] != b"EPOC":
                raise RuntimeError(f"Missing E32 signature in {name}")
        eka1_build = root / "eka1 build"
        subprocess.run(
            [
                str(moved / "bin/cmake"),
                "-S",
                str(eka1),
                "-B",
                str(eka1_build),
                "-G",
                "Ninja",
                f"-DCMAKE_TOOLCHAIN_FILE={moved}/cmake/symbian-arm.cmake",
                f"-DSYMBIAN_SDK_PREFIX={moved}",
                "-DSYMBIAN_TARGET_ARCH=armv5t",
                f"-DCMAKE_MAKE_PROGRAM={moved}/bin/ninja",
            ],
            env=env,
            check=True,
            timeout=120,
        )
        subprocess.run(
            [str(moved / "bin/cmake"), "--build", str(eka1_build)],
            env=env,
            check=True,
            timeout=180,
        )
        eka1_image = eka1_build / "e32/eka1_check.exe"
        if eka1_image.read_bytes()[16:20] != b"EPOC":
            raise RuntimeError("Missing E32 signature in EKA1 image")
        for tool in ("clang-scan-deps", "llvm-ar", "rcomp", "uidcrc"):
            # These helpers have different help exit conventions. A missing
            # dynamic loader or executable is a failure regardless of that.
            result = subprocess.run(
                [str(moved / "bin" / tool), "--help"],
                env=env,
                capture_output=True,
                timeout=15,
            )
            if result.returncode < 0 or result.returncode in (126, 127):
                raise RuntimeError(f"Bundled helper cannot run: {tool}")
    print(
        "Relocated native SDK: ARMv5T and ARMv6 GUI, Qt, GL, zlib, PNG and "
        "shared-startup E32 builds, ARMv5T legacy runtime and SDL2/SDL3 "
        "builds, plus ARMv5T EKA1 imports, passed"
    )


def main() -> None:
    """Checks a assembled SDK without importing its Python bindings."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk", type=Path)
    check(parser.parse_args().sdk.resolve())


if __name__ == "__main__":
    main()
