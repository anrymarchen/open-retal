// The JavaScript version's arithmetic, so that both give the same numbers on every system: the
// sine and cosine of its engine (fdlibm), its hypot and its rounding.
#ifndef ORT_JSMATH_H
#define ORT_JSMATH_H

#define JS_PI 3.14159265358979323846

double js_sin(double x);
double js_cos(double x);
double js_hypot2(double a, double b);
double js_hypot3(double a, double b, double c);
double js_round(double x); // halves go up

#endif
