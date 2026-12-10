// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#ifndef SYMBIAN_PORTABLE_SDL3_APP_CONFIG_H_
#define SYMBIAN_PORTABLE_SDL3_APP_CONFIG_H_

#include <absl/base/nullability.h>

// Per-application SDL settings. symbian_configure_sdl3_app() generates strong
// definitions; the SDL archive supplies weak defaults.
extern "C" {

// Folder returned by SDL_GetBasePath, relative to the executable's drive,
// with leading and trailing separators, such as "/game/". Null selects the
// application's private folder.
const char* absl_nullable SymbianSdlResourceFolder();

// Nonzero to ask Avkon for a landscape window and to present a landscape
// drawable while the system still reports portrait geometry.
int SymbianSdlLandscape();

// Nonzero to turn a second finger's tap, while the first finger is held,
// into a right mouse click.
int SymbianSdlSecondTouchRightClick();

// Initial DevSound volume in percent, or a negative value for the maximum.
int SymbianSdlInitialVolumePercent();

// DevSound sample rate in Hz to try first, or 0 for SDL's device rate. SDL
// opens playback devices at 44.1 kHz or more; an app that mixes at a lower
// rate can avoid resampling every buffer on the CPU.
int SymbianSdlAudioRate();

}  // extern "C"

#endif  // SYMBIAN_PORTABLE_SDL3_APP_CONFIG_H_
