# Break Out

Arcade-style breakout prototype in C + SDL2 with particles, multi-level bricks, and a high-score panel that can sync with a local HTTP service.

## Prerequisites
- CMake 3.20+ and a C17-capable compiler (MSVC, clang, or gcc)
- [vcpkg](https://github.com/microsoft/vcpkg) installed locally
- Dependencies are declared in `vcpkg.json` (SDL2, libcurl) and pulled automatically when you use the vcpkg toolchain

## Build (manifest mode)
Option 1 - preset (uses `VCPKG_ROOT`):
```powershell
setx VCPKG_ROOT "C:\Users\vifair\vcpkg"   # one-time, then open a new shell
cmake --preset default                    # configure -> build/
cmake --build --preset default            # builds Debug by default
```

Option 2 - manual toolchain path:
```powershell
$toolchain = "C:/Users/vifair/vcpkg/scripts/buildsystems/vcpkg.cmake"
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$toolchain
cmake --build build --config Debug
```
If you use a single-config generator like Ninja, drop `--config Debug` and run `./build/break-out.exe`. With MSVC multi-config, the binary lands in `build/Debug/break-out.exe`.

## Run
```powershell
./build/Debug/break-out.exe    # or ./build/break-out.exe with single-config generators
```

## Gameplay and controls
- Menu: Up/Down to change selection, Left/Right to adjust difficulty, Enter/Space to start.
- In-game: move the paddle with `A`/Left and `D`/Right; `Esc` pauses/resumes (or returns to menu from pause/after game over).
- Game over: type A-Z or 0-9 to enter initials, Backspace to erase, Enter/Space to submit the score.
- Extras: `F3` toggles a perf overlay in the title bar, `F6` skips to the next level (debug), `F7` plays a test sound.

## High scores and sync
- Local scores persist to `highscores.dat` next to the executable. The panel shows a merged list of local + remote entries (top 15).
- Remote sync is optional: the game tries to GET/POST `http://localhost:3000/scores` using libcurl. The service is not included; it expects JSON like `[{"initial":"ABC","difficulty":"M","score":12345}]` for both GET responses and POST bodies. Timeouts are short and failures are non-fatal.
