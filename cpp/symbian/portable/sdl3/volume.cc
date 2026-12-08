// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include "volume.h"

#include <algorithm>
#include <atomic>
#include <cstdint>

extern "C" {
#include "SDL_internal.h"
}

#include "app_config.h"

namespace symbian::sdl3 {
namespace {

constexpr int kStep = 10;
// A press seen through both sources arrives within a few milliseconds.
constexpr std::uint64_t kDuplicateWindowMs = 150;

std::atomic<int> volume{-1};
SDL_SpinLock step_lock = 0;
VolumeSource last_source = VolumeSource::kWindowServer;
int last_direction = 0;
std::uint64_t last_step_ms = 0;

int InitialVolume() {
  const int configured = SymbianSdlInitialVolumePercent();
  return configured < 0 ? 100 : std::clamp(configured, 0, 100);
}

}  // namespace

int VolumePercent() {
  int current = volume.load(std::memory_order_acquire);
  if (current < 0) {
    int expected = -1;
    current = InitialVolume();
    if (!volume.compare_exchange_strong(expected, current,
                                        std::memory_order_acq_rel)) {
      current = expected;
    }
  }
  return current;
}

void StepVolume(int direction, VolumeSource source) {
  direction = direction > 0 ? 1 : -1;
  const std::uint64_t now = SDL_GetTicks();
  SDL_LockSpinlock(&step_lock);
  const bool duplicate = source != last_source &&
                         direction == last_direction &&
                         now - last_step_ms < kDuplicateWindowMs;
  last_source = source;
  last_direction = direction;
  last_step_ms = now;
  if (duplicate) {
    SDL_UnlockSpinlock(&step_lock);
    return;
  }
  const int next = std::clamp(VolumePercent() + direction * kStep, 0, 100);
  volume.store(next, std::memory_order_release);
  SDL_UnlockSpinlock(&step_lock);
  SDL_Log("Volume %d%%", next);
}

}  // namespace symbian::sdl3
