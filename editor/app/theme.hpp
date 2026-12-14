// Editor colour themes, metrics and the interface font.
#pragma once

namespace p2e {

enum class Theme { Graphite, Midnight, Light, Contrast };
constexpr int kThemeCount = 4;

const char* themeName(Theme theme);
// The name stored in the settings file, and accepted by --theme.
const char* themeKey(Theme theme);
Theme themeFromKey(const char* key); // Graphite when unknown

// Replaces the whole ImGui style. `scale` is the display's content scale.
void applyTheme(Theme theme, float scale);
// Loads fonts/Roboto-Medium.ttf from beside the program; keeps the built-in font without it.
void loadEditorFont();

} // namespace p2e
