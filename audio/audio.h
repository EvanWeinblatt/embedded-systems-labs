#ifndef AUDIO_H
#define AUDIO_H
#include <stdint.h>
#define AUDIO_FS 10000U
#define AUDIO_N 200U
#define DETECT_1 1000U
#define DETECT_2 2000U
#define LOOP_SIZE 128U
typedef struct {
    int16_t data[LOOP_SIZE];
    uint32_t head, tail, count, overruns, underruns;
} AudioRing;
// Callers protect ring operations against simultaneous ISR access.
void AudioRing_Push(AudioRing *r, int16_t value);
int16_t AudioRing_Pop(AudioRing *r);
uint16_t Audio_Scale(int32_t sample, uint32_t volume);
uint32_t Audio_PhaseStep(uint32_t frequency);
int16_t Audio_Sine(uint32_t phase);
uint16_t Audio_Volume(uint32_t xy);
#endif
