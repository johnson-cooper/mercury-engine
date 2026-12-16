#ifndef PS2_P2E_FEATURES_H
#define PS2_P2E_FEATURES_H

// Defaults for unstaged builds, diagnostics and pre-manifest projects.
#ifndef P2E_FEATURE_2D
#define P2E_FEATURE_2D 1
#endif
#ifndef P2E_FEATURE_3D
#define P2E_FEATURE_3D 1
#endif
#ifndef P2E_FEATURE_AUDIO
#define P2E_FEATURE_AUDIO 1
#endif
#ifndef P2E_FEATURE_MUSIC_STREAM
#define P2E_FEATURE_MUSIC_STREAM 1
#endif
#ifndef P2E_FEATURE_SAVE
#define P2E_FEATURE_SAVE 1
#endif
#ifndef P2E_FEATURE_SKINNING
#define P2E_FEATURE_SKINNING P2E_FEATURE_3D
#endif
#ifndef P2E_FEATURE_SECTORS
#define P2E_FEATURE_SECTORS P2E_FEATURE_3D
#endif
#ifndef P2E_MMCE
#define P2E_MMCE 1
#endif

#if P2E_FEATURE_MUSIC_STREAM && !P2E_FEATURE_AUDIO
#error "P2E_FEATURE_MUSIC_STREAM requires P2E_FEATURE_AUDIO"
#endif
#if P2E_FEATURE_SKINNING && !P2E_FEATURE_3D
#error "P2E_FEATURE_SKINNING requires P2E_FEATURE_3D"
#endif
#if P2E_FEATURE_SECTORS && !P2E_FEATURE_3D
#error "P2E_FEATURE_SECTORS requires P2E_FEATURE_3D"
#endif

#endif
