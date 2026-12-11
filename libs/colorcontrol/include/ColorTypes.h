#pragma once

#include <cstdint>

struct Rgb16 {
    uint16_t r = 0;
    uint16_t g = 0;
    uint16_t b = 0;
};

struct DeviceCmyk16 {
    uint16_t c = 0;
    uint16_t m = 0;
    uint16_t y = 0;
    uint16_t k = 0;
};

struct LabColor {
    double L = 0.0;
    double a = 0.0;
    double b = 0.0;
};

enum class RenderingIntent {
    Perceptual,
    RelativeColorimetric,
    Saturation,
    AbsoluteColorimetric
};
