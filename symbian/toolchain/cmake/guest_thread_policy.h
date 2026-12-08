// SPDX-License-Identifier: Apache-2.0

#ifndef SYMBIAN_GUEST_THREAD_POLICY_H_
#define SYMBIAN_GUEST_THREAD_POLICY_H_

#include <cerrno>
#include <cstddef>
#include <span>

#include <absl/base/nullability.h>
#include <pthread.h>

namespace symbian::internal {

using PthreadEntry = void* absl_nullable(void* absl_nullable);
using PthreadCreate = int(pthread_t* absl_nonnull,
                          pthread_attr_t* absl_nullable,
                          PthreadEntry* absl_nonnull, void* absl_nullable);

inline int CreateThreadWithStackSizes(
    PthreadCreate* absl_nonnull create, pthread_t* absl_nonnull thread,
    PthreadEntry* absl_nonnull entry, void* absl_nullable argument,
    std::span<const std::size_t> stack_sizes) {
  int result = EINVAL;
  for (const auto size : stack_sizes) {
    pthread_attr_t attributes;
    result = pthread_attr_init(&attributes);
    if (result != 0) {
      return result;
    }
    result = pthread_attr_setstacksize(&attributes, size);
    if (result == 0) {
      result = create(thread, &attributes, entry, argument);
    }
    pthread_attr_destroy(&attributes);
    if (result == 0) {
      return 0;
    }
  }
  return result;
}

}  // namespace symbian::internal

#endif
