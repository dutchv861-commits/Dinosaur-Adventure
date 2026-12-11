#pragma once

#include "core/types.hpp"
#include "math/vec2.hpp"
#include "math/math_util.hpp"
#include "world/tilemap.hpp"

namespace dino {

// Camera deadzone follow + map boundary clamping (FR-17) + LR-12 showcase framing.
struct Camera {
    Vec2  pos          = {0.0f, 0.0f};
    Vec2  prevPos      = {0.0f, 0.0f};
    float deadX        = 208.0f; // Centered deadzone for 480x270 (16:9 -> exact 4x 1080p)
    float deadY        = 106.0f;
    float deadW        = 64.0f;
    float deadH        = 58.0f;
    float showcaseBias = 0.0f;

    void SnapTo(Vec2 targetCenter, const TileMap& map) noexcept {
        pos.x = targetCenter.x - LOGIC_W * 0.5f;
        pos.y = targetCenter.y - LOGIC_H * 0.5f;
        ClampToBounds(map);
        prevPos = pos;
        showcaseBias = 0.0f;
    }

    void Update(Vec2 targetCenter, int8_t facing, bool inShowcase, const TileMap& map, float dt) noexcept {
        prevPos = pos;

        // Smooth LR-12 showcase horizontal lookahead to reveal multi-route vista!
        float wantBias = inShowcase ? (static_cast<float>(facing) * 44.0f) : 0.0f;
        showcaseBias += (wantBias - showcaseBias) * MinVal(1.0f, dt * 4.5f);

        float focusX = targetCenter.x + showcaseBias;
        float focusY = targetCenter.y;

        float leftEdge  = pos.x + deadX;
        float rightEdge = pos.x + deadX + deadW;
        float topEdge   = pos.y + deadY;
        float botEdge   = pos.y + deadY + deadH;

        float desiredX = pos.x;
        float desiredY = pos.y;

        if (focusX < leftEdge)       desiredX = focusX - deadX;
        else if (focusX > rightEdge) desiredX = focusX - (deadX + deadW);

        if (focusY < topEdge)        desiredY = focusY - deadY;
        else if (focusY > botEdge)   desiredY = focusY - (deadY + deadH);

        // Smooth responsive follow (zero jitter!)
        float sx = MinVal(1.0f, dt * 11.0f);
        float sy = MinVal(1.0f, dt * 9.0f);
        pos.x += (desiredX - pos.x) * sx;
        pos.y += (desiredY - pos.y) * sy;

        ClampToBounds(map);
    }

    void ClampToBounds(const TileMap& map) noexcept {
        float maxX = static_cast<float>(MaxVal(0, map.width * TILE_SIZE - LOGIC_W));
        float maxY = static_cast<float>(MaxVal(0, map.height * TILE_SIZE - LOGIC_H));
        pos.x = Clamp(pos.x, 0.0f, maxX);
        pos.y = Clamp(pos.y, 0.0f, maxY);
    }

    Vec2 Interpolated(float alpha) const noexcept {
        return LerpVec2(prevPos, pos, alpha);
    }
};

} // namespace dino
