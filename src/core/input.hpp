#pragma once

#include <cstdint>

namespace dino {

// Logical gameplay actions (FR-21 remappable + Item 9 Shoot + Item 12 Switch Role)
enum Action : uint8_t {
    ACT_LEFT = 0,
    ACT_RIGHT,
    ACT_UP,
    ACT_DOWN,
    ACT_JUMP,
    ACT_RUN,
    ACT_FLIP,
    ACT_SHOOT,       // Item 9: Fire weapon obtained from '?' block (1.0s cooldown)
    ACT_SWITCH_ROLE, // Item 12: Anytime cycle between the 3 dinosaur roles (Q/Tab)
    ACT_PAUSE,
    ACT_COUNT
};

// Per-tick sampled input state (zero allocations, 24 bytes)
struct InputState {
    uint16_t held     = 0;
    uint16_t pressed  = 0; // Rising edge (sampled on fixed tick)
    uint16_t released = 0; // Falling edge
    uint16_t prevHeld = 0;

    int8_t   directRolePick     = -1;    // Keys '1','2','3' directly pick role 0,1,2 (-1 = none)
    bool     debugTogglePressed = false; // F1
    bool     muteTogglePressed  = false; // M
    bool     confirmPressed     = false; // Enter / Space / J
    bool     cancelPressed      = false; // Esc / Backspace
    int      lastKeyDown        = 0;     // Virtual key code for runtime remapping

    inline bool IsHeld(Action a) const noexcept     { return (held & (1u << a)) != 0; }
    inline bool IsPressed(Action a) const noexcept  { return (pressed & (1u << a)) != 0; }
    inline bool IsReleased(Action a) const noexcept { return (released & (1u << a)) != 0; }

    inline void UpdateFromHeld(uint16_t newHeld) noexcept {
        pressed  = static_cast<uint16_t>(newHeld & ~prevHeld);
        released = static_cast<uint16_t>(~newHeld & prevHeld);
        held     = newHeld;
        prevHeld = newHeld;
    }
};

// Remappable key bindings (Win32 VK codes stored as uint16_t, two keys per action)
struct KeyBindings {
    uint16_t primary[ACT_COUNT];
    uint16_t secondary[ACT_COUNT];

    void SetDefaults() noexcept {
        primary[ACT_LEFT]        = 'A';
        primary[ACT_RIGHT]       = 'D';
        primary[ACT_UP]          = 'W';
        primary[ACT_DOWN]        = 'S';
        primary[ACT_JUMP]        = 0x20; // VK_SPACE
        primary[ACT_RUN]         = 0x10; // VK_SHIFT
        primary[ACT_FLIP]        = 'E';
        primary[ACT_SHOOT]       = 'F';
        primary[ACT_SWITCH_ROLE] = 'Q';
        primary[ACT_PAUSE]       = 0x1B; // VK_ESCAPE

        secondary[ACT_LEFT]        = 0x25; // VK_LEFT
        secondary[ACT_RIGHT]       = 0x27; // VK_RIGHT
        secondary[ACT_UP]          = 0x26; // VK_UP
        secondary[ACT_DOWN]        = 0x28; // VK_DOWN
        secondary[ACT_JUMP]        = 'J';
        secondary[ACT_RUN]         = 'K';
        secondary[ACT_FLIP]        = 'L';
        secondary[ACT_SHOOT]       = 'X';
        secondary[ACT_SWITCH_ROLE] = 0x09; // VK_TAB
        secondary[ACT_PAUSE]       = 'P';
    }
};

} // namespace dino
