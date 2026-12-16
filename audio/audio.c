#include "audio.h"
static const int16_t sine[256] = {
    0, 50, 100, 151, 201, 251, 300, 350, 399, 449, 497, 546, 594, 642, 690, 737,
    783, 830, 875, 920, 965, 1009, 1052, 1095, 1137, 1179, 1219, 1259, 1299, 1337, 1375, 1411,
    1447, 1483, 1517, 1550, 1582, 1614, 1644, 1674, 1702, 1729, 1756, 1781, 1805, 1828, 1850, 1871,
    1891, 1910, 1927, 1944, 1959, 1973, 1986, 1997, 2008, 2017, 2025, 2032, 2037, 2041, 2045, 2046,
    2047, 2046, 2045, 2041, 2037, 2032, 2025, 2017, 2008, 1997, 1986, 1973, 1959, 1944, 1927, 1910,
    1891, 1871, 1850, 1828, 1805, 1781, 1756, 1729, 1702, 1674, 1644, 1614, 1582, 1550, 1517, 1483,
    1447, 1411, 1375, 1337, 1299, 1259, 1219, 1179, 1137, 1095, 1052, 1009, 965, 920, 875, 830,
    783, 737, 690, 642, 594, 546, 497, 449, 399, 350, 300, 251, 201, 151, 100, 50,
    0, -50, -100, -151, -201, -251, -300, -350, -399, -449, -497, -546, -594, -642, -690, -737,
    -783, -830, -875, -920, -965, -1009, -1052, -1095, -1137, -1179, -1219, -1259, -1299, -1337, -1375, -1411,
    -1447, -1483, -1517, -1550, -1582, -1614, -1644, -1674, -1702, -1729, -1756, -1781, -1805, -1828, -1850, -1871,
    -1891, -1910, -1927, -1944, -1959, -1973, -1986, -1997, -2008, -2017, -2025, -2032, -2037, -2041, -2045, -2046,
    -2047, -2046, -2045, -2041, -2037, -2032, -2025, -2017, -2008, -1997, -1986, -1973, -1959, -1944, -1927, -1910,
    -1891, -1871, -1850, -1828, -1805, -1781, -1756, -1729, -1702, -1674, -1644, -1614, -1582, -1550, -1517, -1483,
    -1447, -1411, -1375, -1337, -1299, -1259, -1219, -1179, -1137, -1095, -1052, -1009, -965, -920, -875, -830,
    -783, -737, -690, -642, -594, -546, -497, -449, -399, -350, -300, -251, -201, -151, -100, -50
};
void AudioRing_Push(AudioRing *r, int16_t value)
{
    if (r->count == LOOP_SIZE) {
        // Drop the oldest sample if the output falls behind.
        r->head = (r->head + 1) % LOOP_SIZE;
        --r->count;
        ++r->overruns;
    }
    r->data[r->tail] = value;
    r->tail = (r->tail + 1) % LOOP_SIZE;
    ++r->count;
}
int16_t AudioRing_Pop(AudioRing *r)
{
    // The DAC ISR must return immediately, even when no sample is ready.
    if (!r->count) { ++r->underruns; return 0; }
    int16_t value = r->data[r->head];
    r->head = (r->head + 1) % LOOP_SIZE;
    --r->count;
    return value;
}
uint16_t Audio_Scale(int32_t sample, uint32_t volume)
{
    // Apply gain to the signed sample, then restore the DAC's DC midpoint.
    if (volume > 4095) volume = 4095;
    if (sample > 2047) sample = 2047;
    if (sample < -2048) sample = -2048;
    return (uint16_t)(2048 + sample * (int32_t)volume / 4095);
}
uint32_t Audio_PhaseStep(uint32_t frequency)
{
    // One complete waveform cycle spans the full 32-bit phase range.
    return (uint32_t)(((uint64_t)frequency << 32) / AUDIO_FS);
}
int16_t Audio_Sine(uint32_t phase) { return sine[phase >> 24]; }
uint16_t Audio_Volume(uint32_t xy) { return (uint16_t)(xy & 4095U); }
