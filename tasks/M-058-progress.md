# M-058 collision portability

Started from `9344387` with a clean worktree. Read C4, the collision fixtures and the worker brief. `E:` had 10.73 GiB free at startup.

`gh run view 50207116114 --log-failed` confirms the same turned-wall assertion failed on Ubuntu Release, Ubuntu sanitizers, and macOS Release. The assertion does not print the angle or which condition failed. Ubuntu WSL has GCC/G++ 15.2, CMake and Make. Started MSVC Release in `build/` and a WSL Release collision build in `build-linux/release/`, with logs beside each build and the existing pinned dependency sources supplied via CMake's `FETCHCONTENT_SOURCE_DIR_*` options.

The `/mnt/e` configure took over three minutes before generation, so I cancelled that configure and mirrored the source into WSL's native filesystem with `git archive` and `tar`. The mirror path is in `build-linux/mirror-path`. The reproducible build command from Windows is `wsl -d Ubuntu -- bash build-linux/native-baseline.sh`. GCC 15.2 Release configured with `P2E_BUILD_EDITOR=OFF` and `ctest --test-dir build-linux/release --output-on-failure -V -R '^core\.collision$'` passed the original 17°, 30°, and 61° cases. Read-only `gh run view 50207116114 --log` shows CI also used GCC 15.2 on Ubuntu and AppleClang 17 on macOS. The exact CI angle is unverified.

`wsl -d Ubuntu -- bash build-linux/perturb.sh` varied seven angles by a few float ULPs and reproduced 11 failures in WSL. At 29.9999962° and exactly 45° the second second of movement advanced zero metres, with `grounded=1` and `feet=0`. Added 45° to the committed regression loop with the original assertion. Logs are `build-linux/native-baseline.log` and `build-linux/perturb.log`.

`wsl -d Ubuntu -- bash build-linux/trace.sh` captured three consecutive fraction-zero contacts at 45° after reaching x=0.188909054. The first projects an inward horizontal dot of -0.0471404493. The next two report -1.86264515e-9 against the same wall normal (0.707106829, 0, 0.707106709). Projection cannot change the stored delta at that magnitude, and the pass cap discards the slide every update. The near-30° trace shows the same mechanism with a residual of -9.31322575e-10. This explains the sensitivity to rounding. Which specific float computation shifted on CI remains unverified.

Next, bias the FPS horizontal projection outward by its arithmetic roundoff and rerun the regression, angle perturbation, host suites, ASan and the three requested private PCSX2 checks. Private instance setup allocated DebugServer 21547 and PINE 28047.
