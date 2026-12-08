#include <stdexcept>

#include "probe.h"

namespace {

struct Guard {
  int* absl_nonnull destroyed;

  ~Guard() { ++*destroyed; }
};

}  // namespace

[[noreturn]] void ThrowWithGuard(int* absl_nonnull destroyed) {
  Guard guard{destroyed};
  throw ProbeError{};
}

[[noreturn]] void ThrowRuntimeError() {
  throw std::runtime_error("guest runtime exception");
}
