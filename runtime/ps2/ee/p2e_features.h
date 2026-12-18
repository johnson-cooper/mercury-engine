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
#ifndef P2E_FEATURE_PARTICLES
#define P2E_FEATURE_PARTICLES 1
#endif
#ifndef P2E_FEATURE_VEHICLES
#define P2E_FEATURE_VEHICLES P2E_FEATURE_3D
#endif
#ifndef P2E_FEATURE_NETWORK
#define P2E_FEATURE_NETWORK 0 // the one feature that is off unless asked for
#endif
// With the network: the client is the networked race's, in place of the arena's.
#ifndef P2E_NET_RACE
#define P2E_NET_RACE 0
#endif
#if P2E_NET_RACE && !(P2E_FEATURE_NETWORK && P2E_FEATURE_VEHICLES)
#error "P2E_NET_RACE needs the network and vehicles features"
#endif
#ifndef P2E_MMCE
#define P2E_MMCE 1
#endif

// The main thread's priority (a lower number runs first). With the network it
// sits below lwIP's and NetMan's threads (86 to 89): the game loop never
// sleeps, so they would otherwise never run.
#define P2E_MAIN_PRIORITY (P2E_FEATURE_NETWORK ? 96 : 64)

#if P2E_FEATURE_MUSIC_STREAM && !P2E_FEATURE_AUDIO
#error "P2E_FEATURE_MUSIC_STREAM requires P2E_FEATURE_AUDIO"
#endif
#if P2E_FEATURE_SKINNING && !P2E_FEATURE_3D
#error "P2E_FEATURE_SKINNING requires P2E_FEATURE_3D"
#endif
#if P2E_FEATURE_SECTORS && !P2E_FEATURE_3D
#error "P2E_FEATURE_SECTORS requires P2E_FEATURE_3D"
#endif
#if P2E_FEATURE_VEHICLES && !P2E_FEATURE_3D
#error "P2E_FEATURE_VEHICLES requires P2E_FEATURE_3D"
#endif

#endif
