# M-034 progress

Base `9cd07c7`. Worker branch `johnson-cooper/mercury-arena`. The shared checker flags this new worktree as unlisted in coordinator-owned records.

Implement the arena template and fixed-step rules, then run desktop and private PCSX2 checks under `build/arena-*`. No code changes yet.

The baseline implementation passed the host replay in 924 steps with score 5:1:3:1, four Arc kills, one Pulse kill, one player death and respawn, a bot round the separator, and zero dropped events. Three bots were alive with a projectile in flight for 147 updates. Next run the private emulator check and full Release build, CTest and screenshots. Generated files and runner logs go under `build/arena-*`.

The baseline PS2Build and private PCSX2 replay matched the host result at 924 steps. Match timing was 0.298 / 0.692 ms average / worst update and 1.410 / 3.244 ms total work across 923 measured presents, with zero late frames or dropped ticks. With all three bots active and a projectile in flight, 146 measured presents took 0.345 / 0.692 ms update and 1.480 / 3.244 ms total work. Submit averaged 0.847 ms in that window. Logs are in `build/arena-emu-31eyRq/`. The reviewed capture `build/arena-pcsx2.png` shows the enclosed room, central cover, crosshair and live HUD.

The follow-up tightens the route check, verifies the result and restart on host, and hashes injected pad inputs. Rebaseline and rerun both platforms before integration.
