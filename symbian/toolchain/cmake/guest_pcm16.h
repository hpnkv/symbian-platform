// SPDX-License-Identifier: Apache-2.0

#ifndef SYMBIAN_GUEST_PCM16_H_
#define SYMBIAN_GUEST_PCM16_H_

#include <cstdint>
#include <span>

#include <absl/base/nullability.h>

class CMMFBuffer;
class CMMFDevSound;

namespace symbian {

struct Pcm16Format {
  int rate = 0;
  int channels = 0;
};

// Select an advertised format, falling back in the caller's preferred order.
// Returns the native error if the device cannot supply signed 16-bit PCM.
int ConfigurePcm16(CMMFDevSound* absl_nonnull device,
                   std::span<const int> preferred_rates,
                   Pcm16Format* absl_nonnull format);
int StartPcm16(CMMFDevSound* absl_nonnull device);

// Obtain one device buffer's writable payload, rounded to whole frames.
// The view remains valid until the app submits that buffer.
std::span<std::int16_t> RequestPcm16Samples(CMMFBuffer* absl_nonnull buffer,
                                            int channels);
void SubmitPcm16(CMMFDevSound* absl_nonnull device,
                 CMMFBuffer* absl_nonnull buffer, std::size_t sample_count);

}  // namespace symbian

#endif
