# OurPaint Desktop

OurPaint Desktop is a C++ and Qt 6 desktop application for working with
two-dimensional geometry. It supports creating and editing geometric
primitives and defining constraints between objects.

The active development branch is `dev`.

See [Contributing to OurPaint Desktop](CONTRIBUTING.md) to report a bug,
set up a fork or submit a pull request.

## Technology Stack

- C++20
- CMake
- Ninja
- Qt 6
- OpenGL 3.3
- Eigen
- nlohmann/json
- GoogleTest
- FreeType
- GLM 
- Dear ImGui (via GLFW)

The `third_party/` directory contains the UI and DCM Git submodules, GLAD,
and bundled fonts. DCM contains its own Math submodule. Other C++ libraries
are downloaded into the build tree by CMake's FetchContent. Platform-specific
build tools and Qt must be installed separately.

## Clone the Repository

```bash
git clone https://github.com/OurPaintTeam/OurPaint-Desktop.git
cd OurPaint-Desktop
git switch dev
```

### Initialize the Git submodules:

```bash
git submodule update --init --recursive
```

## Building on Linux

### Ubuntu and Debian

Install the required packages:

_Note_: The `xorg-dev`, `libwayland-dev`, and `libwayland-bin` packages are required to build the GLFW dependency used by the ImGui target.
```bash
sudo apt update
sudo apt install -y \
    git \
    cmake \
    ninja-build \
    build-essential \
    pkg-config \
    qt6-base-dev \
    qt6-base-dev-tools \
    qt6-svg-dev \
    qt6-tools-dev \
    libqt6opengl6-dev \
    libgl1-mesa-dev \
    libxkbcommon-dev \
    libxcb-cursor0 \
    xorg-dev \
    libwayland-dev \
    libwayland-bin \
    wayland-protocols
```

Configure the project:
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
```
Build the application:
```bash
cmake --build build --target ourpaint_qt --parallel
```
Run:
```bash
./build/src/app/ourpaint_qt/ourpaint
```

## Static Release Build on Linux

This example uses GCC, Ninja, and Qt 6.10.0 on Ubuntu or Debian. Use the same
compiler for Qt and OurPaint. This links Qt statically; Linux system libraries
may still be shared.

### 1. Build and Install Static Qt

Install the build dependencies:

```bash
sudo apt update
sudo apt install -y \
    git build-essential cmake ninja-build python3 pkg-config \
    libgl1-mesa-dev libegl1-mesa-dev xorg-dev \
    libxcb-cursor-dev libxcb-icccm4-dev libxcb-image0-dev \
    libxcb-keysyms1-dev libxcb-render-util0-dev libxcb-xkb-dev \
    libxcb-shape0-dev libxcb-xinerama0-dev libxcb-util-dev \
    libxcb1-dev libxcb-randr0-dev libxcb-render0-dev libxcb-shm0-dev \
    libxcb-sync-dev libxcb-xfixes0-dev libxcb-glx0-dev libx11-xcb-dev \
    libxkbcommon-dev libxkbcommon-x11-dev libfontconfig1-dev libssl-dev
```

Adjust `qt_src` to point to the extracted Qt 6.10.0 source tree. Build Qt in a
separate directory:

```bash
qt_src="$HOME/src/qt-everywhere-src-6.10.0"
qt_prefix="$HOME/Qt/6.10.0/gcc_64_static"
mkdir -p "$HOME/build/qt-6.10.0-static"
cd "$HOME/build/qt-6.10.0-static"

"$qt_src/configure" \
    -prefix "$qt_prefix" -libdir lib \
    -release -static -opengl desktop -xcb \
    -submodules qtbase,qtsvg,qttools \
    -feature-linguist -nomake examples -nomake tests

cmake --build . --parallel 4
cmake --install .
```

For native file and folder dialogs through XDG Desktop Portal, install
`libdbus-1-dev` and append `-- -DFEATURE_dbus=ON` to the Qt configure command.
The Qt SDK flag alone is not enough: OurPaint must also link the static
`Qt6::QXdgDesktopPortalThemePlugin`, and the desktop session must provide a
working portal backend.

### 2. Build OurPaint

Return to the repository root in the same shell. Use a fresh build directory so
CMake does not reuse cached paths to shared Qt:

```bash
cmake -S . -B build-release-static -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=OFF -DGLFW_BUILD_WAYLAND=OFF \
    -DCMAKE_PREFIX_PATH="$qt_prefix" \
    -DQt6_DIR="$qt_prefix/lib/cmake/Qt6"

