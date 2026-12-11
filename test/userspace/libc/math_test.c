#include <assert.h>
#include <math.h>
#include <stdio.h>

double void_m_fabs(double x);
double void_m_floor(double x);
double void_m_ceil(double x);
double void_m_trunc(double x);
double void_m_round(double x);
double void_m_fmod(double x, double y);
double void_m_sqrt(double x);
double void_m_exp(double x);
double void_m_log(double x);
double void_m_pow(double x, double y);
double void_m_sin(double x);
double void_m_cos(double x);
double void_m_tan(double x);
double void_m_atan(double x);
double void_m_atan2(double y, double x);
double void_m_asin(double x);
double void_m_acos(double x);
double void_m_hypot(double x, double y);

// ====== near_equal ======

static int near_equal(double a, double b, double tol) {
    double diff = fabs(a - b);
    double scale = fabs(b) > 1.0 ? fabs(b) : 1.0;
    return diff <= tol * scale;
}

// ====== main ======

int main(void) {
    assert(void_m_fabs(-3.5) == 3.5);
    assert(void_m_floor(-2.3) == -3.0);
    assert(void_m_floor(2.9) == 2.0);
    assert(void_m_ceil(-2.9) == -2.0);
    assert(void_m_ceil(2.1) == 3.0);
    assert(void_m_trunc(-2.9) == -2.0);
    assert(void_m_round(2.5) == 3.0);
    assert(void_m_round(-2.5) == -3.0);
    assert(near_equal(void_m_fmod(7.5, 2.0), 1.5, 1e-12));

    const double pts[] = {0.01, 0.25, 0.5, 1.0, 2.0, 3.141592653589793, 10.0, 42.7};
    for (size_t i = 0U; i < sizeof(pts) / sizeof(pts[0]); ++i) {
        double x = pts[i];
        assert(near_equal(void_m_sqrt(x), sqrt(x), 1e-12));
        assert(near_equal(void_m_log(x), log(x), 1e-12));
        if (x < 20.0) {
            assert(near_equal(void_m_exp(x), exp(x), 1e-12));
            assert(near_equal(void_m_exp(-x), exp(-x), 1e-12));
        }
    }

    const double angles[] = {-10.0, -3.14, -1.5, -0.5, 0.0, 0.5, 1.0, 2.5, 6.0, 12.34};
    for (size_t i = 0U; i < sizeof(angles) / sizeof(angles[0]); ++i) {
        double a = angles[i];
        assert(near_equal(void_m_sin(a), sin(a), 1e-12));
        assert(near_equal(void_m_cos(a), cos(a), 1e-12));
        assert(near_equal(void_m_tan(a), tan(a), 1e-12));
        assert(near_equal(void_m_atan(a), atan(a), 1e-12));
    }

    assert(near_equal(void_m_pow(2.0, 10.0), 1024.0, 1e-12));
    assert(near_equal(void_m_pow(9.0, 0.5), 3.0, 1e-12));
    assert(near_equal(void_m_pow(-2.0, 3.0), -8.0, 1e-12));
    assert(near_equal(void_m_atan2(1.0, 1.0), atan2(1.0, 1.0), 1e-12));
    assert(near_equal(void_m_atan2(1.0, -1.0), atan2(1.0, -1.0), 1e-12));
    assert(near_equal(void_m_atan2(-1.0, -1.0), atan2(-1.0, -1.0), 1e-12));
    assert(near_equal(void_m_asin(0.5), asin(0.5), 1e-12));
    assert(near_equal(void_m_acos(0.5), acos(0.5), 1e-12));
    assert(near_equal(void_m_hypot(3.0, 4.0), 5.0, 1e-12));

    // Edge cases: NaN/Inf.
    assert(isnan(void_m_sqrt(-1.0)));
    assert(isnan(void_m_log(-1.0)));
    assert(isinf(void_m_exp(1000.0)));
    assert(void_m_exp(-1000.0) == 0.0);

    puts("USERSPACE_LIBC_MATH_HOST_OK");
    return 0;
}
