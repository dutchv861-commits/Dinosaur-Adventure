#pragma once

#include <cstdint>

namespace dino {

// Extended 1-byte Tile IDs supporting rich multi-step puzzles, elevated water basins,
// conservation toggle gates, delayed triggers, observation runes, water valves, and NP-complete locks!
enum TileId : uint8_t {
    TILE_EMPTY         = 0,  // '.'
    TILE_SOLID         = 1,  // '#' Solid stone / dirt
    TILE_GRASS         = 2,  // 'G' Solid grass-top block
    TILE_ONEWAY        = 3,  // '-' One-way platform
    TILE_BRICK         = 4,  // 'B' Breakable/bonkable brick (1B dynState)
    TILE_QBLOCK        = 5,  // '?' Weapon/Bonus block (grants Dino Fireball Weapon + gem!)
    TILE_WATER         = 6,  // '~' Calm water (can also be elevated above ground! Item 4)
    TILE_CURRENT_R     = 7,  // '>' Water flowing right (reversible by current valve!)
    TILE_CURRENT_L     = 8,  // '<' Water flowing left  (reversible by current valve!)
    TILE_CURRENT_U     = 9,  // '^' Upward water jet / bubble geyser
    TILE_WATER_GRATE   = 10, // '=' Passable water tunnel ONLY for kSwim; solid wall otherwise
    TILE_FLIP_FLOOR    = 11, // 'F' Gravity recharge/boost pad on floor (AntiGrav can also flip anytime!)
    TILE_FLIP_CEIL     = 12, // 'U' Gravity recharge/boost pad on ceiling
    TILE_SPIKE_UP      = 13, // 'A' Spike pointing UP: tips always lethal; flat bottom is walkable ceiling when gravDir==-1
    TILE_SPIKE_DOWN    = 14, // 'V' Spike pointing DOWN: tips always lethal (incl. water leap!); flat top is walkable floor when gravDir==+1
    TILE_GATE          = 15, // 'D' Primary Gate (Channel A: solid while dynState==0)
    TILE_GATE_B        = 16, // 'd' Conservation Paired Gate (Channel B: opens when A closes & vice versa!)
    TILE_SWITCH_FLOOR  = 17, // 'S' Floor bonk / shoot switch -> opens Gate A
    TILE_SWITCH_CEIL   = 18, // 'T' Ceiling switch -> opens Gate A
    TILE_SWITCH_TOGGLE = 19, // 'K' Conservation Toggle Switch (opens Gate A <-> Gate B mutually exclusively!)
    TILE_VALVE         = 20, // 'v' Water Valve (bonk/shoot/touch -> floods/drains basin & raises buoyant float platforms!)
    TILE_DELAY_PAD     = 21, // '@' Delayed Pressure Pad (3.0s countdown before opening linked gate/bridge!)
    TILE_RUNE_SW_1     = 22, // 'a' Observation Sequence Switch #1 (or 3-SAT X1 / Subset-Sum w=2)
    TILE_RUNE_SW_2     = 23, // 'b' Observation Sequence Switch #2 (or 3-SAT X2 / Subset-Sum w=4)
    TILE_RUNE_SW_3     = 24, // 'c' Observation Sequence Switch #3 (or 3-SAT X3 / Subset-Sum w=5)
    TILE_RUNE_SW_4     = 25, // 'i' Subset-Sum Switch #4 (w=7)
    TILE_RUNE_SW_5     = 26, // 'j' Subset-Sum Switch #5 (w=9)
    TILE_CLUE_WALL     = 27, // 'W' Observation Clue Masonry Wall (displays visual order/formula on background!)
    TILE_FLOOD_ZONE    = 28, // ':' Dry basin tile that fills with water when Flood Valve 'v' is activated!
    TILE_BUBBLE        = 29, // 'O' Underwater oxygen bubble spawner (also water)
    TILE_CHECKPOINT    = 30, // 'C' Checkpoint flag
    TILE_GOAL          = 31, // 'X' Level Goal Portal
    TILE_SHOWCASE      = 32, // '!' Showcase trigger
    TILE_BOUNDARY      = 33, // '|' World boundary caution pillar
    TILE_GATE_PUZZLE   = 34, // 'Z' Puzzle Vault Gate (opened by Sequence / 3-SAT / Subset-Sum / Delayed Pad!)
    TILE_SHOOT_TARGET  = 35, // 'Q' Shootable/bonkable crystal switch (reverses water currents only!)
    TILE_SIGN          = 36, // 'n' In-world interactive tutorial signpost (Item 7)
    TILE_SECRET_GOAL   = 37, // 'Y' Optional secret exit portal on hidden/upper route (Item 6)
    TILE_COUNT         = 38
};

// Dynamic tile states (1 byte per tile)
constexpr uint8_t DYN_INTACT     = 0;
constexpr uint8_t DYN_BOUNCE_MAX = 10;
constexpr uint8_t DYN_BROKEN     = 13;
constexpr uint8_t DYN_SPENT      = 14;
constexpr uint8_t DYN_GATE_OPEN  = 15;
constexpr uint8_t DYN_SWITCH_ON  = 16;

// O(1) static tile property bitflags
enum TileProp : uint8_t {
    TPROP_NONE       = 0,
    TPROP_SOLID      = 1u << 0,
    TPROP_ONEWAY     = 1u << 1,
    TPROP_WATER      = 1u << 2,
    TPROP_FLIP_PAD   = 1u << 3,
    TPROP_SPIKE_UP   = 1u << 4,
    TPROP_SPIKE_DOWN = 1u << 5,
    TPROP_BONKABLE   = 1u << 6,
    TPROP_SHOOTABLE  = 1u << 7
};

constexpr uint8_t kTileProps[TILE_COUNT] = {
    TPROP_NONE,                                                   // EMPTY
    TPROP_SOLID,                                                  // SOLID
    TPROP_SOLID,                                                  // GRASS
    TPROP_ONEWAY,                                                 // ONEWAY
    TPROP_SOLID | TPROP_BONKABLE,                                 // BRICK
    TPROP_SOLID | TPROP_BONKABLE,                                 // QBLOCK
    TPROP_WATER,                                                  // WATER
    TPROP_WATER,                                                  // CURRENT_R
    TPROP_WATER,                                                  // CURRENT_L
    TPROP_WATER,                                                  // CURRENT_U
    TPROP_WATER,                                                  // WATER_GRATE
    TPROP_SOLID | TPROP_FLIP_PAD,                                 // FLIP_FLOOR
    TPROP_SOLID | TPROP_FLIP_PAD,                                 // FLIP_CEIL
    TPROP_SPIKE_UP,                                               // SPIKE_UP (solid upside-down!)
    TPROP_SPIKE_DOWN,                                             // SPIKE_DOWN (solid upright!)
    TPROP_SOLID,                                                  // GATE (A)
    TPROP_SOLID,                                                  // GATE_B (Conservation B)
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // SWITCH_FLOOR
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // SWITCH_CEIL
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // SWITCH_TOGGLE
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // VALVE
    TPROP_SOLID,                                                  // DELAY_PAD
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // RUNE_SW_1
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // RUNE_SW_2
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // RUNE_SW_3
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // RUNE_SW_4
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // RUNE_SW_5
    TPROP_NONE,                                                   // CLUE_WALL
    TPROP_NONE,                                                   // FLOOD_ZONE (water dynamically!)
    TPROP_WATER,                                                  // BUBBLE
    TPROP_NONE,                                                   // CHECKPOINT
    TPROP_NONE,                                                   // GOAL
    TPROP_NONE,                                                   // SHOWCASE
    TPROP_SOLID,                                                  // BOUNDARY
    TPROP_SOLID,                                                  // GATE_PUZZLE
    TPROP_SOLID | TPROP_BONKABLE | TPROP_SHOOTABLE,               // SHOOT_TARGET
    TPROP_NONE,                                                   // SIGN (tutorial signpost)
    TPROP_NONE                                                    // SECRET_GOAL (secret exit)
};

constexpr inline bool IsTileWaterBase(uint8_t t) noexcept {
    return (t < TILE_COUNT) && ((kTileProps[t] & TPROP_WATER) != 0);
}

constexpr inline bool IsTileFlipPad(uint8_t t) noexcept {
    return (t < TILE_COUNT) && ((kTileProps[t] & TPROP_FLIP_PAD) != 0);
}

constexpr inline bool IsTileRuneSwitch(uint8_t t) noexcept {
    return t >= TILE_RUNE_SW_1 && t <= TILE_RUNE_SW_5;
}

constexpr inline float TileCurrentVx(uint8_t t, bool reversed) noexcept {
    float sign = reversed ? -1.0f : 1.0f;
    if (t == TILE_CURRENT_R) return 70.0f * sign;
    if (t == TILE_CURRENT_L) return -58.0f * sign;
    return 0.0f;
}

constexpr inline float TileCurrentVy(uint8_t t) noexcept {
    if (t == TILE_CURRENT_U) return -135.0f;
    return 0.0f;
}

} // namespace dino
