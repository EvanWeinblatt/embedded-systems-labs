#ifndef GOERTZEL_H
#define GOERTZEL_H
#include <stdint.h>
int32_t goertzel(double hz, double fs, int n, int16_t (*sample)(int), int index);
#endif
