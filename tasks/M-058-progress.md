# M-058 collision portability

Started from `9344387` with a clean worktree. Read C4, the collision fixtures and the worker brief. `E:` had 10.73 GiB free at startup.

`gh run view 50207116114 --log-failed` confirms the same turned-wall assertion failed on Ubuntu Release, Ubuntu sanitizers, and macOS Release. The assertion does not print the angle or which condition failed. Ubuntu WSL has GCC/G++ 15.2, CMake and Make. Started MSVC Release in `build/` and a WSL Release collision build in `build-linux/release/`, with logs beside each build and the existing pinned dependency sources supplied via CMake's `FETCHCONTENT_SOURCE_DIR_*` options.

Next, reproduce the assertion unchanged, then capture movement and contact data per angle before changing the solver.
