/* Sine, power and the like with the same digits on every computer, which each system's own library does not promise: two
   players' games would drift apart. Only + - * / and square roots, which are exact everywhere, as long as the compiler does not
   join two of them into one (-ffp-contract=off in build.sh, which also puts these in place of the usual names). The
   polynomials are those of Sun's fdlibm, which the console's library used too. */
#include <stdint.h>
#include <string.h>
#pragma STDC FP_CONTRACT OFF
static double ks(double x) { double z = x * x; return x + x * z * (-1.66666666666666324348e-01 + z * (8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10))))); }
static double kc(double x) { double z = x * x; return 1 - z / 2 + z * z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * (2.48015872894767294178e-05 + z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11))))); }
static double red(double x, int* q) { if (!(x < 1e9 && x > -1e9)) { *q = 0; return 0; } double n = x * 6.36619772367581382433e-01; long long k = (long long)(n < 0 ? n - 0.5 : n + 0.5); *q = (int)(k & 3); return (x - k * 1.57079632673412561417e+00) - k * 6.07710050650619224932e-11; }
double same_sin(double x) { int q; double r = red(x, &q); double v = q & 1 ? kc(r) : ks(r); return q & 2 ? -v : v; }
double same_cos(double x) { int q; double r = red(x, &q); double v = q & 1 ? ks(r) : kc(r); return q == 1 || q == 2 ? -v : v; }
double same_tan(double x) { return same_sin(x) / same_cos(x); }
double same_atan(double x) {
    static const double a[] = {3.33333333333329318027e-01, -1.99999999998764832476e-01, 1.42857142725034663711e-01, -1.11111104054623557880e-01, 9.09088713343650656196e-02, -7.69187620504482999495e-02, 6.66107313738753120669e-02, -5.83357013379057348645e-02, 4.97687799461593236017e-02, -3.65315727442169155270e-02, 1.62858201153657823623e-02};
    double s = x < 0 ? -1 : 1, base; x *= s; if (x != x) return x;
    if (x < 0.4375) base = 0; else if (x < 0.6875) base = 4.63647609000806093515e-01, x = (2 * x - 1) / (2 + x); else if (x < 1.1875) base = 7.85398163397448278999e-01, x = (x - 1) / (x + 1);
    else if (x < 2.4375) base = 9.82793723247329054082e-01, x = (x - 1.5) / (1 + 1.5 * x); else base = 1.57079632679489655800e+00, x = -1 / x;
    double z = x * x, p = 0; for (int i = 10; i >= 0; i--) p = a[i] + z * p; return s * (base + (x - x * z * p));
}
double same_atan2(double y, double x) {
    const double pi = 3.14159265358979311600e+00;
    if (x == 0 && y == 0) { int64_t b; memcpy(&b, &x, 8); return b < 0 ? (1 / y < 0 ? -pi : pi) : y; }
    if (x == 0) return y > 0 ? pi / 2 : -pi / 2;
    double v = same_atan(y / x); return x > 0 ? v : (y < 0 || (y == 0 && 1 / y < 0)) ? v - pi : v + pi;
}
double same_asin(double x) { return same_atan2(x, __builtin_sqrt((1 - x) * (1 + x))); }
double same_acos(double x) { return same_atan2(__builtin_sqrt((1 - x) * (1 + x)), x); }
double same_log(double x) { uint64_t b; memcpy(&b, &x, 8); int e = (int)(b >> 52 & 2047) - 1023; b = (b & 0xfffffffffffffull) | 1023ull << 52; memcpy(&x, &b, 8); if (x > 1.41421356237) x /= 2, e++; double f = (x - 1) / (x + 1), z = f * f, s = 0; for (int i = 23; i > 0; i -= 2) s = 1.0 / i + z * s; return 2 * f * s + e * 6.93147180559945286227e-01; }
double same_exp(double x) { if (x > 700) x = 700; if (x < -700) return 0; int k = (int)(x * 1.44269504088896338700 + (x < 0 ? -0.5 : 0.5)); double r = x - k * 6.93147180559945286227e-01, s = 1; for (int i = 14; i > 0; i--) s = 1 + r * s / i; uint64_t b = (uint64_t)(k + 1023) << 52; double p; memcpy(&p, &b, 8); return s * p; }
double same_pow(double x, double y) { if (y == 0) return 1; if (x == 0) return 0; if (x < 0) { long long n = (long long)y; double v = same_exp(y * same_log(-x)); return n & 1 ? -v : v; } return x == 1 ? 1 : same_exp(y * same_log(x)); }
float same_sinf(float x) { return (float)same_sin(x); }
float same_cosf(float x) { return (float)same_cos(x); }
float same_tanf(float x) { return (float)same_tan(x); }
float same_atan2f(float y, float x) { return (float)same_atan2(y, x); }
float same_atanf(float x) { return (float)same_atan(x); }
float same_asinf(float x) { return (float)same_asin(x); }
float same_acosf(float x) { return (float)same_acos(x); }
float same_powf(float x, float y) { return (float)same_pow(x, y); }
