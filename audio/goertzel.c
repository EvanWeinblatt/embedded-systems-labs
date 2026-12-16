/* Goertzel recurrence; output is peak amplitude in ADC counts. */
#include "goertzel.h"
#include <math.h>
int32_t goertzel(double hz, double fs, int n, int16_t (*sample)(int), int index)
{
    if (!sample || n <= 0 || fs <= 0 || hz <= 0 || hz >= fs/2) return 0;
    float coefficient = 2.0f*cosf((float)(6.283185307179586*hz/fs));
    float s1 = 0, s2 = 0;
    for (int i = 0; i < n; ++i) {
        float s0 = sample(index) + coefficient*s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    // Convert the bin magnitude to peak amplitude, independent of window length.
    float power = s1*s1 + s2*s2 - coefficient*s1*s2;
    return power > 0 ? (int32_t)(2.0f*sqrtf(power)/n + 0.5f) : 0;
}
