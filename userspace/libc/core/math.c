#include <stdint.h>
#include <string.h>

#ifdef VOIDC_MATH_HOST_TEST
#define MFN(name) void_m_##name
#else
#include <math.h>
#define MFN(name) name
#endif

static const double KM_PI    = 3.14159265358979323846;
static const double KM_PI_2  = 1.57079632679489661923;
static const double KM_LN2   = 0.69314718055994530942;
static const double KM_LN10  = 2.30258509299404568402;

// ====== bit helpers (IEEE 754 binary64) ======

static uint64_t dbl_to_bits(double x) {
    uint64_t u = 0ULL;
    memcpy(&u, &x, sizeof(u));
    return u;
}

static double bits_to_dbl(uint64_t u) {
    double x = 0.0;
    memcpy(&x, &u, sizeof(x));
    return x;
}

static int dbl_is_nan(double x) {
    uint64_t u = dbl_to_bits(x) & 0x7FFFFFFFFFFFFFFFULL;
    return u > 0x7FF0000000000000ULL;
}

static int dbl_is_inf(double x) {
    uint64_t u = dbl_to_bits(x) & 0x7FFFFFFFFFFFFFFFULL;
    return u == 0x7FF0000000000000ULL;
}

static double dbl_nan(void) {
    return bits_to_dbl(0x7FF8000000000000ULL);
}

static double dbl_inf(void) {
    return bits_to_dbl(0x7FF0000000000000ULL);
}

// ====== fabs / trunc / floor / ceil / round / fmod ======

double MFN(fabs)(double x) {
    return bits_to_dbl(dbl_to_bits(x) & 0x7FFFFFFFFFFFFFFFULL);
}

double MFN(trunc)(double x) {
    if (dbl_is_nan(x) || dbl_is_inf(x)) {
        return x;
    }
    if (MFN(fabs)(x) >= 4503599627370496.0) {
        return x;
    }
    int64_t i = (int64_t)x;
    return (double)i;
}

double MFN(floor)(double x) {
    double t = MFN(trunc)(x);
    if (dbl_is_nan(x) || dbl_is_inf(x)) {
        return x;
    }
    return (x < t) ? (t - 1.0) : t;
}

double MFN(ceil)(double x) {
    double t = MFN(trunc)(x);
    if (dbl_is_nan(x) || dbl_is_inf(x)) {
        return x;
    }
    return (x > t) ? (t + 1.0) : t;
}

double MFN(round)(double x) {
    if (dbl_is_nan(x) || dbl_is_inf(x)) {
        return x;
    }
    return (x >= 0.0) ? MFN(floor)(x + 0.5) : MFN(ceil)(x - 0.5);
}

double MFN(fmod)(double x, double y) {
    if (dbl_is_nan(x) || dbl_is_nan(y) || dbl_is_inf(x) || y == 0.0) {
        return dbl_nan();
    }
    if (dbl_is_inf(y)) {
        return x;
    }
    double q = MFN(trunc)(x / y);
    return x - q * y;
}

// ====== sqrt ======

double MFN(sqrt)(double x) {
    if (dbl_is_nan(x) || x < 0.0) {
        return dbl_nan();
    }
    if (x == 0.0 || dbl_is_inf(x)) {
        return x;
    }
#if defined(__x86_64__) && !defined(_MSC_VER)
    // Intel SDM Vol. 2B, SQRTSD: hardware IEEE-754 double-precision square root.
    double res = 0.0;
    __asm__("sqrtsd %1, %0" : "=x"(res) : "x"(x));
    return res;
#else
    uint64_t u = dbl_to_bits(x);
    int64_t exp = (int64_t)((u >> 52) & 0x7FFULL) - 1023LL;
    uint64_t guess_bits = ((uint64_t)((exp >> 1) + 1023LL) << 52) | ((u & 0x000FFFFFFFFFFFFFULL) >> 1);
    double g = bits_to_dbl(guess_bits);
    for (int i = 0; i < 8; ++i) {
        g = 0.5 * (g + x / g);
    }
    return g;
#endif
}

// ====== exp ======

