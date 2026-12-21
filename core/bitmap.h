#pragma once

#include <cstdint>
#include <vector>

struct MonoBitmap {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> bits;

    int stride() const { return (width + 7) / 8; }

    void resize(int w, int h) {
        width = w;
        height = h;
        bits.assign(static_cast<size_t>(stride()) * static_cast<size_t>(h), 0);
    }

    bool get(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return false;
        }
        return (bits[static_cast<size_t>(y) * stride() + x / 8] >> (7 - x % 8)) & 1;
    }

    void set(int x, int y, bool on = true) {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return;
        }
        const size_t index = static_cast<size_t>(y) * stride() + x / 8;
        const uint8_t mask = static_cast<uint8_t>(0x80 >> (x % 8));
        if (on) {
            bits[index] |= mask;
        } else {
            bits[index] &= static_cast<uint8_t>(~mask);
        }
    }

    std::vector<uint8_t> packed_rows() const { return bits; }
};
