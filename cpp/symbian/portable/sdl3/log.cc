// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include <absl/base/nullability.h>
#include <e32debug.h>

// SDL's default log output; stderr has no reader on the phone.
extern "C" void SymbianSdlLogOutput(const char* absl_nonnull prefix,
                                    const char* absl_nonnull message) {
  RDebug::Printf("SDL: %s%s", prefix, message);
}
