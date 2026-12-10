// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <mutex>
#include <new>
#include <span>

#include "app_config.h"
#include "guest_pcm16.h"
#include "guest_volume_keys.h"
#include "symbian_guest_services.h"
#include "volume.h"

namespace std {
bool uncaught_exception();
}

#define __EXCEPTION__
#include <e32base.h>
#undef __EXCEPTION__
#include <mmf/common/mmffourcc.h>
#include <mmf/server/sounddevice.h>

extern "C" {
#include "SDL_internal.h"
#include "audio/SDL_sysaudio.h"
}

namespace {

class StopWatcher final : public CActive {
 public:
  StopWatcher() : CActive(EPriorityHigh) { CActiveScheduler::Add(this); }
  ~StopWatcher() override { Cancel(); }

  TRequestStatus* absl_nonnull Arm() {
    iStatus = KRequestPending;
    SetActive();
    return &iStatus;
  }

 private:
  void RunL() override { CActiveScheduler::Stop(); }
  void DoCancel() override {
    if (iStatus == KRequestPending) {
      TRequestStatus* absl_nonnull status = &iStatus;
      User::RequestComplete(status, KErrCancel);
    }
  }
};

}  // namespace

struct SDL_PrivateAudioData final : MDevSoundObserver {
  explicit SDL_PrivateAudioData(SDL_AudioDevice* absl_nonnull device)
      : device(device), ready(SDL_CreateSemaphore(0)) {}

  ~SDL_PrivateAudioData() {
    if (worker.joinable()) {
      {
        std::lock_guard lock(stop_mutex);
        stopping = true;
        if (stop_status != nullptr) {
          RThread thread;
          if (thread.Open(worker_id) == KErrNone) {
            thread.RequestComplete(stop_status, KErrCancel);
            thread.Close();
          }
        }
      }
      worker.join();
    }
    SDL_DestroySemaphore(ready);
  }

  bool Open() {
    if (ready == nullptr) {
      return false;
    }
    constexpr std::size_t stacks[] = {128 * 1024, 64 * 1024};
    const int error = worker.Start(Run, this, stacks);
    if (error != 0) {
      return SDL_SetError("Cannot start DevSound thread: %d", error);
    }
    if (!SDL_WaitSemaphoreTimeout(ready, 5000)) {
      return SDL_SetError("DevSound initialization timed out");
    }
    if (init_error != KErrNone) {
      return SDL_SetError("DevSound initialization failed: %d", init_error);
    }
    device->spec = {SDL_AUDIO_S16, format.channels, format.rate};
    device->sample_frames = SDL_GetDefaultSampleFramesFromFreq(format.rate);
    SDL_Log("DevSound playback: %d Hz, %d channels", format.rate,
            format.channels);
    return true;
  }

  static void Run(void* absl_nullable data) {
    auto* absl_nonnull self = static_cast<SDL_PrivateAudioData*>(data);
    CTrapCleanup* absl_nullable cleanup = CTrapCleanup::New();
    TInt error = KErrNoMemory;
    if (cleanup != nullptr) {
      TRAP(error, self->RunL());
      delete cleanup;
    }
    self->SignalReady(error);
    SDL_CleanupTLS();
  }

  void RunL() {
    auto* absl_nonnull scheduler = new (ELeave) CActiveScheduler;
    CleanupStack::PushL(scheduler);
    CActiveScheduler::Install(scheduler);
    auto* absl_nonnull stop = new (ELeave) StopWatcher;
    CleanupStack::PushL(stop);
    sink = CMMFDevSound::NewL();
    CleanupStack::PushL(sink);

    const auto volume_key = [](void* absl_nullable, int direction) {
      symbian::sdl3::StepVolume(direction, symbian::sdl3::VolumeSource::kRemCon);
    };
    CBase* absl_nullable volume_keys = nullptr;
    TRAP_IGNORE(volume_keys = symbian::OpenVolumeKeysL(volume_key, nullptr));
    if (volume_keys != nullptr) {
      CleanupStack::PushL(volume_keys);
    }

    bool start = false;
    {
      std::lock_guard lock(stop_mutex);
      if (!stopping) {
        worker_id = RThread().Id();
        stop_status = stop->Arm();
        start = true;
      }
    }
    if (start) {
      TRAPD(error, sink->InitializeL(*this, TFourCC(KMMFFourCCCodePCM16),
                                    EMMFStatePlaying));
      if (error == KErrNone) {
        CActiveScheduler::Start();
        if (initialized) {
          sink->Stop();
        }
      } else {
        SignalReady(error);
      }
      std::lock_guard lock(stop_mutex);
      stop_status = nullptr;
    }
    if (volume_keys != nullptr) {
      CleanupStack::PopAndDestroy(volume_keys);
    }
    CleanupStack::PopAndDestroy(sink);
    CleanupStack::PopAndDestroy(stop);
    CActiveScheduler::Install(nullptr);
    CleanupStack::PopAndDestroy(scheduler);
  }

