#pragma once

#include "core/types.hpp"
#include "math/aabb.hpp"
#include "math/math_util.hpp"
#include "entity/entity_pool.hpp"
#include <cstdint>

namespace dino {

// Fixed-capacity uniform spatial grid index (Three Hard Rules #3: O(1) neighborhood lookup).
// Cell size = 32x32 px (2x2 tiles). Max map 256x32 tiles -> 128x16 = 2048 cells.
// Static footprint: ~6 KB. Zero heap allocations.
struct SpatialGrid {
    static constexpr int CELL_SHIFT = 5; // 32 px per cell
    static constexpr int CELL_SIZE  = 1 << CELL_SHIFT;
    static constexpr int MAX_GRID_W = (MAX_MAP_W * TILE_SIZE + CELL_SIZE - 1) >> CELL_SHIFT; // 128
    static constexpr int MAX_GRID_H = (MAX_MAP_H * TILE_SIZE + CELL_SIZE - 1) >> CELL_SHIFT; // 16
    static constexpr int MAX_CELLS  = MAX_GRID_W * MAX_GRID_H;                               // 2048

    uint16_t cellHead[MAX_CELLS];
    uint16_t entNext[MAX_ENTITIES];
    uint16_t dirtyCells[MAX_ENTITIES];
    uint16_t dirtyCount = 0;

    void Init() noexcept {
        for (int i = 0; i < MAX_CELLS; ++i) cellHead[i] = INVALID_ENTITY;
        for (int i = 0; i < MAX_ENTITIES; ++i) entNext[i] = INVALID_ENTITY;
        dirtyCount = 0;
    }

    // O(activeCount) clear — only resets cells actually populated on the previous tick!
    void ClearFast() noexcept {
        for (uint16_t i = 0; i < dirtyCount; ++i) {
            cellHead[dirtyCells[i]] = INVALID_ENTITY;
        }
        dirtyCount = 0;
    }

    // O(activeCount) rebuild from active entities (each entity inserts at its center cell;
    // queries expand by 1 cell margin so all entities up to 32px size are always found in O(1)!).
    void Rebuild(const EntityPool& pool) noexcept {
        ClearFast();
        for (uint16_t i = 0; i < pool.activeCount; ++i) {
            uint16_t id = pool.denseList[i];
            int cx = FastFloor(pool.posX[id] + pool.w[id] * 0.5f) >> CELL_SHIFT;
            int cy = FastFloor(pool.posY[id] + pool.h[id] * 0.5f) >> CELL_SHIFT;
            cx = Clamp(cx, 0, MAX_GRID_W - 1);
            cy = Clamp(cy, 0, MAX_GRID_H - 1);
            uint16_t cell = static_cast<uint16_t>(cy * MAX_GRID_W + cx);
            if (cellHead[cell] == INVALID_ENTITY && dirtyCount < MAX_ENTITIES) {
                dirtyCells[dirtyCount++] = cell;
            }
            entNext[id] = cellHead[cell];
            cellHead[cell] = id;
        }
    }

    // O(1) spatial query for all entities near `box` (expands by 1 cell around AABB).
    // Invokes `fn(uint16_t entityId)` for each candidate; returns early if `fn` returns false.
    template <typename Fn>
    inline void QueryAABB(const AABB& box, Fn&& fn) const noexcept {
        int x0 = Clamp((FastFloor(box.Left()) >> CELL_SHIFT) - 1, 0, MAX_GRID_W - 1);
        int x1 = Clamp((FastFloor(box.Right()) >> CELL_SHIFT) + 1, 0, MAX_GRID_W - 1);
        int y0 = Clamp((FastFloor(box.Top()) >> CELL_SHIFT) - 1, 0, MAX_GRID_H - 1);
        int y1 = Clamp((FastFloor(box.Bottom()) >> CELL_SHIFT) + 1, 0, MAX_GRID_H - 1);

        for (int cy = y0; cy <= y1; ++cy) {
            int row = cy * MAX_GRID_W;
            for (int cx = x0; cx <= x1; ++cx) {
                uint16_t id = cellHead[row + cx];
                while (id != INVALID_ENTITY) {
                    uint16_t nxt = entNext[id];
                    if (!fn(id)) return;
                    id = nxt;
                }
            }
        }
    }
};

} // namespace dino