double MFN(exp)(double x) {
    if (dbl_is_nan(x)) {
        return x;
    }
    if (x > 709.782712893384) {
        return dbl_inf();
    }
    if (x < -745.1332191019412) {
        return 0.0;
    }
    int64_t k = (int64_t)MFN(round)(x / KM_LN2);
    double r = x - (double)k * KM_LN2;

    // Taylor polynomial of degree 12 on |r| <= ln(2)/2 (~0.347) -> error < 1e-15.
    double term = 1.0;
    double sum = 1.0;
    for (int i = 1; i <= 12; ++i) {
        term *= r / (double)i;
        sum += term;
    }

    if (k >= -1022 && k <= 1023) {
        double scale = bits_to_dbl((uint64_t)(k + 1023LL) << 52);
        return sum * scale;
    }
    int64_t half = k / 2;
    double s1 = bits_to_dbl((uint64_t)(half + 1023LL) << 52);
    double s2 = bits_to_dbl((uint64_t)((k - half) + 1023LL) << 52);
    return (sum * s1) * s2;
}

// ====== log / log2 / log10 ======

double MFN(log)(double x) {
    if (dbl_is_nan(x) || x < 0.0) {
        return dbl_nan();
    }
    if (x == 0.0) {
        return -dbl_inf();
    }
    if (dbl_is_inf(x)) {
        return x;
    }
    uint64_t u = dbl_to_bits(x);
    int64_t e = (int64_t)((u >> 52) & 0x7FFULL) - 1023LL;
    double m = bits_to_dbl((u & 0x000FFFFFFFFFFFFFULL) | (1023ULL << 52));
    if (m > 1.41421356237309504880) {
        m *= 0.5;
        ++e;
    }
    // ln(m) = 2 * (y + y^3/3 + y^5/5 + ...) where y = (m - 1)/(m + 1), |y| <= 0.1716.
    double y = (m - 1.0) / (m + 1.0);
    double y2 = y * y;
    double p = y;
    double sum = 0.0;
    for (int i = 1; i <= 21; i += 2) {
        sum += p / (double)i;
        p *= y2;
    }
    return 2.0 * sum + (double)e * KM_LN2;
}

double MFN(log2)(double x) {
    return MFN(log)(x) / KM_LN2;
}

double MFN(log10)(double x) {
    return MFN(log)(x) / KM_LN10;
}

// ====== pow ======

double MFN(pow)(double x, double y) {
    if (y == 0.0) {
        return 1.0;
    }
    if (dbl_is_nan(x) || dbl_is_nan(y)) {
        return dbl_nan();
    }
    if (x == 1.0) {
        return 1.0;
    }
    if (x == 0.0) {
        return (y > 0.0) ? 0.0 : dbl_inf();
    }
    double yi = MFN(trunc)(y);
    if (x < 0.0) {
        if (yi != y) {
            return dbl_nan();
        }
        double mag = MFN(exp)(y * MFN(log)(-x));
        int64_t odd = ((int64_t)yi) & 1LL;
        return odd ? -mag : mag;
    }
    return MFN(exp)(y * MFN(log)(x));
}

// ====== sin / cos / tan ======

static double sin_reduced_private(double r) {
    double r2 = r * r;
    double term = r;
    double sum = r;
    for (int i = 1; i <= 8; ++i) {
        term = -term * r2 / (double)((2 * i) * (2 * i + 1));
        sum += term;
    }
    return sum;
}

static double cos_reduced_private(double r) {
    double r2 = r * r;
    double term = 1.0;
    double sum = 1.0;
    for (int i = 1; i <= 8; ++i) {
        term = -term * r2 / (double)((2 * i - 1) * (2 * i));
        sum += term;
    }
    return sum;
}

double MFN(sin)(double x) {
    if (dbl_is_nan(x) || dbl_is_inf(x)) {
        return dbl_nan();
    }
    int64_t q = (int64_t)MFN(round)(x / KM_PI_2);
    double r = x - (double)q * KM_PI_2;
    switch (q & 3LL) {
    case 0:  return sin_reduced_private(r);
    case 1:  return cos_reduced_private(r);
    case 2:  return -sin_reduced_private(r);
    default: return -cos_reduced_private(r);
    }
}

