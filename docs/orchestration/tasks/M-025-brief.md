# M-025 independent two-actor simulation review

Review M-009 at `33856d9` against `257ff02`, C3/C5, and the M-009 brief.
Check primary and secondary ownership, stable authored IDs and pose eligibility,
validation before mutation, rebind after same-scene reset, input-edge semantics,
scene transitions and interaction with saves, scripts, triggers, cameras and fades.
Check that the fixture catches observable behavior changes and verify the legacy trace
and arena claims from the recorded artifacts or a focused local check. Prioritize
correctness cases beyond the worker's fixtures.

Use the candidate's exact source. Edit no engine files. Write and commit
`docs/orchestration/tasks/M-025-progress.md` in the review worktree, including pin,
reproduction steps, test results and disposition. No PCSX2, WSL, or full builds.
Send Orca worker_done.
