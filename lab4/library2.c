#include <math.h>
#include <limits.h>

#include "library.h"

float sin_integral(float a, float b, float e) {
    if (!isfinite(a) || !isfinite(b) || !isfinite(e) || e <= 0.0f) { return NAN; }

    double left = a;
    double right = b;
    double result = 0.0;
    double sign = 1.0;

    if (left > right) {
        double temp = left;
        left = right;
        right = temp;
        sign = -1.0;
    }

    while (left < right) {
        double next = fmin(left + e, right);

        if (next <= left) { return NAN; }

        double h = next - left;
        result += (sin(left) + sin(next)) * h / 2.0;
        left = next;
    }

    return (float)(sign * result);
}

char *convect(int x) {
    char buffer[36];

    int i = sizeof(buffer) - 1;
    unsigned int number = (unsigned int)x;

    if (x < 0) { number = -number; }

    buffer[i] = '\0';

    do {
        buffer[--i] = '0' + number % 3;
        number /= 3;
    } while (number != 0);

    if (x < 0) { buffer[--i] = '-'; }

    return &buffer[i];
}