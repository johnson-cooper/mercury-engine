# Third-party notices

Fetched at configure time; not stored in this repository. License texts are in each source.

| Component | Version / commit | License | Used by |
|---|---|---|---|
| [SDL](https://github.com/libsdl-org/SDL) | release-3.4.22, `4efb4a0d` | Zlib | Editor |
| [Dear ImGui](https://github.com/ocornut/imgui) | v1.93.1-docking, `d0c9a5b2` | MIT | Editor |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | `5b473bc3` | MIT | Editor |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | Cooker, editor |
| [stb](https://github.com/nothings/stb) (`stb_image`, `stb_image_write`) | `21866938` | Public domain or MIT | Cooker, editor |

PS2 runtime libraries come from the installed PS2Build SDK (PS2SDK, AFL-2.0); see
`docs/BUILD_SYSTEM.md`. Exported ELFs also embed PS2SDK's `libsd.irx` (AFL-2.0); see
`docs/LICENSING.md`. No third-party source has been modified.
