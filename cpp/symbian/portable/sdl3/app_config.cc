// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include "app_config.h"

extern "C" {

__attribute__((weak)) const char* absl_nullable SymbianSdlResourceFolder() {
  return nullptr;
}

__attribute__((weak)) int SymbianSdlLandscape() { return 0; }

__attribute__((weak)) int SymbianSdlSecondTouchRightClick() { return 0; }

__attribute__((weak)) int SymbianSdlInitialVolumePercent() { return -1; }

__attribute__((weak)) int SymbianSdlAudioRate() { return 0; }

}  // extern "C"
