# M-026 worker progress

Started on `341663d` with a clean tree. The startup orchestration check
found the coordinator's WORKERS record missing this worker branch and
worktree.

Implemented the SDL/OpenGL client, shared its script and snapshot handling
with the existing headless client, and added a loopback demo and capture
check. The runtime and editor renderer are reused directly. Release and
capture evidence goes under `build/m026`. The Linux sanitizer command and
log are under `build/m026-asan`.

WSL Debug under ASan and UBSan passed net, session, UDP, netgame and the
existing headless UDP loopback test (5/5). Next, finish the MSVC Release
build and CTest and verify the two window captures.

The MSVC compile exposed the SDL3 close-event spelling, now corrected.
The first Windows two-window run passed. Its captured server positions
were x=41813 and x=62293, both y=94464 in 1/256 world units, at tick 180.
Pixel checks found both colored robots at those positions in each BMP.
The first capture run is `build/m026/captures/run-TcrAfz` and its log is
`build/m026/desktop-first.log`. A second capture run passed while full
CTest was running. Linux Xvfb CTest is building under
`/var/tmp/mercury-M026-linux` with a log at `build/m026/linux-check.log`.
