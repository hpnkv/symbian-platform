#ifndef SYMBIAN_RUNTIME_MATH_H_
#define SYMBIAN_RUNTIME_MATH_H_

// OpenC's libm_aliases.h rewrites distinct C++ math overload names (for
// example nexttoward to nextafter). Its declarations remain available, but
// the macro aliases must not alter modern libc++ definitions.
#ifdef __cplusplus
#define __LIBM_ALIASES_H__
#endif
#include_next <math.h>

#ifdef __SYMBIAN32__
#ifdef __cplusplus
extern "C" {
#endif
// OpenC exposes scalbnf on-device but suppresses its ldexpf alias in the
// Symbian header. The SDK supplies the standard entry point in math_c.cc.
float ldexpf(float value, int exponent);
long double ldexpl(long double value, int exponent);
double nan(const char* tag);
float nanf(const char* tag);
// OpenC libm has no log2 entry points.
double log2(double value);
float log2f(float value);
#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
// OpenC declares its long double functions only through the aliases disabled
// above. libc++ uses these names, so math_c.cc provides them in terms of the
// double functions, which share the long double representation on ARM EABI.
extern "C" {
long double acosl(long double x);
long double acoshl(long double x);
long double asinl(long double x);
long double asinhl(long double x);
long double atanl(long double x);
long double atanhl(long double x);
long double cbrtl(long double x);
long double ceill(long double x);
long double cosl(long double x);
long double coshl(long double x);
long double erfl(long double x);
long double erfcl(long double x);
long double expl(long double x);
long double exp2l(long double x);
long double expm1l(long double x);
long double floorl(long double x);
long double lgammal(long double x);
long double logl(long double x);
long double log10l(long double x);
long double log1pl(long double x);
long double log2l(long double x);
long double logbl(long double x);
long double nearbyintl(long double x);
long double rintl(long double x);
long double roundl(long double x);
long double sinl(long double x);
long double sinhl(long double x);
long double sqrtl(long double x);
long double tanl(long double x);
long double tanhl(long double x);
long double atan2l(long double x, long double y);
long double fmodl(long double x, long double y);
long double hypotl(long double x, long double y);
long double nextafterl(long double x, long double y);
long double powl(long double x, long double y);
long double remainderl(long double x, long double y);
long double fmal(long double x, long double y, long double z);
long double frexpl(long double x, int* exponent);
long double modfl(long double x, long double* integral);
long double remquol(long double x, long double y, int* quotient);
long double scalbnl(long double x, int exponent);
}
#endif
#endif

#endif  // SYMBIAN_RUNTIME_MATH_H_
