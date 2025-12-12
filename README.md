# Break Out (C + SDL2)

Minimal starter for a 2D breakout-style game in C using SDL2. Current goal: open a window and draw a ball.

## Prerequisites
- CMake 3.20+ and a recent C compiler (MSVC, clang, or gcc)
- [vcpkg](https://github.com/microsoft/vcpkg) installed and cloned locally

## Configure & build (Manifest mode)
Option A — use the preset (requires `VCPKG_ROOT` set):
```powershell
setx VCPKG_ROOT "C:\Users\vifair\vcpkg"   # one-time; open a new shell afterward
cmake --preset default
cmake --build --preset default
```

Option B — pass the toolchain path explicitly:
```powershell
$toolchain = "C:/Users/vifair/vcpkg/scripts/buildsystems/vcpkg.cmake"t
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$toolchain
cmake --build build
```

## Run
```powershell
./build/break-out.exe
```

## What you get
- SDL2 window (800x600) with a dark background
- A Ball object rendered as a filled circle at the center
- Escape key or window close quits the app
