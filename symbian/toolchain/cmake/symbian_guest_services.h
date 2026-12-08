// SPDX-License-Identifier: Apache-2.0

#ifndef SYMBIAN_GUEST_SERVICES_H_
#define SYMBIAN_GUEST_SERVICES_H_

#include <cstddef>
#include <span>
#include <string>

#include <absl/base/nullability.h>
#include <pthread.h>

namespace symbian {

class JoinThread {
 public:
  using Entry = void(void* absl_nullable);
  JoinThread() = default;
  JoinThread(const JoinThread&) = delete;
  JoinThread& operator=(const JoinThread&) = delete;
  ~JoinThread();

  // Try each requested stack size until Open C creates the worker.
  int Start(Entry* absl_nonnull entry, void* absl_nullable argument,
            std::span<const std::size_t> stack_sizes);

  bool joinable() const { return active_; }

  void join();

 private:
  static void* absl_nullable Run(void* absl_nullable self);

  pthread_t thread_{};
  Entry* absl_nullable entry_ = nullptr;
  void* absl_nullable argument_ = nullptr;
  bool active_ = false;
};

// The executable's drive and security ID, including a trailing separator.
std::string PrivateDataPath();

}  // namespace symbian

#endif
