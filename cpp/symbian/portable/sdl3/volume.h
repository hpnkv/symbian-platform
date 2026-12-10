// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#ifndef SYMBIAN_PORTABLE_SDL3_VOLUME_H_
#define SYMBIAN_PORTABLE_SDL3_VOLUME_H_

namespace symbian::sdl3 {

// Phone volume keys can arrive from Window Server and from RemCon for the
// same press. Both feed one playback volume, applied by the DevSound thread.
enum class VolumeSource { kWindowServer, kRemCon };

// Moves the playback volume one 10% step up (+1) or down (-1).
void StepVolume(int direction, VolumeSource source);

// Current playback volume in percent.
int VolumePercent();

}  // namespace symbian::sdl3

#endif  // SYMBIAN_PORTABLE_SDL3_VOLUME_H_
