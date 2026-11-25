#ifndef LIBRARY_H
#define LIBRARY_H

float sin_integral(float a, float b, float e);
char *convect(int x);

typedef float sin_integral_func(float a, float b, float e);
typedef char *convect_func(int x);

#endif