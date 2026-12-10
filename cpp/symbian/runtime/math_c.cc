#include <bit>
#include <cstdint>
#include <cstdlib>

#include <absl/base/nullability.h>
#include <math.h>

namespace {

std::uint64_t NanPayload(const char* absl_nullable tag) {
  if (tag == nullptr || *tag == '\0') {
    return 0;
  }
  char* absl_nullable end = nullptr;
  const unsigned long long value = std::strtoull(tag, &end, 0);
  return end != tag && *end == '\0' ? value : 0;
}

}  // namespace

extern "C" float ldexpf(float value, int exponent) {
  return scalbnf(value, exponent);
}

extern "C" long double ldexpl(long double value, int exponent) {
  static_assert(sizeof(long double) == sizeof(double));
  return ldexp(static_cast<double>(value), exponent);
}

extern "C" double nan(const char* absl_nonnull tag) {
  constexpr std::uint64_t kQuietNan = 0x7ff8000000000000ULL;
  constexpr std::uint64_t kPayloadMask = 0x0007ffffffffffffULL;
  return std::bit_cast<double>(kQuietNan | (NanPayload(tag) & kPayloadMask));
}

extern "C" float nanf(const char* absl_nonnull tag) {
  constexpr std::uint32_t kQuietNan = 0x7fc00000U;
  constexpr std::uint32_t kPayloadMask = 0x003fffffU;
  return std::bit_cast<float>(
      kQuietNan | static_cast<std::uint32_t>(NanPayload(tag) & kPayloadMask));
}

// Exact for powers of two; other inputs go through log so that domain and
// pole errors match OpenC's.
extern "C" double log2(double value) {
  if (value > 0.0 && isfinite(value)) {
    int exponent;
    if (frexp(value, &exponent) == 0.5) {
      return exponent - 1;
    }
  }
  return log(value) * 1.4426950408889634074;
}

extern "C" float log2f(float value) {
  return static_cast<float>(log2(value));
}

static_assert(sizeof(long double) == sizeof(double));

#define SYMBIAN_LONG_DOUBLE_1(name)               \
  extern "C" long double name##l(long double x) { \
    return name(x);                               \
  }
#define SYMBIAN_LONG_DOUBLE_2(name)                              \
  extern "C" long double name##l(long double x, long double y) { \
    return name(x, y);                                           \
  }
SYMBIAN_LONG_DOUBLE_1(acos)
SYMBIAN_LONG_DOUBLE_1(acosh)
SYMBIAN_LONG_DOUBLE_1(asin)
SYMBIAN_LONG_DOUBLE_1(asinh)
SYMBIAN_LONG_DOUBLE_1(atan)
SYMBIAN_LONG_DOUBLE_1(atanh)
SYMBIAN_LONG_DOUBLE_1(cbrt)
SYMBIAN_LONG_DOUBLE_1(ceil)
SYMBIAN_LONG_DOUBLE_1(cos)
SYMBIAN_LONG_DOUBLE_1(cosh)
SYMBIAN_LONG_DOUBLE_1(erf)
SYMBIAN_LONG_DOUBLE_1(erfc)
SYMBIAN_LONG_DOUBLE_1(exp)
SYMBIAN_LONG_DOUBLE_1(exp2)
SYMBIAN_LONG_DOUBLE_1(expm1)
SYMBIAN_LONG_DOUBLE_1(floor)
SYMBIAN_LONG_DOUBLE_1(lgamma)
SYMBIAN_LONG_DOUBLE_1(log)
SYMBIAN_LONG_DOUBLE_1(log10)
SYMBIAN_LONG_DOUBLE_1(log1p)
SYMBIAN_LONG_DOUBLE_1(log2)
SYMBIAN_LONG_DOUBLE_1(logb)
SYMBIAN_LONG_DOUBLE_1(nearbyint)
SYMBIAN_LONG_DOUBLE_1(rint)
SYMBIAN_LONG_DOUBLE_1(round)
SYMBIAN_LONG_DOUBLE_1(sin)
SYMBIAN_LONG_DOUBLE_1(sinh)
SYMBIAN_LONG_DOUBLE_1(sqrt)
SYMBIAN_LONG_DOUBLE_1(tan)
SYMBIAN_LONG_DOUBLE_1(tanh)
SYMBIAN_LONG_DOUBLE_2(atan2)
SYMBIAN_LONG_DOUBLE_2(fmod)
SYMBIAN_LONG_DOUBLE_2(hypot)
SYMBIAN_LONG_DOUBLE_2(nextafter)
SYMBIAN_LONG_DOUBLE_2(pow)
SYMBIAN_LONG_DOUBLE_2(remainder)
#undef SYMBIAN_LONG_DOUBLE_1
#undef SYMBIAN_LONG_DOUBLE_2

extern "C" long double fmal(long double x, long double y, long double z) {
  return fma(x, y, z);
}

extern "C" long double frexpl(long double x, int* absl_nonnull exponent) {
  return frexp(x, exponent);
}

extern "C" long double modfl(long double x, long double* absl_nonnull integral) {
  double integer_part;
  const double fraction = modf(x, &integer_part);
  *integral = integer_part;
  return fraction;
}

extern "C" long double remquol(long double x, long double y, int* absl_nonnull quotient) {
  return remquo(x, y, quotient);
}

extern "C" long double scalbnl(long double x, int exponent) {
  return scalbn(x, exponent);
}
