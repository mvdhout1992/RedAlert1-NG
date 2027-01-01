#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Stereo balance for a sound: the near speaker stays at full volume and the far one fades out.
struct SoundPanGains
{
    float Left;
    float Right;
};

// pan runs from -0x7FFF (left) to 0x7FFF (right); anything outside, such as -0x8000, is clamped.
// Centred gives exactly 1.0 on both sides so sounds without a position do not change.
static inline SoundPanGains SoundPan_Gains(int pan)
{
    if (pan > 0x7FFF) {
        pan = 0x7FFF;
    }
    if (pan < -0x7FFF) {
        pan = -0x7FFF;
    }

    if (pan == 0) {
        return {1.0f, 1.0f};
    }

    float far_gain = 1.0f - (float)(pan < 0 ? -pan : pan) / 32767.0f;

    if (pan < 0) {
        return {1.0f, far_gain};
    }

    return {far_gain, 1.0f};
}

// Rounds to the nearest whole number without calling into a math library.
static inline int SoundPan_Round(float value)
{
    return (int)(value >= 0.0f ? value + 0.5f : value - 0.5f);
}

static inline uint8_t SoundPan_Scale_U8(uint8_t sample, float gain)
{
    // Unsigned 8 bit audio is centred on 128, so a silent sample stays 128 at any gain.
    int value = 128 + SoundPan_Round((float)((int)sample - 128) * gain);

    if (value < 0) {
        value = 0;
    } else if (value > 255) {
        value = 255;
    }

    return (uint8_t)value;
}

static inline int16_t SoundPan_Scale_S16(int16_t sample, float gain)
{
    float scaled = (float)sample * gain;

    if (scaled > 32767.0f) {
        scaled = 32767.0f;
    } else if (scaled < -32768.0f) {
        scaled = -32768.0f;
    }

    return (int16_t)SoundPan_Round(scaled);
}

// Writes interleaved stereo from mono or stereo input, with the gains applied to each side.
// Returns the number of bytes written, which is twice the input frame size. A trailing partial
// frame is left out, since it holds no complete sample to place. Sample bytes are read and
// written with memcpy because the buffers need not be aligned for the sample size.
static inline size_t
SoundPan_Convert(const void* in, size_t in_bytes, void* out, bool stereo_in, int bits_per_sample, SoundPanGains gains)
{
    size_t sample_size = bits_per_sample == 16 ? 2 : 1;
    size_t in_frame_size = sample_size * (stereo_in ? 2 : 1);
    size_t out_frame_size = sample_size * 2;
    size_t frames = in_bytes / in_frame_size;

    const uint8_t* src = (const uint8_t*)in;
    uint8_t* dst = (uint8_t*)out;

    for (size_t frame = 0; frame < frames; frame++) {
        if (bits_per_sample == 16) {
            int16_t left;
            int16_t right;

            if (stereo_in) {
                memcpy(&left, src, sizeof(left));
                memcpy(&right, src + sizeof(left), sizeof(right));
                src += 2 * sizeof(int16_t);
            } else {
                memcpy(&left, src, sizeof(left));
                right = left;
                src += sizeof(int16_t);
            }

            int16_t out_left = SoundPan_Scale_S16(left, gains.Left);
            int16_t out_right = SoundPan_Scale_S16(right, gains.Right);
            memcpy(dst, &out_left, sizeof(out_left));
            memcpy(dst + sizeof(out_left), &out_right, sizeof(out_right));
        } else {
            uint8_t left;
            uint8_t right;

            if (stereo_in) {
                left = src[0];
                right = src[1];
                src += 2;
            } else {
                left = src[0];
                right = left;
                src += 1;
            }

            dst[0] = SoundPan_Scale_U8(left, gains.Left);
            dst[1] = SoundPan_Scale_U8(right, gains.Right);
        }

        dst += out_frame_size;
    }

    return frames * out_frame_size;
}