  void InitializeComplete(TInt error) override {
    if (error == KErrNone) {
      // Prefer the app's configured rate, then the rate SDL asked for, then
      // common device rates.
      const int app_rate = SymbianSdlAudioRate();
      const int rates[] = {app_rate > 0 ? app_rate : device->spec.freq,
                           device->spec.freq, 44100, 48000, 22050, 16000, 8000};
      initialized = true;
      error = symbian::ConfigurePcm16(sink, rates, &format);
      if (error == KErrNone) {
        ApplyVolume();
        error = symbian::StartPcm16(sink);
      }
    }
    SignalReady(error);
    if (error != KErrNone) {
      CActiveScheduler::Stop();
    }
  }

  void ApplyVolume() {
    const int percent = symbian::sdl3::VolumePercent();
    if (percent != applied_volume) {
      applied_volume = percent;
      sink->SetVolume(sink->MaxVolume() * percent / 100);
    }
  }

  void BufferToBeFilled(CMMFBuffer* absl_nonnull buffer) override {
    ApplyVolume();
    auto remaining = symbian::RequestPcm16Samples(buffer, format.channels);
    const auto length = remaining.size();
    while (!remaining.empty()) {
      samples = remaining;
      consumed = 0;
      if (!SDL_PlaybackAudioThreadIterate(device) || consumed == 0) {
        std::ranges::fill(remaining, 0);
        break;
      }
      remaining = remaining.subspan(consumed);
    }
    symbian::SubmitPcm16(sink, buffer, length);
  }

  void PlayError(TInt error) override {
    if (SDL_GetAtomicInt(&device->shutdown)) {
      return;
    }
    if (error == KErrUnderflow && symbian::StartPcm16(sink) == KErrNone) {
      return;
    }
    SDL_AudioDeviceDisconnected(device);
  }

  void ToneFinished(TInt) override {}
  void BufferToBeEmptied(CMMFBuffer* absl_nonnull) override {}
  void RecordError(TInt) override {}
  void ConvertError(TInt) override {}
  void DeviceMessage(TUid, const TDesC8&) override {}

  void SignalReady(TInt error) {
    if (!signalled) {
      signalled = true;
      init_error = error;
      SDL_SignalSemaphore(ready);
    }
  }

  SDL_AudioDevice* absl_nonnull device;
  SDL_Semaphore* absl_nullable ready;
  symbian::JoinThread worker;
  std::mutex stop_mutex;
  TThreadId worker_id;
  TRequestStatus* absl_nullable stop_status = nullptr;
  bool stopping = false;
  bool signalled = false;
  bool initialized = false;
  TInt init_error = KErrGeneral;
  CMMFDevSound* absl_nullable sink = nullptr;
  symbian::Pcm16Format format;
  std::span<std::int16_t> samples;
  std::size_t consumed = 0;
  int applied_volume = -1;
};

namespace {

bool OpenDevice(SDL_AudioDevice* absl_nonnull device) {
  device->hidden = new (std::nothrow) SDL_PrivateAudioData(device);
  return device->hidden != nullptr ? device->hidden->Open() : SDL_OutOfMemory();
}

void CloseDevice(SDL_AudioDevice* absl_nonnull device) {
  delete device->hidden;
}

Uint8* absl_nullable GetBuffer(SDL_AudioDevice* absl_nonnull device,
                               int* absl_nonnull size) {
  auto* absl_nonnull audio = device->hidden;
  *size = std::min(*size, static_cast<int>(audio->samples.size_bytes()));
  audio->consumed = *size / sizeof(std::int16_t);
  return reinterpret_cast<Uint8*>(audio->samples.data());
}

bool InitDevSound(SDL_AudioDriverImpl* absl_nonnull impl) {
  impl->OpenDevice = OpenDevice;
  impl->CloseDevice = CloseDevice;
  impl->GetDeviceBuf = GetBuffer;
  impl->OnlyHasDefaultPlaybackDevice = true;
  impl->ProvidesOwnCallbackThread = true;
  return true;
}

}  // namespace

extern "C" {
AudioBootStrap PRIVATEAUDIO_bootstrap = {
    "devsound", "Symbian DevSound", InitDevSound, false, false};
}
