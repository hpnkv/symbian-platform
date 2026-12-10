// SPDX-License-Identifier: Apache-2.0

#include <cerrno>
#include <cstdlib>

#include "guest_thread_policy.h"
#include "symbian_guest_services.h"

extern "C" void SymbianRuntimeThreadCacheEnter();
extern "C" void SymbianRuntimeThreadCacheLeave();

namespace symbian {

JoinThread::~JoinThread() {
  if (joinable()) {
    join();
  }
}

int JoinThread::Start(Entry* absl_nonnull entry, void* absl_nullable argument,
                      std::span<const std::size_t> stack_sizes) {
  if (active_) {
    return EBUSY;
  }
  entry_ = entry;
  argument_ = argument;
  const int result = internal::CreateThreadWithStackSizes(
      pthread_create, &thread_, Run, this, stack_sizes);
  active_ = result == 0;
  return result;
}

void JoinThread::join() {
  if (!active_ || pthread_join(thread_, nullptr) != 0) {
    std::abort();
  }
  active_ = false;
}

void* absl_nullable JoinThread::Run(void* absl_nullable self) {
  auto* absl_nonnull thread = static_cast<JoinThread*>(self);
  SymbianRuntimeThreadCacheEnter();
  thread->entry_(thread->argument_);
  SymbianRuntimeThreadCacheLeave();
  return nullptr;
}

}  // namespace symbian
