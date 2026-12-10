// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>

#include "guest_thread_policy.h"

extern "C" void SymbianRuntimeThreadCacheEnter();
extern "C" void SymbianRuntimeThreadCacheLeave();

using symbian::internal::PthreadEntry;

extern "C" symbian::internal::PthreadCreate __real_pthread_create;

namespace {

struct ThreadStart {
  PthreadEntry* absl_nonnull entry;
  void* absl_nullable argument;
};

void* absl_nullable Run(void* absl_nullable data) {
  auto* absl_nonnull start = static_cast<ThreadStart*>(data);
  const ThreadStart entry = *start;
  std::free(start);
  SymbianRuntimeThreadCacheEnter();
  void* absl_nullable result = entry.entry(entry.argument);
  SymbianRuntimeThreadCacheLeave();
  return result;
}

}  // namespace

extern "C" int __wrap_pthread_create(
    pthread_t* absl_nonnull thread,
    pthread_attr_t* absl_nullable attributes,
    PthreadEntry* absl_nonnull entry, void* absl_nullable argument) {
  if (attributes != nullptr) {
    return __real_pthread_create(thread, attributes, entry, argument);
  }
  auto* absl_nullable start =
      static_cast<ThreadStart*>(std::malloc(sizeof(ThreadStart)));
  if (start == nullptr) {
    return ENOMEM;
  }
  *start = {.entry = entry, .argument = argument};
  constexpr std::size_t stack_sizes[] = {SYMBIAN_STD_THREAD_STACK_BYTES};
  const int result = symbian::internal::CreateThreadWithStackSizes(
      __real_pthread_create, thread, Run, start, stack_sizes);
  if (result != 0) {
    std::free(start);
  }
  return result;
}
