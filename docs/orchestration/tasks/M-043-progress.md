# M-043 progress

## Done
- Cooker: atlas for glTF models with several base colour images (`tools/asset_cooker/atlas.*`),
  import of their external images, the model format setting, budget report, editor support.
- CTest area `core.atlas`. MSVC Release build without warnings, CTest 34/34.

## Next
- Byte-for-byte comparison with the base cooker, ASan, editor screenshot, PCSX2 check in
  `tests/emulator/suite.ps1`, docs.

## Uncommitted
Nothing.

## Check
`cmake --build build --config Release`, then `ctest --test-dir build -C Release`.