double MFN(cos)(double x) {
    if (dbl_is_nan(x) || dbl_is_inf(x)) {
        return dbl_nan();
    }
    int64_t q = (int64_t)MFN(round)(x / KM_PI_2);
    double r = x - (double)q * KM_PI_2;
    switch (q & 3LL) {
    case 0:  return cos_reduced_private(r);
    case 1:  return -sin_reduced_private(r);
    case 2:  return -cos_reduced_private(r);
    default: return sin_reduced_private(r);
    }
}

double MFN(tan)(double x) {
    return MFN(sin)(x) / MFN(cos)(x);
}

// ====== atan / atan2 / asin / acos / hypot ======

double MFN(atan)(double x) {
    if (dbl_is_nan(x)) {
        return x;
    }
    int neg = 0;
    if (x < 0.0) {
        neg = 1;
        x = -x;
    }
    if (dbl_is_inf(x)) {
        return neg ? -KM_PI_2 : KM_PI_2;
    }
    // Range reduction: atan(x) = pi/2 - atan(1/x) for x > 1; half-angle for x > 0.25.
    double offset = 0.0;
    double scale = 1.0;
    if (x > 1.0) {
        x = 1.0 / x;
        offset = KM_PI_2;
        scale = -1.0;
    }
    // Apply atan(x) = 2 * atan(x / (1 + sqrt(1 + x^2))) twice so |x| <= 0.25.
    for (int k = 0; k < 2; ++k) {
        x = x / (1.0 + MFN(sqrt)(1.0 + x * x));
        scale *= 2.0;
    }
    double x2 = x * x;
    double term = x;
    double sum = x;
    for (int i = 1; i <= 12; ++i) {
        term = -term * x2;
        sum += term / (double)(2 * i + 1);
    }
    double res = offset + scale * sum;
    return neg ? -res : res;
}

double MFN(atan2)(double y, double x) {
    if (dbl_is_nan(x) || dbl_is_nan(y)) {
        return dbl_nan();
    }
    if (x > 0.0) {
        return MFN(atan)(y / x);
    }
    if (x < 0.0) {
        return (y >= 0.0) ? (MFN(atan)(y / x) + KM_PI) : (MFN(atan)(y / x) - KM_PI);
    }
    if (y > 0.0) {
        return KM_PI_2;
    }
    if (y < 0.0) {
        return -KM_PI_2;
    }
    return 0.0;
}

double MFN(asin)(double x) {
    if (dbl_is_nan(x) || x < -1.0 || x > 1.0) {
        return dbl_nan();
    }
    return MFN(atan2)(x, MFN(sqrt)(1.0 - x * x));
}

double MFN(acos)(double x) {
    if (dbl_is_nan(x) || x < -1.0 || x > 1.0) {
        return dbl_nan();
    }
    return MFN(atan2)(MFN(sqrt)(1.0 - x * x), x);
}

double MFN(hypot)(double x, double y) {
    x = MFN(fabs)(x);
    y = MFN(fabs)(y);
    if (x < y) {
        double tmp = x;
        x = y;
        y = tmp;
    }
    if (x == 0.0) {
        return 0.0;
    }
    double r = y / x;
    return x * MFN(sqrt)(1.0 + r * r);
}

// ====== float wrappers ======

#ifndef VOIDC_MATH_HOST_TEST

float fabsf(float x) { return (float)fabs((double)x); }
float floorf(float x) { return (float)floor((double)x); }
float ceilf(float x) { return (float)ceil((double)x); }
float truncf(float x) { return (float)trunc((double)x); }
float roundf(float x) { return (float)round((double)x); }
float fmodf(float x, float y) { return (float)fmod((double)x, (double)y); }
float sqrtf(float x) { return (float)sqrt((double)x); }
float expf(float x) { return (float)exp((double)x); }
float logf(float x) { return (float)log((double)x); }
float powf(float x, float y) { return (float)pow((double)x, (double)y); }
float sinf(float x) { return (float)sin((double)x); }
float cosf(float x) { return (float)cos((double)x); }
float tanf(float x) { return (float)tan((double)x); }
float atanf(float x) { return (float)atan((double)x); }
float atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }

#endif
