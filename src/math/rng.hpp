#pragma once

#include <cstdint>

namespace dino {

// Ultra-fast deterministic 32-bit XorShift PRNG (Item 16: Controlled Seeded Randomness & Replays).
// 4 bytes state, 3 shifts per call, O(1), 100% reproducible across platforms.
struct SeededRng {
    uint32_t state = 0x9E3779B9u;

    constexpr void Seed(uint32_t s) noexcept {
        state = (s != 0u) ? s : 0x9E3779B9u;
    }

    constexpr uint32_t NextU32() noexcept {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    constexpr int NextInt(int bound) noexcept {
        return (bound > 0) ? static_cast<int>(NextU32() % static_cast<uint32_t>(bound)) : 0;
    }

    constexpr float NextFloat01() noexcept {
        return static_cast<float>(NextU32() & 0x00FFFFFFu) * (1.0f / 16777216.0f);
    }
};

} // namespace dino
