/* With SP_USE_FLOAT32 (sp_types.h), the <math.h> functions called with a float go to their
   float versions, as <tgmath.h> sends them: on a target whose FPU has single precision only, a
   double call is done in software. A double argument still calls the double version, so the code
   that means double (a Bignum's conversion, sp_dtoa) keeps its precision, and so does the C of
   an ffi_source. (A macro does not expand inside its own expansion: the name there is the
   function. A C library may define one of these names as a macro of its own, as newlib does
   log2, so each is undefined first.) spinel_rt.h includes this right after <math.h>. Without
   SP_USE_FLOAT32 this is empty. */
#ifndef SP_FLOAT32_MATH_H
#define SP_FLOAT32_MATH_H

#if SP_USE_FLOAT32

#undef sin
#define sin(x) _Generic((x), float: sinf, default: sin)(x)
#undef cos
#define cos(x) _Generic((x), float: cosf, default: cos)(x)
#undef tan
#define tan(x) _Generic((x), float: tanf, default: tan)(x)
#undef asin
#define asin(x) _Generic((x), float: asinf, default: asin)(x)
#undef acos
#define acos(x) _Generic((x), float: acosf, default: acos)(x)
#undef atan
#define atan(x) _Generic((x), float: atanf, default: atan)(x)
#undef sinh
#define sinh(x) _Generic((x), float: sinhf, default: sinh)(x)
#undef cosh
#define cosh(x) _Generic((x), float: coshf, default: cosh)(x)
#undef tanh
#define tanh(x) _Generic((x), float: tanhf, default: tanh)(x)
#undef asinh
#define asinh(x) _Generic((x), float: asinhf, default: asinh)(x)
#undef acosh
#define acosh(x) _Generic((x), float: acoshf, default: acosh)(x)
#undef atanh
#define atanh(x) _Generic((x), float: atanhf, default: atanh)(x)
#undef exp
#define exp(x) _Generic((x), float: expf, default: exp)(x)
#undef exp2
#define exp2(x) _Generic((x), float: exp2f, default: exp2)(x)
#undef expm1
#define expm1(x) _Generic((x), float: expm1f, default: expm1)(x)
#undef log
#define log(x) _Generic((x), float: logf, default: log)(x)
#undef log2
#define log2(x) _Generic((x), float: log2f, default: log2)(x)
#undef log10
#define log10(x) _Generic((x), float: log10f, default: log10)(x)
#undef log1p
#define log1p(x) _Generic((x), float: log1pf, default: log1p)(x)
#undef sqrt
#define sqrt(x) _Generic((x), float: sqrtf, default: sqrt)(x)
#undef cbrt
#define cbrt(x) _Generic((x), float: cbrtf, default: cbrt)(x)
#undef fabs
#define fabs(x) _Generic((x), float: fabsf, default: fabs)(x)
#undef floor
#define floor(x) _Generic((x), float: floorf, default: floor)(x)
#undef ceil
#define ceil(x) _Generic((x), float: ceilf, default: ceil)(x)
#undef round
#define round(x) _Generic((x), float: roundf, default: round)(x)
#undef trunc
#define trunc(x) _Generic((x), float: truncf, default: trunc)(x)
#undef erf
#define erf(x) _Generic((x), float: erff, default: erf)(x)
#undef erfc
#define erfc(x) _Generic((x), float: erfcf, default: erfc)(x)
#undef lgamma
#define lgamma(x) _Generic((x), float: lgammaf, default: lgamma)(x)
#undef tgamma
#define tgamma(x) _Generic((x), float: tgammaf, default: tgamma)(x)
#undef atan2
#define atan2(x, y) _Generic((x) + (y), float: atan2f, default: atan2)(x, y)
#undef pow
#define pow(x, y) _Generic((x) + (y), float: powf, default: pow)(x, y)
#undef hypot
#define hypot(x, y) _Generic((x) + (y), float: hypotf, default: hypot)(x, y)
#undef fmod
#define fmod(x, y) _Generic((x) + (y), float: fmodf, default: fmod)(x, y)
#undef remainder
#define remainder(x, y) _Generic((x) + (y), float: remainderf, default: remainder)(x, y)
#undef copysign
#define copysign(x, y) _Generic((x) + (y), float: copysignf, default: copysign)(x, y)
#undef nextafter
#define nextafter(x, y) _Generic((x) + (y), float: nextafterf, default: nextafter)(x, y)
#undef fmin
#define fmin(x, y) _Generic((x) + (y), float: fminf, default: fmin)(x, y)
#undef fmax
#define fmax(x, y) _Generic((x) + (y), float: fmaxf, default: fmax)(x, y)
#undef modf
#define modf(x, p) _Generic((p), float *: modff, default: modf)(x, p)   /* by where it stores */
#undef frexp
#define frexp(x, e) _Generic((x), float: frexpf, default: frexp)(x, e)
#undef ldexp
#define ldexp(x, e) _Generic((x), float: ldexpf, default: ldexp)(x, e)

#endif /* SP_USE_FLOAT32 */

#endif /* SP_FLOAT32_MATH_H */
