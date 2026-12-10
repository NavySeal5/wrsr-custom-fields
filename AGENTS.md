# AGENTS.md

Guidance for coding agents working in this repository.

## Project

Custom Fields is a TesmioLoader plugin (`CustomFields.dll`) for Workers & Resources: Soviet Republic. It lets the player pin a field's road entrance, draw a boundary by clicking points, and place one field that follows that outline on the game's 10 m grid. It also scales how many tractors and harvesters a farm sends to a field by field area.

- Target: game build 1.2.0.9 (Steam build 26953348), TesmioLoader 0.4.6, API 4. The plugin hooks native code at fixed addresses, so it only supports that game build.
- [README.md](README.md) holds the user-facing description, configuration and in-game test procedures. [STATUS.md](STATUS.md) records the installed version, in-game results and open in-game checks. Keep both up to date when behaviour changes.

## Layout

- `src/field_probe.cpp`: plugin entry point and native hooks.
- `src/field_shape.*`: boundary geometry, field grid and the collision index.
- `src/field_drawing.*`: in-game drawing of the outline and entrance marker.
- `src/field_store.*`: saved outlines in the `custom-fields.dat` companion file.
- `src/field_snapshot.*`, `src/native_call_hook.h`, `src/key_binding.h`: supporting code.
- `src/field_clip_thunk.asm`: MASM x64 thunk, assembled with `ml64`.
- `tests/*_test.cpp`: standalone `assert`-based tests that include headers from `src/`.
- `CustomFields.ini`: default settings, copied beside the DLL.

## Build and run

- Build with `./build.ps1` in PowerShell. It needs Visual Studio 2022 with the x64 C++ tools and the TesmioLoader API 4 header (`tesmio_api.h`). By default it looks in `../earthworks-mod/external/TesmioLoader/src`; pass `-SdkDirectory` to use another path. Output goes to `build/CustomFields.dll`.
- The compiler flags include `/std:c++20 /W4 /WX /permissive-`, so warnings are errors.
- `./launch.ps1` starts the game through the TesmioLoader launcher. It uses a hard-coded Steam path on the owner's machine. Do not launch the game or replace the installed plugin unless asked.
- No test script is checked in. The tests compile with MSVC x64 alongside the `src/*.cpp` files they exercise.

## Conventions

- C++20; shared logic in `field_shape` and `field_store` lives in the `custom_fields` namespace. 4-space indentation, PascalCase functions and types, trailing underscore for private members.
- Build outputs (`build/`, `*.obj`) and `log.html` are ignored by git; do not commit them.
