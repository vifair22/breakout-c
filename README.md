# Break Out

Arcade-style breakout prototype in C + SDL2 with particles, multi-level bricks, and a high-score panel that can sync with a local HTTP service.

## Prerequisites
- CMake 3.20+ and a C17-capable compiler (MSVC, clang, or gcc)
- [vcpkg](https://github.com/microsoft/vcpkg) installed locally
- Dependencies are declared in `vcpkg.json` (SDL2, libcurl) and pulled automatically when you use the vcpkg toolchain

## Build (Windows manifest mode)
- Option 1 - preset (uses `VCPKG_ROOT`):
  ```powershell
  setx VCPKG_ROOT "C:\Users\vifair\vcpkg"   # one-time, then open a new shell
  cmake --preset default                    # configure -> build/
  cmake --build --preset default            # builds Debug by default
  ```
- Option 2 - manual toolchain path:
  ```powershell
  $toolchain = "C:/Users/vifair/vcpkg/scripts/buildsystems/vcpkg.cmake"
  cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$toolchain
  cmake --build build --config Debug
  ```
  If you use a single-config generator like Ninja, drop `--config Debug` and run `./build/break-out.exe`. With MSVC multi-config, the binary lands in `build/Debug/break-out.exe`.
- Release build (MSVC multi-config):
  ```powershell
  cmake --build build --config Release
  ```
  The Release exe is at `build/Release/break-out.exe`.

## Build (Linux)
- Install deps (Debian/Ubuntu example):
  ```bash
  sudo apt-get install build-essential cmake ninja-build libsdl2-dev libcurl4-openssl-dev
  ```
- Configure + build:
  ```bash
  ./build_unix.sh                # uses Ninja if available; defaults to Release
  CONFIG=Debug ./build_unix.sh   # override build type
  ```
  To build with vcpkg instead of system SDL2/libcurl, set `VCPKG_ROOT` before running the script.

## Build (macOS)
- Install deps (Homebrew example):
  ```bash
  brew install cmake ninja sdl2
  ```
- Configure + build (same script works on macOS):
  ```bash
  ./build_unix.sh
  CONFIG=Debug ./build_unix.sh
  ```
  For vcpkg on macOS, install vcpkg, set `VCPKG_ROOT`, then run the script.

## Run
- Windows (MSVC multi-config): `./build/Debug/break-out.exe`
- Windows/Linux (single-config/Ninja): `./build/break-out.exe` or `./build-unix/break-out`

## Icons
- Windows: build pulls `resources/break-out.rc` which embeds `assets/windows/break-out.ico` into the executable.
- macOS: include `assets/macos/break-out.icns` as the bundle icon (`CFBundleIconFile` in `Info.plist` or via your macOS packaging tool).
- Linux: reference `assets/linux/break-out.png` (256×256+) in desktop entries or installers so the launcher shows the logo.

## Gameplay and controls
- Menu: Up/Down to change selection, Left/Right to adjust difficulty, Enter/Space to start.
- In-game: move the paddle with `A`/Left and `D`/Right; `Esc` pauses/resumes (or returns to menu from pause/after game over).
- Game over: type A-Z or 0-9 to enter initials, Backspace to erase, Enter/Space to submit the score.
- Extras: `F3` toggles a perf overlay in the title bar, `F6` skips to the next level (debug), `F7` plays a test sound.

## High scores and sync
- Local scores persist to `highscores.dat` in your per-user data folder (SDL's pref path): `%APPDATA%\XxI0NICxX\break-out\` on Windows, `~/Library/Application Support/XxI0NICxX/break-out/` on macOS, and `$XDG_DATA_HOME/XxI0NICxX/break-out/` or `~/.local/share/break-out/break-out/` on Linux. The file now stores a per-install ID used for auth; old files upgrade automatically.
- Remote sync is optional: the game talks to `https://breakout.airies.net/scores` using libcurl, sending `x-install-id` and `x-api-key` (HMAC-SHA256 of `scoreboard:v1:<install_id>` with the embedded PSK) headers. It GETs an array like `[{"id":"...","initial":"ABC","difficulty":"M","score":12345}]` and POSTs individual objects `{"initial":"ABC","difficulty":"M","score":12345}`. Timeouts are short and failures are non-fatal.
