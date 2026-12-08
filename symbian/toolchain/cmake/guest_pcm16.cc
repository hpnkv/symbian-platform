// SPDX-License-Identifier: Apache-2.0

#include "guest_pcm16.h"

#include <array>
#include <utility>

namespace std {
bool uncaught_exception();
}

#define __EXCEPTION__
#include <e32base.h>
#undef __EXCEPTION__
#include <mmf/server/mmfdatabuffer.h>
#include <mmf/server/sounddevice.h>

namespace symbian {
namespace {

constexpr std::array kRates{
    std::pair{8000, EMMFSampleRate8000Hz},
    std::pair{11025, EMMFSampleRate11025Hz},
    std::pair{16000, EMMFSampleRate16000Hz},
    std::pair{22050, EMMFSampleRate22050Hz},
    std::pair{32000, EMMFSampleRate32000Hz},
    std::pair{44100, EMMFSampleRate44100Hz},
    std::pair{48000, EMMFSampleRate48000Hz},
};

}  // namespace

int ConfigurePcm16(CMMFDevSound* absl_nonnull device,
                   std::span<const int> preferred_rates,
                   Pcm16Format* absl_nonnull format) {
  TMMFCapabilities config = device->Capabilities();
  const auto supported = config.iRate;
  config.iRate = 0;
  for (const int preference : preferred_rates) {
    for (const auto& [rate, flag] : kRates) {
      if (preference == rate && (supported & flag) != 0) {
        config.iRate = flag;
        break;
      }
    }
    if (config.iRate != 0) {
      break;
    }
  }
  if (config.iRate == 0 || (config.iChannels & (EMMFMono | EMMFStereo)) == 0) {
    return KErrNotSupported;
  }
  config.iChannels =
      (config.iChannels & EMMFStereo) != 0 ? EMMFStereo : EMMFMono;
  config.iEncoding = EMMFSoundEncoding16BitPCM;
  TRAPD(error, device->SetConfigL(config));
  if (error != KErrNone) {
    const TMMFCapabilities active = device->Config();
    if (active.iEncoding != config.iEncoding || active.iRate != config.iRate ||
        active.iChannels != config.iChannels) {
      return error;
    }
  }
  for (const auto& [rate, flag] : kRates) {
    if (config.iRate == static_cast<decltype(config.iRate)>(flag)) {
      *format = {.rate = rate,
                 .channels = config.iChannels == EMMFStereo ? 2 : 1};
      return KErrNone;
    }
  }
  return KErrNotSupported;
}

int StartPcm16(CMMFDevSound* absl_nonnull device) {
  const TInt volume = device->MaxVolume();
  if (volume > 0) {
    device->SetVolume(volume);
  }
  TRAPD(error, device->PlayInitL());
  return error;
}

std::span<std::int16_t> RequestPcm16Samples(CMMFBuffer* absl_nonnull buffer,
                                            int channels) {
  if (channels < 1 || channels > 2) {
    return {};
  }
  TDes8& bytes = static_cast<CMMFDataBuffer*>(buffer)->Data();
  const int capacity = bytes.MaxLength();
  int requested = buffer->RequestSize();
  if (requested <= 0 || requested > capacity) {
    requested = capacity;
  }
  const auto frames =
      static_cast<std::size_t>(requested) /
      (static_cast<std::size_t>(channels) * sizeof(std::int16_t));
  bytes.SetLength(static_cast<TInt>(frames * channels * sizeof(std::int16_t)));
  return {reinterpret_cast<std::int16_t*>(const_cast<TUint8*>(bytes.Ptr())),
          frames * static_cast<std::size_t>(channels)};
}

void SubmitPcm16(CMMFDevSound* absl_nonnull device,
                 CMMFBuffer* absl_nonnull buffer, std::size_t sample_count) {
  TDes8& bytes = static_cast<CMMFDataBuffer*>(buffer)->Data();
  const auto samples =
      static_cast<std::size_t>(bytes.Length()) / sizeof(std::int16_t);
  if (sample_count > samples) {
    sample_count = samples;
  }
  bytes.SetLength(static_cast<TInt>(sample_count * sizeof(std::int16_t)));
  device->PlayData();
}

}  // namespace symbian