cmake --build build-release-static --target ourpaint_qt --parallel 4
```

The executable is `build-release-static/src/app/ourpaint_qt/ourpaint`. CMake
copies the `shaders` and `fonts` folders next to it. Keep them there when moving
the executable.

```bash
readelf -d ./build-release-static/src/app/ourpaint_qt/ourpaint | grep NEEDED
```

The list should contain no `libQt6*.so` dependencies. Shared Linux system
libraries are expected.

## Building on Windows
The supported Windows toolchain is MSYS2 UCRT64 with GCC/MinGW-w64.

Do not mix this toolchain with Qt or MinGW libraries from another
installation.

### 1. Install MSYS2

Install MSYS2 and open the MSYS2 UCRT64 terminal.

Do not use the plain MSYS, MINGW64, or CLANG64 terminal for this build.

### 2. Update MSYS2

Run:
```bash
pacman -Syu
```

If MSYS2 asks you to close the terminal, close it, reopen the
MSYS2 UCRT64 terminal, and run the command again:

```bash
pacman -Syu
```

### 3. Install the Build Tools

Run the following command inside the MSYS2 UCRT64 terminal:

```bash
pacman -S --needed \
    git \
    mingw-w64-ucrt-x86_64-gcc \
    mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja \
    mingw-w64-ucrt-x86_64-qt6-base \
    mingw-w64-ucrt-x86_64-qt6-svg \
    mingw-w64-ucrt-x86_64-qt6-tools
```

### 4. Configure the Project

From the repository root, run:
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
```

### 5. Build the Application

```bash
cmake --build build --target ourpaint_qt --parallel
```

### 6. Run the Application

Run the application from the MSYS2 UCRT64 terminal:

```bash
./build/src/app/ourpaint_qt/ourpaint.exe
```

The exact executable path may differ if the output directory is changed in
CMake.

## Static Release Build on Windows

This PowerShell workflow uses Qt 6.10.0 sources and CLion's MinGW toolchain.
Adjust the paths for your installation. Build Qt and OurPaint with the same
compiler; do not mix this environment with MSYS2 libraries. Python 3 must
also be available in `PATH`.

### 1. Build and Install Static Qt

Install the Qt sources (for example, through Qt Maintenance Tool), then run:

```powershell
$clionBin = "C:\Program Files\JetBrains\CLion 2025.3.3\bin"
$env:PATH = "$clionBin\mingw\bin;$clionBin\cmake\win\x64\bin;$clionBin\ninja\win\x64;$env:PATH"

New-Item -ItemType Directory -Force C:\Qt\build-6.10.0-static
Set-Location C:\Qt\build-6.10.0-static

& C:\Qt\6.10.0\Src\configure.bat `
    -prefix C:\Qt\6.10.0\mingw_64_static `
    -release -static -static-runtime `
    -submodules qtbase,qtsvg,qttools -feature-linguist `
    -nomake examples -nomake tests

cmake --build . --parallel 4
cmake --install .
```

`-static` builds static Qt libraries; `-static-runtime` enables static compiler
runtime linking. `qtsvg` provides support for the application's SVG icons.
Setting `BUILD_SHARED_LIBS=OFF` in OurPaint alone does not make an existing
shared Qt installation static.

### 2. Build OurPaint

Return to the repository root in the same PowerShell session. Use a new build
directory to avoid cached paths to shared Qt:

```powershell
cmake -S . -B build-release-static -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DBUILD_SHARED_LIBS=OFF `
    -DCMAKE_PREFIX_PATH=C:/Qt/6.10.0/mingw_64_static `
    -DQt6_DIR=C:/Qt/6.10.0/mingw_64_static/lib/cmake/Qt6 `
    "-DCMAKE_EXE_LINKER_FLAGS=-static"

cmake --build build-release-static --target ourpaint --parallel 4
```

The executable is `build-release-static/src/app/ourpaint_qt/ourpaint.exe`.
CMake copies the `shaders` and `fonts` folders next to the executable. Keep
both folders there, as the renderer loads these files at runtime.

Inspect DLL dependencies without launching the application:

```powershell
objdump -p .\build-release-static\src\app\ourpaint_qt\ourpaint.exe |
    Select-String "DLL Name"
```

The list should contain no `Qt6*.dll` dependencies. Windows system DLLs
remain normal dependencies.