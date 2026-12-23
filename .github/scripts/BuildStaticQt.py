#!/usr/bin/env python3
"""Build the pinned static Qt SDK used by the desktop CI."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

VERSION = "6.10.0"
SOURCES = {
    "qtbase": "ead4623bcb54a32257c5b3e3a5aec6d16ec96f4cda58d2e003f5a0c16f72046d",
    "qtsvg": "5ed2c0e04d5e73ff75c2a2ed92db5dc1788ba70f704fc2b71bc21644beda2533",
    "qttools": "d86d5098cf3e3e599f37e18df477e65908fc8f036e10ea731b3469ec4fdbd02a",
}


def download_source(module, work):
    name = f"{module}-everywhere-src-{VERSION}"
    archive = work / f"{name}.tar.xz"
    series = VERSION.rsplit(".", 1)[0]
    url = f"https://download.qt.io/archive/qt/{series}/{VERSION}/submodules/{archive.name}"
    print(f"Downloading {url}", flush=True)
    subprocess.run(["curl", "--fail", "--location", "--retry", "3", "--retry-all-errors",
                    "--connect-timeout", "20", "--max-time", "900", url, "--output", str(archive)], check=True)
    with archive.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != SOURCES[module]:
            raise RuntimeError(f"Qt source checksum mismatch: {module}")
    with tarfile.open(archive) as source:
        source.extractall(work, filter="data")
    return work / name


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--prefix", type=Path, required=True)
    parser.add_argument("--work-dir", type=Path, required=True)
    args = parser.parse_args()
    prefix, work = args.prefix.resolve(), args.work_dir.resolve()
    work.mkdir(parents=True, exist_ok=True)
    common = [
        "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        f"-DCMAKE_INSTALL_PREFIX={prefix.as_posix()}",
        "-DBUILD_SHARED_LIBS=OFF", "-DINSTALL_LIBDIR=lib",
        "-DQT_BUILD_TESTS=OFF", "-DQT_BUILD_EXAMPLES=OFF",
    ]
    options = ["-DINPUT_opengl=desktop", "-DFEATURE_zstd=OFF",
               "-DFEATURE_sql_sqlite=ON"]
    for driver in ("db2", "ibase", "mysql", "oci", "odbc", "psql", "mimer"):
        options.append(f"-DFEATURE_sql_{driver}=OFF")
    for feature in ("system_zlib", "system_pcre2", "system_freetype", "system_harfbuzz",
                    "system_png", "system_jpeg", "system_sqlite"):
        options.append(f"-DFEATURE_{feature}=OFF")
    options.append("-DFEATURE_dbus=ON" if sys.platform == "linux" else "-DFEATURE_dbus=OFF")
    if os.name == "nt":
        options += ["-DFEATURE_static_runtime=ON", "-DINPUT_openssl=no", "-DFEATURE_schannel=ON"]
    else:
        options += ["-DFEATURE_xcb=ON", "-DFEATURE_glib=OFF", "-DFEATURE_icu=OFF",
                    "-DINPUT_openssl=linked", "-DOPENSSL_USE_STATIC_LIBS=TRUE"]
    sources = {module: download_source(module, work) for module in SOURCES}
    for module, source in sources.items():
        build = work / f"{module}-build"
        module_options = (
            options if module == "qtbase"
            else [f"-DCMAKE_PREFIX_PATH={prefix.as_posix()}"]
        )
        if module == "qttools":
            module_options += [
                "-DFEATURE_linguist=ON",
                "-DFEATURE_designer=OFF",
                "-DFEATURE_assistant=OFF",
                "-DFEATURE_qdoc=OFF",
            ]
        subprocess.run(["cmake", "-S", str(source), "-B", str(build), *common, *module_options], check=True)
        subprocess.run(["cmake", "--build", str(build), "--parallel",
                        os.environ.get("CMAKE_BUILD_PARALLEL_LEVEL", "2")], check=True)
        subprocess.run(["cmake", "--install", str(build)], check=True)
        shutil.copytree(source / "LICENSES", prefix / "licenses" / module, dirs_exist_ok=True)
    core_targets = prefix / "lib/cmake/Qt6Core/Qt6CoreTargets.cmake"
    if "add_library(Qt6::Core STATIC IMPORTED)" not in core_targets.read_text():
        raise RuntimeError("The installed Qt SDK is not static.")
    compiler = subprocess.check_output(["g++", "--version"], text=True).splitlines()[0]
    (prefix / "STATIC-SDK.txt").write_text(
        f"Qt {VERSION}\nCompiler: {compiler}\nOptions: {' '.join(common + options)}\n"
        + "\n".join(f"{module}: {checksum}" for module, checksum in SOURCES.items()) + "\n"
    )


if __name__ == "__main__":
    main()
