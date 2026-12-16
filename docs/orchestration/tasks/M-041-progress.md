# M-041 report: looping effects, sound handles and music transitions

Branch `johnson-cooper/mercury-loops`, from `5286a22`. **In progress.**

## Done

- Shared loops, handles, voice rules and music fades (`mixer.c`), console and desktop backends,
  the `Loops` setting (project, cooker, Inspector), host tests. CTest 32 of 32 (MSVC Release).

## Next

PCSX2 `mixer` check, listening sample, docs, ASan, ELF sizes, the other PCSX2 checks.

## How to check

```text
"C:/Program Files/CMake/bin/cmake.exe" --build build/msvc --config Release
ctest --test-dir build/msvc -C Release
```
