#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace dino {

// Zero-allocation per-frame verification tracker (FR-24).
// Call BeginFrameAllocGuard() before fixed updates + render, EndFrameAllocGuard() after.
struct AllocStats {
    static inline std::atomic<uint64_t> totalAllocs{0};
    static inline std::atomic<uint64_t> totalFrees{0};
    static inline std::atomic<uint64_t> liveBytes{0};
    static inline std::atomic<uint64_t> frameAllocs{0};
    static inline std::atomic<bool>     inFrameScope{false};
    static inline uint64_t              lastFrameAllocs = 0;
    static inline uint64_t              maxFrameAllocs  = 0;

    static void BeginFrame() noexcept {
        frameAllocs.store(0, std::memory_order_relaxed);
        inFrameScope.store(true, std::memory_order_release);
    }

    static uint64_t EndFrame() noexcept {
        inFrameScope.store(false, std::memory_order_release);
        uint64_t n = frameAllocs.load(std::memory_order_acquire);
        lastFrameAllocs = n;
        if (n > maxFrameAllocs) maxFrameAllocs = n;
        return n;
    }

    static void ResetMax() noexcept {
        lastFrameAllocs = 0;
        maxFrameAllocs = 0;
    }

    static void OnAlloc(size_t sz) noexcept {
        totalAllocs.fetch_add(1, std::memory_order_relaxed);
        liveBytes.fetch_add(static_cast<uint64_t>(sz), std::memory_order_relaxed);
        if (inFrameScope.load(std::memory_order_relaxed)) {
            frameAllocs.fetch_add(1, std::memory_order_relaxed);
        }
    }

    static void OnFree() noexcept {
        totalFrees.fetch_add(1, std::memory_order_relaxed);
    }
};

} // namespace dino
