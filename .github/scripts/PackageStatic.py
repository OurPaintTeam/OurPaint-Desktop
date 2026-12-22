#!/usr/bin/env python3
"""Stage and inspect static desktop artifacts without launching the applications."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile


def run(*command):
    return subprocess.check_output(command, text=True, stderr=subprocess.STDOUT)


def inspect_binary(binary):
    if os.name == "nt":
        report = run("objdump", "-p", str(binary))
        libraries = re.findall(r"DLL Name:\s*(\S+)", report)
        if not libraries:
            raise RuntimeError(f"No PE imports found: {binary}")
        system = Path(os.environ["SystemRoot"]) / "System32"
        external = [name for name in libraries if not name.lower().startswith(("api-ms-", "ext-ms-"))
                    and not (system / name).is_file()]
    else:
        report = run("readelf", "-d", str(binary))
        libraries = re.findall(r"\(NEEDED\).*?\[(.*?)\]", report)
        external = [name for name in libraries if name.startswith(("libQt", "libstdc++", "libgcc_s"))]
    if external:
        raise RuntimeError(f"Unexpected shared libraries in {binary.name}: {external}")
    if binary.stem == "OurPaint":
        plugin = "QWindowsIntegrationPlugin" if os.name == "nt" else "QXcbIntegrationPlugin"
        symbols = run("nm", "--defined-only", "--demangle", str(binary))
        if f"qt_static_plugin_{plugin}()" not in symbols:
            raise RuntimeError(f"Missing static Qt platform plugin in {binary.name}: {plugin}")
    return "\n".join(libraries) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--qt-prefix", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[2]
    build, output = args.build_dir.resolve(), args.output_dir.resolve()
    cache = (build / "CMakeCache.txt").read_text()
    if "OURPAINT_REQUIRE_STATIC_QT:BOOL=ON" not in cache or "CMAKE_BUILD_TYPE:STRING=Release" not in cache:
        raise RuntimeError("A Release build with OURPAINT_REQUIRE_STATIC_QT=ON is required.")
    commit = run("git", "-C", str(source), "rev-parse", "HEAD").strip()
    submodules = run("git", "-C", str(source), "submodule", "status", "--recursive")
    platform, extension = ("windows", ".exe") if os.name == "nt" else ("linux", "")
    sdk = (args.qt_prefix / "STATIC-SDK.txt").read_text()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ourpaint-static-") as temporary:
        for client in ("qt", "imgui"):
            name = f"OurPaint-{commit[:8]}-{platform}-x64-{client}-static"
            root = Path(temporary) / name
            root.mkdir()
            binary_name = "OurPaint" if client == "qt" else "ourpaint_imgui"
            binary = root / f"{binary_name}{extension}"
            shutil.copy2(build / f"src/app/ourpaint_{client}" / binary.name, binary)
            imports = inspect_binary(binary)
            subprocess.run(["strip", "--strip-unneeded", str(binary)], check=True)
            shutil.copytree(source / "src/render/shaders", root / "shaders",
                            ignore=shutil.ignore_patterns("*.h", "*.cc", "*.cpp"))
            shutil.copytree(source / "third_party/fonts/B612", root / "fonts/B612")
            if client == "imgui":
                shutil.copytree(source / "src/app/ourpaint_imgui/icons", root / "icons")
            shutil.copy2(source / "LICENSE", root / "LICENSE")
            shutil.copytree(args.qt_prefix / "licenses", root / "licenses/Qt")
            for dependency in ("DCM", "DCM/math", "UI", "glfw", "imgui", "nanosvg"):
                for license_file in (source / "third_party" / dependency).glob("LICENSE*"):
                    destination = root / "licenses" / dependency
                    destination.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(license_file, destination / license_file.name)
            dependency_licenses = {
                "eigen": ("COPYING.MPL2", "COPYING.BSD"),
                "json": ("LICENSE.MIT",),
                "zlib": ("LICENSE",),
                "freetype": ("LICENSE.TXT", "docs/FTL.TXT", "docs/GPLv2.TXT"),
                "glm": ("copying.txt",),
            }
            for dependency, names in dependency_licenses.items():
                destination = root / "licenses" / dependency
                destination.mkdir(parents=True)
                for filename in names:
                    license_file = build / "_deps" / f"{dependency}-src" / filename
                    shutil.copy2(license_file, destination / license_file.name)
            shutil.copy2(source / "tools/release/licenses/tinynurbs.txt", root / "licenses/tinynurbs.txt")
            (root / "BUILD-INFO.txt").write_text(
                f"Source: {commit}\nEdition: {client}\nStatic Qt SDK:\n{sdk}\nSubmodules:\n{submodules}"
            )
            (root / "SYSTEM-DEPENDENCIES.txt").write_text(imports)
            (root / "README.txt").write_text(
                "Extract the entire archive and run OurPaint.cmd or ./OurPaint.sh.\n"
                "Qt is linked statically. Keep shaders, fonts and icons beside the executable.\n"
                "Linux requires Ubuntu 24.04 or compatible, X11/XWayland, desktop libraries and OpenGL 3.3 drivers.\n"
                "Windows requires Windows 10 x64 or later and OpenGL 3.3 drivers.\n"
                "Compilation and binary imports were checked. Applications and tests were not run.\n"
            )
            if os.name == "nt":
                launcher = '@echo off\n' + ('cd /d "%~dp0"\n' if client == 'imgui' else '')
                (root / "OurPaint.cmd").write_text(launcher + f'"%~dp0{binary.name}" %*\n')
            else:
                launcher = root / "OurPaint.sh"
                launcher.write_text('#!/bin/sh\nset -eu\nAPP_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\n'
                                    + ('cd "$APP_DIR"\n' if client == 'imgui' else '')
                                    + f'exec "$APP_DIR/{binary.name}" "$@"\n')
                launcher.chmod(0o755)
            archive = output / f"{name}.zip"
            with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as zipped:
                for file in sorted(root.rglob("*")):
                    if file.is_file():
                        zipped.write(file, file.relative_to(root.parent))
            print(f"Packaged {archive}", flush=True)
    checksums = []
    for archive in sorted(output.glob("*.zip")):
        with archive.open("rb") as stream:
            checksums.append(f"{hashlib.file_digest(stream, 'sha256').hexdigest()}  {archive.name}\n")
    (output / "SHA256SUMS.txt").write_text("".join(checksums))


if __name__ == "__main__":
    main()
