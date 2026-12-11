#pragma once

#include "world/tilemap.hpp"
#include "entity/entity_pool.hpp"

namespace dino {

// Zero-allocation ASCII level loader (FR-16 + Item 16 seeded controlled randomness!).
bool LoadLevelFromFile(const char* filepath, TileMap& outMap, EntityPool& outPool, uint32_t seed = 1337u) noexcept;
bool LoadLevelFromMemory(const char* data, TileMap& outMap, EntityPool& outPool, uint32_t seed = 1337u) noexcept;

} // namespace dino
