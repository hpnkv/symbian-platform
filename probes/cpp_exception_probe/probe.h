#ifndef SYMBIAN_PROBES_CPP_EXCEPTION_PROBE_PROBE_H_
#define SYMBIAN_PROBES_CPP_EXCEPTION_PROBE_PROBE_H_

#include <absl/base/nullability.h>
#include <exception>

struct ProbeError final : std::exception {
  int code = 7;
};

[[noreturn]] void ThrowWithGuard(int* absl_nonnull destroyed);
[[noreturn]] void ThrowRuntimeError();

#endif  // SYMBIAN_PROBES_CPP_EXCEPTION_PROBE_PROBE_H_
