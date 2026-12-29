// The kernel polynomials and the reduction by pi/2 are fdlibm's (Sun Microsystems, 1993:
// "Permission to use, copy, modify, and distribute this software is freely granted, provided
// that this notice is preserved."). The reduction here covers arguments up to about 800000
// radians, far beyond any angle in the game.
#include "jsmath.h"

#include <math.h>

static double kernel_sin(double x, double y) {
  static const double S1 = -1.66666666666666324348e-01, S2 = 8.33333333332248946124e-03, S3 = -1.98412698298579493134e-04,
    S4 = 2.75573137070700676789e-06, S5 = -2.50507602534068634195e-08, S6 = 1.58969099521155010221e-10;
  const double z = x * x, v = z * x, r = S2 + z * (S3 + z * (S4 + z * (S5 + z * S6)));
  return x - ((z * (0.5 * y - v * r) - y) - v * S1);
}

static double kernel_cos(double x, double y) {
  static const double C1 = 4.16666666666666019037e-02, C2 = -1.38888888888741095749e-03, C3 = 2.48015872894767294178e-05,
    C4 = -2.75573143513906633035e-07, C5 = 2.08757232129817482790e-09, C6 = -1.13596475577881948265e-11;
  const double z = x * x, r = z * (C1 + z * (C2 + z * (C3 + z * (C4 + z * (C5 + z * C6)))));
  const double ax = fabs(x);
  if (ax < 0.3) return 1.0 - (0.5 * z - (z * r - x * y));
  const double qx = ax > 0.78125 ? 0.28125 : ldexp(floor(ldexp(ax, 20)) , -22); // about |x| / 4
  const double hz = 0.5 * z - qx, a = 1.0 - qx;
  return a - (hz - (z * r - x * y));
}

// x = n * pi/2 + y[0] + y[1].
static int reduce(double x, double y[2]) {
  static const double invpio2 = 6.36619772367581382433e-01, pio2_1 = 1.57079632673412561417e+00, pio2_1t = 6.07710050650619224932e-11,
    pio2_2 = 6.07710050630396597660e-11, pio2_2t = 2.02226624879595063154e-21, pio2_3 = 2.02226624871116645580e-21, pio2_3t = 8.47842766036889956997e-32;
  const double t = fabs(x), fn = floor(t * invpio2 + 0.5);
  double r = t - fn * pio2_1, w = fn * pio2_1t;
  int e, e0;
  frexp(t, &e0);
  y[0] = r - w;
  frexp(y[0], &e);
  if (e0 - e > 16) { // much cancelled: take more bits of pi
    double u = r;
    w = fn * pio2_2;
    r = u - w;
    w = fn * pio2_2t - ((u - r) - w);
    y[0] = r - w;
    frexp(y[0], &e);
    if (e0 - e > 49) {
      u = r;
      w = fn * pio2_3;
      r = u - w;
      w = fn * pio2_3t - ((u - r) - w);
      y[0] = r - w;
    }
  }
  y[1] = (r - y[0]) - w;
  int n = (int)fmod(fn, 4.0);
  if (x < 0) { y[0] = -y[0]; y[1] = -y[1]; n = -n; }
  return n & 3;
}

static double turn(double x, int quarter) {
  double y[2] = { x, 0 };
  int n = 0;
  if (!isfinite(x)) return x - x;
  if (fabs(x) > JS_PI / 4) n = reduce(x, y);
  else if (fabs(x) < 7.450580596923828e-9) return quarter ? 1.0 : x;
  switch ((n + quarter) & 3) {
    case 0: return kernel_sin(y[0], y[1]);
    case 1: return kernel_cos(y[0], y[1]);
    case 2: return -kernel_sin(y[0], y[1]);
    default: return -kernel_cos(y[0], y[1]);
  }
}

double js_sin(double x) { return turn(x, 0); }
double js_cos(double x) { return turn(x, 1); }

// The engine's: scaled by the largest, summed with compensation.
static double hypot_n(const double *v, int n) {
  double abs[3], max = 0;
  for (int i = 0; i < n; i++) { abs[i] = fabs(v[i]); if (abs[i] > max) max = abs[i]; }
  if (max == 0) return 0;
  double sum = 0, compensation = 0;
  for (int i = 0; i < n; i++) {
    const double s = abs[i] / max, summand = s * s - compensation, preliminary = sum + summand;
    compensation = (preliminary - sum) - summand;
    sum = preliminary;
  }
  return sqrt(sum) * max;
}
double js_hypot2(double a, double b) { return hypot_n((const double[]){ a, b }, 2); }
double js_hypot3(double a, double b, double c) { return hypot_n((const double[]){ a, b, c }, 3); }

double js_round(double x) {
  const double down = floor(x);
  const double r = x - down >= 0.5 ? down + 1 : down;
  return r == 0 ? copysign(0.0, x) : r; // JavaScript keeps the sign of zero
}
