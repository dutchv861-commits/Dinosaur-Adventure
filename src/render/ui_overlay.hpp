#pragma once

#include "core/types.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace dino {

enum UiCmdType : uint8_t {
    UI_CMD_BOX = 0,        // Crisp native-resolution rectangle (fill + optional border)
    UI_CMD_TEXT,           // Crisp native-resolution UTF-8 text (auto-wrapped or fitted inside maxW)
    UI_CMD_AUTOBOX_LINES   // Auto-measured multi-line panel (dynamically sized to real text metrics, zero overflow!)
};

enum UiAlign : uint8_t {
    UI_ALIGN_LEFT   = 0,
    UI_ALIGN_CENTER = 1,
    UI_ALIGN_RIGHT  = 2
};

struct UiAutoLine {
    char     text[224];
    uint32_t color    = 0xFFFFFFFFu;
    uint32_t dotColor = 0u; // Non-zero draws a crisp status lamp left of the line (e.g. 3-SAT green/red!)
    uint8_t  scale    = 1;  // 0=small, 1=normal, 2=medium, 3=large
};

struct UiCmd {
    UiCmdType type         = UI_CMD_BOX;
    UiAlign   align        = UI_ALIGN_LEFT;
    bool      shadow       = true;
    bool      alphaHalf    = false;
    bool      anchorCenterX= false;
    bool      anchorBottom = false;
    uint8_t   scale        = 1;
    uint8_t   lineCount    = 0;

    int       x            = 0;
    int       y            = 0;
    int       w            = 0;
    int       h            = 0;
    uint32_t  fillCol      = 0u;
    uint32_t  borderCol    = 0u;
    uint32_t  textCol      = 0xFFFFFFFFu;

    char      text[224];
    UiAutoLine lines[5];
};

// Fixed-capacity UI overlay queue (~54 KB static, zero per-frame heap allocation).
// Commands are specified in 480x270 logical coordinates and rendered at true native resolution
// (up to 1920x1080+) with ClearType Microsoft YaHei UI for crisp Chinese & English readability.
struct UiOverlay {
    static constexpr int MAX_CMDS = 56;

    UiCmd cmds[MAX_CMDS];
    int   count = 0;

    void Clear() noexcept { count = 0; }

    void PushBox(int x, int y, int w, int h, uint32_t fillCol, uint32_t borderCol = 0u, bool alphaHalf = false) noexcept {
        if (count >= MAX_CMDS) return;
        UiCmd& c = cmds[count++];
        c.type      = UI_CMD_BOX;
        c.x         = x;
        c.y         = y;
        c.w         = w;
        c.h         = h;
        c.fillCol   = fillCol;
        c.borderCol = borderCol;
        c.alphaHalf = alphaHalf;
        c.lineCount = 0;
        c.text[0]   = '\0';
    }

    void PushText(
        int x, int y,
        const char* utf8,
        uint32_t color,
        uint8_t scale = 1,
        bool shadow = true,
        UiAlign align = UI_ALIGN_LEFT,
        int maxW = 0
    ) noexcept {
        if (count >= MAX_CMDS || !utf8 || !utf8[0]) return;
        UiCmd& c = cmds[count++];
        c.type    = UI_CMD_TEXT;
        c.x       = x;
        c.y       = y;
        c.w       = maxW;
        c.h       = 0;
        c.textCol = color;
        c.scale   = scale;
        c.shadow  = shadow;
        c.align   = align;
        c.lineCount = 0;
        std::snprintf(c.text, sizeof(c.text), "%s", utf8);
    }

    // Begins an overflow-proof auto-fitted panel measured against actual rendered Chinese/English font metrics.
    // Returns pointer to UiCmd so caller can append 1..6 lines via AddPanelLine(), or nullptr if queue full.
    UiCmd* BeginAutoPanel(
        int anchorX, int anchorY,
        int maxW,
        uint32_t fillCol,
        uint32_t borderCol,
        bool centerX = true,
        bool anchorBottom = false
    ) noexcept {
        if (count >= MAX_CMDS) return nullptr;
        UiCmd& c = cmds[count++];
        c.type          = UI_CMD_AUTOBOX_LINES;
        c.x             = anchorX;
        c.y             = anchorY;
        c.w             = maxW;
        c.h             = 0;
        c.fillCol       = fillCol;
        c.borderCol     = borderCol;
        c.anchorCenterX = centerX;
        c.anchorBottom  = anchorBottom;
        c.lineCount     = 0;
        c.text[0]       = '\0';
        return &c;
    }

    static void AddPanelLine(
        UiCmd* panel,
        const char* utf8,
        uint32_t color,
        uint8_t scale = 1,
        uint32_t dotColor = 0u
    ) noexcept {
        if (!panel || panel->lineCount >= 5 || !utf8) return;
        UiAutoLine& ln = panel->lines[panel->lineCount++];
        std::snprintf(ln.text, sizeof(ln.text), "%s", utf8);
        ln.color    = color;
        ln.dotColor = dotColor;
        ln.scale    = scale;
    }

    // Convenience helper for a single-line centered auto-fit banner (never overflows its box!)
    void PushBanner(int centerX, int y, int maxW, const char* utf8, uint32_t fillCol, uint32_t borderCol, uint32_t textCol, uint8_t scale = 1) noexcept {
        UiCmd* p = BeginAutoPanel(centerX, y, maxW, fillCol, borderCol, true, false);
        AddPanelLine(p, utf8, textCol, scale, 0u);
    }
};

} // namespace dino
