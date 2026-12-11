#pragma once

#include <cstdint>
#include <cstddef>

namespace dino {

// Compile-time fixed capacities (all engine buffers fixed at compile time, zero per-frame heap).
// Native logical pixel-art grid is 480x270 (16:9), scaling by an exact integer 4x to 1920x1080 (1080p @ 60Hz)!
constexpr int LOGIC_W = 480;
constexpr int LOGIC_H = 270;
constexpr int TILE_SIZE = 16;
constexpr int VIEW_TILES_X = (LOGIC_W + TILE_SIZE - 1) / TILE_SIZE; // 30
constexpr int VIEW_TILES_Y = (LOGIC_H + TILE_SIZE - 1) / TILE_SIZE; // 17

constexpr double FIXED_DT_D = 1.0 / 60.0;
constexpr float  FIXED_DT   = 1.0f / 60.0f;
constexpr int    MAX_STEPS_PER_FRAME = 5;

constexpr int MAX_MAP_W = 256;
constexpr int MAX_MAP_H = 32;
constexpr int MAX_MAP_TILES = MAX_MAP_W * MAX_MAP_H; // 8192 bytes (8 KB)
constexpr int COLLECT_BITSET_BYTES = (MAX_MAP_TILES + 7) / 8; // 1024 bytes (1 KB)

constexpr uint16_t MAX_ENTITIES = 512;
constexpr uint16_t INVALID_ENTITY = 0xFFFFu;

constexpr int MAX_PARTICLES = 128;
constexpr int MAX_LEVELS = 6; // 5 Puzzle/Platform Levels + 1 Boss Arena
constexpr int NUM_ROLES = 3;

constexpr int MAX_REPLAY_TICKS = 7200; // 2 full minutes @ 60Hz (14.4 KB static)

// Default language is Simplified Chinese for Chinese players; runtime-switchable to English (F2 / Menu).
enum Language : uint8_t {
    LANG_ZH = 0,
    LANG_EN = 1
};

// Display resolution preset (supports crisp 720p/1080p windowed, borderless fullscreen, and true exclusive 60Hz fullscreen).
enum DisplayMode : uint8_t {
    DISP_1080P_WINDOW     = 0, // 1920x1080 (auto-fits screen work area if display < 1080p)
    DISP_1080P_FULLSCREEN = 1, // Borderless fullscreen native resolution (instant Alt+Tab)
    DISP_1080P_EXCLUSIVE  = 2, // True exclusive fullscreen (ChangeDisplaySettingsEx 1920x1080 @ 60Hz)
    DISP_720P_WINDOW      = 3, // 1280x720 compact window
    DISP_MODE_COUNT       = 4
};

} // namespace dino
