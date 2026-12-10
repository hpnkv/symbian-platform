#include <cstdlib>
#include <string>
#include <thread>

#include <absl/base/nullability.h>
#include <pthread.h>

void LogProbe(const char* absl_nonnull message);

namespace {

struct Left {
  virtual ~Left() = default;
};

struct Right {
  virtual ~Right() = default;
};

struct Both : Left, Right {};

[[gnu::noinline]] Right* absl_nullable CrossCast(Left* absl_nonnull value) {
  return dynamic_cast<Right*>(value);
}

int g_worker_destruction = 0;
int g_main_destruction = 0;
thread_local int tls_id = 4;

struct ThreadValue {
  ~ThreadValue() {
    if (tls_id == 7 && text == "worker") {
      ++g_worker_destruction;
    } else if (tls_id == 11 && text == "main") {
      ++g_main_destruction;
    }
  }

  std::string text;
};

ThreadValue& GetThreadValue() {
  thread_local ThreadValue value;
  return value;
}

void* absl_nullable Worker(void* absl_nullable argument) {
  auto* absl_nonnull passed = static_cast<bool*>(argument);
  ThreadValue& value = GetThreadValue();
  *passed = value.text.empty() && tls_id == 4;
  tls_id = 7;
  value.text = "worker";
  return nullptr;
}

struct ExitCheck {
  ~ExitCheck() {
    if (armed) {
      if (g_main_destruction != 1) {
        LogProbe("main TLS destructor failed");
        std::abort();
      }
      LogProbe("passed");
    }
  }

  bool armed = false;
};

ExitCheck g_exit_check;

}  // namespace

int main() {
  Both both;
  Left left;
  if (CrossCast(&both) != static_cast<Right*>(&both) || CrossCast(&left)) {
    LogProbe("RTTI cross-cast failed");
    return -121;
  }

  ThreadValue& value = GetThreadValue();
  tls_id = 11;
  value.text = "main";
  bool isolated = false;
  pthread_t worker{};
  if (pthread_create(&worker, nullptr, Worker, &isolated) != 0 ||
      pthread_join(worker, nullptr) != 0) {
    LogProbe("pthread create or join failed");
    return -122;
  }
  if (!isolated || g_worker_destruction != 1 || tls_id != 11 ||
      value.text != "main") {
    LogProbe("worker TLS isolation or destructor failed");
    return -123;
  }
  bool standard_isolated = false;
  std::thread standard_worker([&] { Worker(&standard_isolated); });
  standard_worker.join();
  if (!standard_isolated || g_worker_destruction != 2 || tls_id != 11 ||
      value.text != "main") {
    LogProbe("std::thread join or TLS lifecycle failed");
    return -124;
  }
  g_exit_check.armed = true;
  return 0;
}
