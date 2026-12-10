"""Checks the host release matrix before publishing distributions."""

import argparse
import itertools
import tarfile
from pathlib import Path

from packaging.utils import parse_wheel_filename

HOSTS = (
    ("linux", "x86_64", "manylinux_2_28_x86_64"),
    ("linux", "aarch64", "manylinux_2_28_aarch64"),
    ("macos", "x86_64", "macosx_15_0_x86_64"),
    ("macos", "arm64", "macosx_15_0_arm64"),
)
PYTHONS = ("cp311", "cp312", "cp313", "cp314")


def check(dist: Path, assets: Path, version: str) -> None:
    """Rejects missing, duplicate or incorrectly versioned release payloads."""
    expected = set(itertools.product(PYTHONS, (h[2] for h in HOSTS)))
    actual = set()
    wheels = list(dist.glob("*.whl"))
    if len(wheels) != len(expected):
        raise ValueError(f"Expected 16 wheels, found {len(wheels)}")
    for wheel in wheels:
        name, wheel_version, _, tags = parse_wheel_filename(wheel.name)
        if name != "symbian-platform" or str(wheel_version) != version:
            raise ValueError(f"Unexpected distribution: {wheel.name}")
        matches = {
            (tag.interpreter, tag.platform)
            for tag in tags
            if tag.abi == tag.interpreter
        } & expected
        if len(matches) != 1 or actual & matches:
            raise ValueError(f"Unexpected or duplicate wheel: {wheel.name}")
        actual.update(matches)
    if actual != expected:
        raise ValueError(f"Missing wheel targets: {expected - actual}")
    archives = {
        dist
        / f"symbian_platform-{version}.tar.gz": (
            f"symbian_platform-{version}/VERSION",
            f"symbian_platform-{version}/cpp/python/CMakeLists.txt",
            f"symbian_platform-{version}/cpp/symbian/concurrency/upstream/cpp/thread/thread/fiber.h",
        ),
        assets
        / f"symbian-source-{version}.tar.gz": (
            f"symbian-{version}/VERSION",
            f"symbian-{version}/LICENSE",
            f"symbian-{version}/CMakeLists.txt",
        ),
    }
    for system, arch, _ in HOSTS:
        archives[assets / f"symbian-host-{version}-{system}-{arch}.tar.gz"] = (
            "./bin/symbian-native",
            "./lib/cmake/SymbianHost/SymbianHostConfig.cmake",
            "./share/symbian/LICENSE",
            "./share/symbian/VERSION",
        )
        archives[assets / f"symbian-sdk-{version}-{system}-{arch}.tar.gz"] = (
            "./VERSION",
            "./sdk.json",
            "./bin/clang++",
            "./bin/ld.lld",
            "./bin/llvm-ar",
            "./bin/llvm-ranlib",
            "./bin/llvm-nm",
            "./bin/llvm-dwarfdump",
            "./bin/clang-scan-deps",
            "./bin/symbian-native",
            "./bin/rcomp",
            "./bin/uidcrc",
            "./bin/cmake",
            "./bin/ninja",
            "./cmake/SymbianApp.cmake",
            "./cmake/SymbianSdk.cmake",
            "./cmake/SymbianPlatform.cmake",
            "./cmake/SymbianGraphics.cmake",
            "./cmake/modern_cpp.h",
            "./cmake/native_cpp_compat.h",
            "./cmake/exe_startup.S",
            "./cmake/exe_image.ld",
            "./cmake/eka1_startup.S",
            "./cmake/eka1_import_image.ld",
            "./proxies/euser-eka1/euser.dso",
            "./proxies/estlib-legacy/estlib.dso",
            "./lib/armv5t/libsymbian_guest_runtime_legacy_eka2.a",
            "./include/legacy-config/__config_site",
            "./include/symbian/api/text/utf8.h",
            *(
                f"./lib/{target}/libsymbian_portable_{sdl}.a"
                for target in ("armv5t", "armv6")
                for sdl in ("sdl2", "sdl3")
            ),
            "./proxies/qtcore/qtcore.dso",
            "./proxies/qtgui/qtgui.dso",
            "./include/qt4/QtCore/qglobal.h",
            "./proxies/libglesv1_cm/libglesv1_cm.dso",
            "./proxies/libglesv2/libglesv2.dso",
            "./proxies/libegl/libegl.dso",
            "./include/graphics/GLES/gl.h",
            "./include/graphics/GLES2/gl2.h",
            "./include/graphics/EGL/egl.h",
            "./include/graphics/KHR/khrplatform.h",
            "./share/symbian/runtime/startup.S",
            "./share/symbian/runtime/startup.cc",
            "./share/symbian/runtime/image.ld",
            "./host/lib/cmake/SymbianHost/SymbianHostConfig.cmake",
            "./licenses/Symbian-Apache-2.0.txt",
            "./examples/hello_time/CMakeLists.txt",
            "./examples/qt_app_classic/app.cc",
            "./examples/qt_app_classic/CMakeLists.txt",
            "./examples/qt_app_classic/symbian.toml",
            "./examples/gl_app/app.cc",
            "./examples/gl_app/CMakeLists.txt",
            "./examples/gl_app/symbian.toml",
            "./examples/gl_app/cube.cc",
            "./examples/gl_app/cube.h",
            "./examples/gl_app/exit_button.cc",
            "./examples/gl_app/exit_button.h",
            "./examples/gl_app/renderer.cc",
            "./examples/gl_app/renderer.h",
            "./examples/gl_app/shader.cc",
            "./examples/gl_app/shader.h",
            "./examples/gl_app/application.cc",
            "./examples/gl_app/application.h",
            "./examples/gl_app/shaders.h.in",
            "./examples/gl_app/shaders/cube.vert",
            "./examples/gl_app/shaders/cube.frag",
            "./examples/gl_app/shaders/exit_button.vert",
            "./examples/gl_app/shaders/exit_button.frag",
            *(
                f"./examples/{app}/{file}"
                for app in ("qt_app_classic", "gl_app")
                for file in (
                    "sdk.cmake",
                    "sdk-run",
                    "sdk-debug",
                    "symbian-project.json",
                    ".idea/runConfigurations/Standalone_Run.xml",
                    ".idea/runConfigurations/Standalone_Debug.xml",
                )
            ),
            *(
                f"./lib/{target}/lib{component}.a"
                for target in ("armv5t", "armv6")
                for component in (
                    "symbian_guest_runtime",
                    "symbian_http",
                    "symbian_api_tls",
                    "symbian_api_websocket",
                )
            ),
        )
    for archive, required in archives.items():
        with tarfile.open(archive) as stream:
            members = set(stream.getnames())
            missing = set(required) - members
            if missing:
                raise ValueError(f"{archive.name}: missing {missing}")
            if any(Path(member).name.startswith("._") for member in members):
                raise ValueError(f"{archive.name}: unexpected macOS metadata")
            if archive.name.startswith("symbian-sdk-"):
                forbidden = {
                    member
                    for member in members
                    if member.startswith(("./lib/python/", "./bin/python"))
                    or member.endswith(
                        ("/digests.json", "/host-dependencies.json")
                    )
                }
                if forbidden:
                    raise ValueError(
                        f"{archive.name}: unexpected Python/provenance payload"
                    )
            version_path = next(p for p in required if p.endswith("VERSION"))
            contents = stream.extractfile(version_path)
            if contents is None or contents.read().decode().strip() != version:
                raise ValueError(f"{archive.name}: incorrect VERSION")
    print(f"Verified {len(wheels)} wheels and {len(archives)} archives")


def main() -> None:
    """Validates staged artifacts with the repository's release version."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dist", type=Path, default=Path("dist"))
    parser.add_argument("--assets", type=Path, default=Path("release-assets"))
    parser.add_argument("--version", required=True)
    args = parser.parse_args()
    check(args.dist, args.assets, args.version)


if __name__ == "__main__":
    main()
