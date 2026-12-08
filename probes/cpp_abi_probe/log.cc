#include <absl/base/nullability.h>
#include <e32debug.h>

void LogProbe(const char* absl_nonnull message) {
  RDebug::Printf("SDK_CPP_ABI_PROBE %s", message);
}
