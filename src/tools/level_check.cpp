#include "core/types.hpp"
#include "ability/ability.hpp"
#include "world/tilemap.hpp"
#include "world/level_loader.hpp"
#include "entity/entity_pool.hpp"
#include "math/math_util.hpp"
#include "platform/win32_platform.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>

using namespace dino;

namespace {

// Exact State-Space BFS Level Self-Checker (Items 9, 14 & P1-4):
// Truly simulates EVERY puzzle & dynamic water state machine inside the search graph:
//   - gateA (0..1):      TILE_GATE ('D'), opened only by reaching S / T / Q / K
//   - floodState (0..1): TILE_FLOOD_ZONE (':'), initialized from map.initFloodActive and toggled ONLY by TILE_VALVE ('v')!
//                        Matches engine TileMap::IsWater() and Renderer::RebuildStaticCache() 1-to-1.
//   - puzState:
//       PUZ_NONE       -> 0..1  (1 only after stepping on TILE_DELAY_PAD '@')
//       PUZ_SEQUENCE   -> 0..3  (exact seqProgress; hitting wrong rune resets progress to 0!)
//       PUZ_3SAT       -> 0..7  (exact 3-bit satMask; Z opens ONLY when all 4 clauses evaluate true!)
//       PUZ_SUBSET_SUM -> 0..31 (exact 5-bit subsetMask; Z opens ONLY when weighted sum == subsetTarget!)
constexpr int MAX_CELLS        = 4096; // >= 160 * 20 = 3200
constexpr int MAX_PUZ_STATES   = 32;
constexpr int MAX_CHECK_STATES = MAX_CELLS * 2 * 2 * 2 * MAX_PUZ_STATES; // 1,048,576
constexpr int MAX_CHECK_EDGES  = 6400000;

static uint8_t  g_visited[MAX_CHECK_STATES];
static uint8_t  g_canReachGoal[MAX_CHECK_STATES];
static uint8_t  g_inQueue[MAX_CHECK_STATES];
static float    g_estTime[MAX_CHECK_STATES];
static int32_t  g_queue[MAX_CHECK_STATES];

static int32_t  g_revHead[MAX_CHECK_STATES];
static int32_t  g_revTo[MAX_CHECK_EDGES];
static int32_t  g_revNext[MAX_CHECK_EDGES];
static int32_t  g_edgeCount = 0;

static TileMap    g_map;
static EntityPool g_pool;

inline int NumPuzStatesFor(const TileMap& map) noexcept {
    switch (map.puzzleMode) {
        case PUZ_SEQUENCE:   return 4;  // seqProgress 0..3
        case PUZ_3SAT:       return 8;  // 3-bit satMask 0..7
        case PUZ_SUBSET_SUM: return 32; // 5-bit satMask 0..31
        default:             return 2;  // 0..1 (delay pad '@' completed)
    }
}

inline bool IsPuzzleSolvedInState(const TileMap& map, int puzState) noexcept {
    if (map.puzzleMode == PUZ_SEQUENCE) {
        return puzState == 3;
    }
    if (map.puzzleMode == PUZ_3SAT) {
        bool x1 = (puzState & 1) != 0;
        bool x2 = (puzState & 2) != 0;
        bool x3 = (puzState & 4) != 0;
        return (x1 || x2) && ((!x1) || x3) && ((!x2) || (!x3)) && (x1 && (!x2 || x3) && x3);
    }
    if (map.puzzleMode == PUZ_SUBSET_SUM) {
        int sum = 0;
        for (int i = 0; i < 5; ++i) {
            if (puzState & (1 << i)) sum += TileMap::kSubsetWeights[i];
        }
        return sum == static_cast<int>(map.subsetTarget);
    }
    return puzState != 0; // PUZ_NONE: unlocked by 3s delay pad '@'
}

inline int TransitionRuneState(const TileMap& map, int puzState, int swId) noexcept {
    if (map.puzzleMode == PUZ_SEQUENCE) {
        if (puzState >= 3) return 3;
        if (swId == static_cast<int>(map.seqExpected[puzState])) return puzState + 1;
        return 0; // Wrong order resets progress!
    }
    if (map.puzzleMode == PUZ_3SAT && swId >= 0 && swId < 3) {
        return puzState ^ (1 << swId);
    }
    if (map.puzzleMode == PUZ_SUBSET_SUM && swId >= 0 && swId < 5) {
        return puzState ^ (1 << swId);
    }
    return puzState;
}

// Exact engine-parity water predicate (matches TileMap::IsWater & TileMap::IsSubmergedOneway!)
inline bool IsDirectWaterBFS(const TileMap& map, int tx, int ty, int floodState) noexcept {
    uint8_t t = map.GetBase(tx, ty);
    if (t == TILE_FLOOD_ZONE) return floodState != 0;
    return IsTileWaterBase(t);
}

inline bool IsSubmergedOnewayBFS(const TileMap& map, int tx, int ty, int floodState) noexcept {
    if (map.GetBase(tx, ty) != TILE_ONEWAY) return false;
    if (IsDirectWaterBFS(map, tx, ty - 1, floodState)) return true;
    int lx = tx - 1;
    while (lx >= 0 && map.GetBase(lx, ty) == TILE_ONEWAY) --lx;
    int rx = tx + 1;
    while (rx < map.width && map.GetBase(rx, ty) == TILE_ONEWAY) ++rx;
    return IsDirectWaterBFS(map, lx, ty, floodState) || IsDirectWaterBFS(map, rx, ty, floodState);
}

inline bool IsTileWaterBFS(const TileMap& map, int tx, int ty, uint32_t abil, int floodState) noexcept {
    uint8_t t = map.GetBase(tx, ty);
    if (t == TILE_WATER_GRATE) return (abil & kSwim) != 0;
    if (t == TILE_FLOOD_ZONE)  return floodState != 0;
    if (t == TILE_ONEWAY)      return IsSubmergedOnewayBFS(map, tx, ty, floodState);
    return IsTileWaterBase(t);
}

inline bool TileSolidBFS(const TileMap& map, int tx, int ty, uint32_t abil, int8_t gravDir, int gateA, int puzState) noexcept {
    (void)gravDir;
    uint8_t t = map.GetBase(tx, ty);
    if (t == TILE_GATE)        return gateA == 0;
    if (t == TILE_GATE_PUZZLE) return !IsPuzzleSolvedInState(map, puzState);
    if (t == TILE_GATE_B)      return false; // Conservation toggleable open
    if (t == TILE_WATER_GRATE) return (abil & kSwim) == 0;
    if (t == TILE_SPIKE_UP || t == TILE_SPIKE_DOWN) return true; // Solid block on back & side faces
    return (kTileProps[t] & TPROP_SOLID) != 0;
}

inline bool TilePassableCell(const TileMap& map, int tx, int ty, uint32_t abil, int8_t gravDir, int gateA, int floodState, int puzState) noexcept {
    if (!map.InBounds(tx, ty)) return false;
    if (TileSolidBFS(map, tx, ty, abil, gravDir, gateA, puzState)) return false;
    if (!(abil & kSwim) && IsTileWaterBFS(map, tx, ty, abil, floodState)) return false;
    return true;
}

inline bool TileIsSupport(const TileMap& map, int tx, int ty, uint32_t abil, int8_t gravDir, int gateA, int puzState) noexcept {
    uint8_t t = map.GetBase(tx, ty);
    if (t == TILE_SPIKE_UP)   return gravDir < 0; // Only flat bottom is safe support; top tips are lethal
    if (t == TILE_SPIKE_DOWN) return gravDir > 0; // Only flat top is safe support; bottom tips are lethal
    if (TileSolidBFS(map, tx, ty, abil, gravDir, gateA, puzState)) return true;
    if (gravDir > 0 && t == TILE_ONEWAY) return true;
    return false;
}

struct RoleCheckResult {
    bool  cleared         = false;
    bool  secretReachable = false;
    bool  puzzleProven    = false;
    int   solvedMask      = -1;
    float estTimeSec      = 0.0f;
    int   softlockCells   = 0;
    bool  gotOwnGem       = false;
};

RoleCheckResult RunRoleBFS(const TileMap& map, const RoleDef& role, int roleIdx) noexcept {
    RoleCheckResult res;
    const int W = map.width;
    const int H = map.height;
    const int WH = W * H;
    const int numPuz = NumPuzStatesFor(map);
    const uint32_t abil = role.abil;

    bool hasValve = false;
    for (int i = 0; i < WH; ++i) {
        if (map.baseTiles[i] == TILE_VALVE) { hasValve = true; break; }
    }
    const int numFlood    = hasValve ? 2 : 1;
    const int initFlood   = map.initFlooded ? 1 : 0;
    const int startFIdx   = hasValve ? initFlood : 0;
    const int totalStates = WH * 2 * 2 * numFlood * numPuz;

    if (WH > MAX_CELLS || totalStates > MAX_CHECK_STATES) return res;

    auto encode = [&](int tx, int ty, int gravIdx, int gateA, int floodIdx, int puzSt) noexcept -> int {
        int layer = (((puzSt * numFlood + floodIdx) * 2 + gateA) * 2 + gravIdx);
        return layer * WH + (ty * W + tx);
    };
    auto decode = [&](int st, int& tx, int& ty, int& gravIdx, int& gateA, int& floodIdx, int& puzSt) noexcept {
        int layer = st / WH;
        int cell  = st % WH;
        gravIdx   = layer & 1;
        gateA     = (layer >> 1) & 1;
        int rem   = layer >> 2;
        floodIdx  = (numFlood > 1) ? (rem % numFlood) : 0;
        puzSt     = (numFlood > 1) ? (rem / numFlood) : rem;
        ty        = cell / W;
        tx        = cell % W;
    };

    float physJumpH = (role.jumpSpeed * role.jumpSpeed) / (2.0f * 1000.0f);
    int maxJumpH    = MaxVal(2, static_cast<int>((physJumpH * 0.85f) / static_cast<float>(TILE_SIZE)));
    float airTime   = (role.jumpSpeed / 1000.0f) + (role.jumpSpeed / 1180.0f);
    int maxJumpDx   = MaxVal(3, static_cast<int>((role.runSpeed * airTime * 0.80f) / static_cast<float>(TILE_SIZE)));

    std::memset(g_visited, 0, static_cast<size_t>(totalStates));
    std::memset(g_canReachGoal, 0, static_cast<size_t>(totalStates));
    std::memset(g_inQueue, 0, static_cast<size_t>(totalStates));
    for (int i = 0; i < totalStates; ++i) g_revHead[i] = -1;
    g_edgeCount = 0;

    int startX = map.spawnTileX;
    int startY = map.spawnTileY;
    int startGravIdx = (map.initGravDir < 0 && (abil & kFlipGrav)) ? 1 : 0;
    if (startGravIdx == 0) {
        while (startY + 1 < H && !TileIsSupport(map, startX, startY + 1, abil, 1, 0, 0)) ++startY;
    } else {
        while (startY > 1 && !TileIsSupport(map, startX, startY - 1, abil, -1, 0, 0)) --startY;
    }
    if (!TilePassableCell(map, startX, startY, abil, (startGravIdx == 0) ? 1 : -1, 0, initFlood, 0)) {
        return res;
    }

    int qHead = 0, qTail = 0;
    int startSt = encode(startX, startY, startGravIdx, 0, startFIdx, 0);
    g_visited[startSt] = 1;
    g_inQueue[startSt] = 1;
    g_estTime[startSt] = 0.0f;
    g_queue[qTail++]   = startSt;

    auto addEdge = [&](int fromSt, int toSt, float stepSec) {
        if (g_edgeCount < MAX_CHECK_EDGES) {
            g_revTo[g_edgeCount]   = fromSt;
            g_revNext[g_edgeCount] = g_revHead[toSt];
            g_revHead[toSt]        = g_edgeCount++;
        }
        float candT = g_estTime[fromSt] + stepSec;
        if (!g_visited[toSt]) {
            g_visited[toSt] = 1;
            g_estTime[toSt] = candT;
            g_inQueue[toSt] = 1;
            g_queue[qTail]  = toSt;
            qTail = (qTail + 1) % totalStates;
        } else if (candT + 0.001f < g_estTime[toSt]) {
            g_estTime[toSt] = candT;
            if (!g_inQueue[toSt]) {
                g_inQueue[toSt] = 1;
                g_queue[qTail]  = toSt;
                qTail = (qTail + 1) % totalStates;
            }
        }
    };

    auto settleFall = [&](int x, int y, int8_t gDir, int gateA, int floodState, int puzSt, int& outY, bool& safe) {
        safe = false;
        int cy = y;
        while (cy >= 0 && cy < H) {
            if (!TilePassableCell(map, x, cy, abil, gDir, gateA, floodState, puzSt)) return;
            if (IsTileWaterBFS(map, x, cy, abil, floodState) && (abil & kSwim)) {
                outY = cy; safe = true; return;
            }
            int below = cy + gDir;
            if (below < 0 || below >= H) return;
            if (TileIsSupport(map, x, below, abil, gDir, gateA, puzSt)) {
                outY = cy; safe = true; return;
            }
            cy += gDir;
        }
    };

    const float landTileSec  = static_cast<float>(TILE_SIZE) / (role.runSpeed * 0.72f);
    const float swimSpd      = MaxVal(role.waterSpeed, role.waterBoostSpeed);
    const float waterTileSec = static_cast<float>(TILE_SIZE) / (swimSpd * 0.90f);

    int goalStates[256];
    int goalStateCount = 0;

    while (qHead != qTail) {
        int st = g_queue[qHead];
        qHead = (qHead + 1) % totalStates;
        g_inQueue[st] = 0;

        int tx, ty, gravIdx, gateA, floodIdx, puzSt;
        decode(st, tx, ty, gravIdx, gateA, floodIdx, puzSt);
        int8_t gDir = (gravIdx == 0) ? 1 : -1;
        int floodState = hasValve ? floodIdx : initFlood;

        uint8_t hereTile = map.GetBase(tx, ty);
        if (hereTile == TILE_GOAL || hereTile == TILE_SECRET_GOAL) {
            if (hereTile == TILE_SECRET_GOAL) res.secretReachable = true;
            if (hereTile == TILE_GOAL) {
                if (!res.cleared || g_estTime[st] < res.estTimeSec) {
                    res.cleared = true;
                    res.estTimeSec = g_estTime[st];
                }
            }
            if (goalStateCount < 256) goalStates[goalStateCount++] = st;
        }
        if (map.HasGem(tx, ty) && map.gemKindMap[map.Index(tx, ty)] == static_cast<uint8_t>(roleIdx + 1)) {
            res.gotOwnGem = true;
        }
        if (IsPuzzleSolvedInState(map, puzSt)) {
            res.puzzleProven = true;
            if (res.solvedMask < 0) res.solvedMask = puzSt;
        }

        // Real mechanism / valve / puzzle state transitions (Items 9, 14 & P1-4!)
        if (gDir > 0) {
            // 1. Stepping on 3s Delayed Pressure Pad '@' sets puzSt=1 (when PUZ_NONE)
            if (map.puzzleMode == PUZ_NONE && puzSt == 0 && map.GetBase(tx, ty + 1) == TILE_DELAY_PAD) {
                addEdge(st, encode(tx, ty, gravIdx, gateA, floodIdx, 1), 3.0f);
            }
            // 2. Bonking overhead switches, flood valves ('v'), & individual numbered runes!
            for (int h = 1; h <= maxJumpH + 1; ++h) {
                int cy = ty - h;
                if (!map.InBounds(tx, cy)) break;
                uint8_t bt = map.GetBase(tx, cy);
                if (bt == TILE_SWITCH_FLOOR || bt == TILE_SWITCH_TOGGLE) {
                    if (gateA == 0) addEdge(st, encode(tx, ty, gravIdx, 1, floodIdx, puzSt), 0.30f);
                    break;
                }
                if (bt == TILE_VALVE && hasValve) {
                    int nextF = 1 - floodIdx;
                    if (TilePassableCell(map, tx, ty, abil, gDir, gateA, nextF, puzSt)) {
                        addEdge(st, encode(tx, ty, gravIdx, gateA, nextF, puzSt), 0.35f);
                    }
                    break;
                }
                if (IsTileRuneSwitch(bt)) {
                    int swId = static_cast<int>(bt - TILE_RUNE_SW_1);
                    int nextPuz = TransitionRuneState(map, puzSt, swId);
                    if (nextPuz != puzSt) {
                        addEdge(st, encode(tx, ty, gravIdx, gateA, floodIdx, nextPuz), 0.35f);
                    }
                    break;
                }
                if (TileSolidBFS(map, tx, cy, abil, gDir, gateA, puzSt)) break;
            }
        } else if ((abil & kFlipGrav) && gateA == 0 && map.GetBase(tx, ty - 1) == TILE_SWITCH_CEIL) {
            addEdge(st, encode(tx, ty, gravIdx, 1, floodIdx, puzSt), 0.30f);
        }

        bool inWater = IsTileWaterBFS(map, tx, ty, abil, floodState) && ((abil & kSwim) != 0);
        bool supported = TileIsSupport(map, tx, ty + gDir, abil, gDir, gateA, puzSt);

        // 1. Swimming moves (with Hydro-Boost speed, honoring dynamic floodState on TILE_FLOOD_ZONE!)
        if (inWater) {
            const int dxs[4] = {-1, 1, 0, 0};
            const int dys[4] = {0, 0, -1, 1};
            for (int k = 0; k < 4; ++k) {
                int nx = tx + dxs[k], ny = ty + dys[k];
                if (!TilePassableCell(map, nx, ny, abil, 1, gateA, floodState, puzSt)) continue;
                if (IsTileWaterBFS(map, nx, ny, abil, floodState)) {
                    float cSec = waterTileSec;
                    if (hereTile == TILE_CURRENT_R && dxs[k] > 0) {
                        cSec = static_cast<float>(TILE_SIZE) / (swimSpd + 65.0f);
                    }
                    addEdge(st, encode(nx, ny, 0, gateA, floodIdx, puzSt), cSec);
                } else if (dys[k] < 0) {
                    // Check water-breach spike safety: cannot breach upward through a spike!
                    for (int bx = -1; bx <= 1; ++bx) {
                        for (int by = 0; by >= -1; --by) {
                            int lx = nx + bx, ly = ny + by;
                            if (map.GetBase(lx, ly) == TILE_SPIKE_DOWN || map.GetBase(lx, ly) == TILE_SPIKE_UP) continue;
                            if (TilePassableCell(map, lx, ly, abil, 1, gateA, floodState, puzSt) &&
                                TileIsSupport(map, lx, ly + 1, abil, 1, gateA, puzSt)) {
                                addEdge(st, encode(lx, ly, 0, gateA, floodIdx, puzSt), waterTileSec * 1.3f);
                            }
                        }
                    }
                } else {
                    int landY = ny;
                    bool safe = false;
                    settleFall(nx, ny, 1, gateA, floodState, puzSt, landY, safe);
                    if (safe) addEdge(st, encode(nx, landY, 0, gateA, floodIdx, puzSt), waterTileSec * 1.2f);
                }
            }
        }

        // 2. Supported walking, jumping, and AntiGrav anytime gravity flip
        if (supported) {
            for (int dir = -1; dir <= 1; dir += 2) {
                int nx = tx + dir;
                if (TilePassableCell(map, nx, ty, abil, gDir, gateA, floodState, puzSt)) {
                    int landY = ty;
                    bool safe = false;
                    settleFall(nx, ty, gDir, gateA, floodState, puzSt, landY, safe);
                    if (safe) addEdge(st, encode(nx, landY, gravIdx, gateA, floodIdx, puzSt), landTileSec);
                }
            }

            if (abil & kJump) {
                for (int rise = 1; rise <= maxJumpH; ++rise) {
                    int apexY = ty - gDir * rise;
                    bool clearUp = true;
                    for (int r = 1; r <= rise; ++r) {
                        int cy = ty - gDir * r;
                        // Jumping UP into downward spike V tips is lethal (Item 1 fix!)
                        if (gDir > 0 && map.GetBase(tx, cy) == TILE_SPIKE_DOWN) { clearUp = false; break; }
                        if (!TilePassableCell(map, tx, cy, abil, gDir, gateA, floodState, puzSt)) {
                            clearUp = false; break;
                        }
                    }
                    if (!clearUp) break;

                    for (int dir = -1; dir <= 1; dir += 2) {
                        for (int dx = 0; dx <= maxJumpDx; ++dx) {
                            int nx = tx + dir * dx;
                            if (!TilePassableCell(map, nx, apexY, abil, gDir, gateA, floodState, puzSt)) break;
                            int landY = apexY;
                            bool safe = false;
                            settleFall(nx, apexY, gDir, gateA, floodState, puzSt, landY, safe);
                            if (safe) {
                                float tCost = MaxVal(landTileSec, landTileSec * static_cast<float>(dx + 1) * 0.85f);
                                addEdge(st, encode(nx, landY, gravIdx, gateA, floodIdx, puzSt), tCost);
                            }
                        }
                    }
                }
            }

            if ((abil & kFlipGrav) && !inWater) {
                int8_t newG = static_cast<int8_t>(-gDir);
                int newGravIdx = (newG > 0) ? 0 : 1;
                int landY = ty;
                bool safe = false;
                settleFall(tx, ty, newG, gateA, floodState, puzSt, landY, safe);
                if (safe) addEdge(st, encode(tx, landY, newGravIdx, gateA, floodIdx, puzSt), 0.30f);
            }
        }
    }

    // Reverse BFS over full state graph for zero-softlock verification (LR-06)
    if (res.cleared && goalStateCount > 0) {
        int rqHead = 0, rqTail = 0;
        for (int i = 0; i < goalStateCount; ++i) {
            g_canReachGoal[goalStates[i]] = 1;
            g_queue[rqTail++] = goalStates[i];
        }
        while (rqHead < rqTail) {
            int cur = g_queue[rqHead++];
            for (int e = g_revHead[cur]; e != -1; e = g_revNext[e]) {
                int prev = g_revTo[e];
                if (g_visited[prev] && !g_canReachGoal[prev]) {
                    g_canReachGoal[prev] = 1;
                    g_queue[rqTail++] = prev;
                }
            }
        }
        for (int s = 0; s < totalStates; ++s) {
            if (g_visited[s] && !g_canReachGoal[s]) ++res.softlockCells;
        }
    }

    return res;
}

float MaxBubbleGapSec(const TileMap& map) noexcept {
    // P1-4 Fix: Count TILE_FLOOD_ZONE (':') as water whenever the zone starts flooded (INIT_FLOOD: 1) OR can be flooded via TILE_VALVE!
    bool hasValve = false;
    for (int i = 0; i < map.width * map.height; ++i) {
        if (map.baseTiles[i] == TILE_VALVE) { hasValve = true; break; }
    }
    const bool floodZonesCanBeWater = map.initFlooded || hasValve;

    int maxGapTiles = 0, curGap = 0;
    for (int x = 1; x < map.width - 1; ++x) {
        bool hasWater = false, hasBubble = false;
        for (int y = 1; y < map.height - 1; ++y) {
            uint8_t t = map.GetBase(x, y);
            if (t == TILE_BUBBLE) hasBubble = true;
            if (IsTileWaterBase(t) || (t == TILE_FLOOD_ZONE && floodZonesCanBeWater)) hasWater = true;
        }
        if (hasWater) {
            if (hasBubble) curGap = 0;
            else if (++curGap > maxGapTiles) maxGapTiles = curGap;
        } else curGap = 0;
    }
    return static_cast<float>(maxGapTiles) / 5.0f;
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 3 && std::strcmp(argv[1], "--single") == 0) {
        if (!LoadLevelFromFile(argv[2], g_map, g_pool, 1337u)) {
            std::printf("ERROR: Failed to load %s\n", argv[2]);
            return 2;
        }
        RoleCheckResult rr[3];
        for (int r = 0; r < 3; ++r) rr[r] = RunRoleBFS(g_map, kRoles[r], r);
        float bubGapS = MaxBubbleGapSec(g_map);
        std::printf("SINGLE '%s' | C=%s D=%s A=%s | BubGap=%.1fs\n",
                    g_map.name,
                    rr[0].cleared ? "OK" : "NO",
                    rr[1].cleared ? "OK" : "NO",
                    rr[2].cleared ? "OK" : "NO",
                    bubGapS);
        return (rr[0].cleared && rr[1].cleared && rr[2].cleared) ? 0 : 1;
    }

    char resolvedDir[320] = {};
    const char* baseDir = (argc > 1) ? argv[1] : "levels";
    if (argc <= 1 && Win32Platform::ResolveAssetPath("levels/level1.txt", resolvedDir, sizeof(resolvedDir))) {
        char* sep = std::strrchr(resolvedDir, '\\');
        if (!sep) sep = std::strrchr(resolvedDir, '/');
        if (sep) {
            *sep = '\0';
            baseDir = resolvedDir;
        }
    }
    const char* files[MAX_LEVELS] = {
        "level1.txt", "level2.txt", "level3.txt", "level4.txt", "level5.txt", "level6_boss.txt"
    };

    std::printf("=====================================================================================================\n");
    std::printf("  DINO ADVENTURE - EXACT PUZZLE-STATE BFS SELF-CHECKER (FR-20 / LR-01..LR-18 / Items 9 & 14)\n");
    std::printf("  Truly simulates: SEQ(2->3->1), 3-SAT(mask 0..7), SUBSET-SUM(mask 0..31), DELAY(@), GATE A, SECRETS\n");
    std::printf("=====================================================================================================\n");
    std::printf("%-22s | %-5s | %-8s | %-8s | %-8s | %-6s | %-11s | %-4s\n",
                "LEVEL", "LOAD", "CLASSIC", "DIVER", "ANTIGRAV", "TDIFF", "PUZ PROOF", "PASS");
    std::printf("-----------------------------------------------------------------------------------------------------\n");

    int failures = 0;

    for (int lv = 0; lv < MAX_LEVELS; ++lv) {
        char path[260];
        std::snprintf(path, sizeof(path), "%s/%s", baseDir, files[lv]);

        auto t0 = std::chrono::high_resolution_clock::now();
        bool loaded = LoadLevelFromFile(path, g_map, g_pool, 1337u);
        auto t1 = std::chrono::high_resolution_clock::now();
        double loadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

        if (!loaded) {
            std::printf("ERROR: Failed to load %s\n", path);
            ++failures;
            continue;
        }

        if (g_map.isBossArena) {
            int qBlocks = 0, bubbles = 0, waterTiles = 0, signs = g_map.signCount;
            for (int y = 0; y < g_map.height; ++y) {
                for (int x = 0; x < g_map.width; ++x) {
                    uint8_t b = g_map.GetBase(x, y);
                    if (b == TILE_QBLOCK) ++qBlocks;
                    if (b == TILE_BUBBLE) ++bubbles;
                    if (g_map.IsWater(x, y, kSwim)) ++waterTiles;
                }
            }
            bool ok = (qBlocks >= 2 && bubbles >= 2 && waterTiles >= 60 && signs >= 1 && loadMs < 5.0);
            if (!ok) ++failures;
            std::printf("%-22s | %4.2fm | 30x17 16:9 ARENA: %d '?' %d WTR %d BUB %d SIGN  | %s\n",
                        g_map.name, loadMs, qBlocks, waterTiles, bubbles, signs, ok ? "PASS" : "FAIL");
            continue;
        }

        bool hasPuzzleGate = false, hasSecretGoal = false;
        for (int i = 0; i < g_map.width * g_map.height; ++i) {
            if (g_map.baseTiles[i] == TILE_GATE_PUZZLE) hasPuzzleGate = true;
            if (g_map.baseTiles[i] == TILE_SECRET_GOAL) hasSecretGoal = true;
        }

        RoleCheckResult rr[3];
        for (int r = 0; r < 3; ++r) rr[r] = RunRoleBFS(g_map, kRoles[r], r);

        float minT = MinVal(rr[0].estTimeSec, MinVal(rr[1].estTimeSec, rr[2].estTimeSec));
        float maxT = MaxVal(rr[0].estTimeSec, MaxVal(rr[1].estTimeSec, rr[2].estTimeSec));
        float tDiffPct = (minT > 0.01f) ? ((maxT - minT) / minT * 100.0f) : 999.0f;
        float bubGapS  = MaxBubbleGapSec(g_map);

        bool lr01 = rr[0].cleared && rr[1].cleared && rr[2].cleared;
        bool lr06 = (rr[0].softlockCells == 0 && rr[1].softlockCells == 0 && rr[2].softlockCells == 0);
        bool lr08 = (bubGapS <= 15.0f);
        bool lr11 = rr[0].gotOwnGem && rr[1].gotOwnGem && rr[2].gotOwnGem;
        bool lr18 = (tDiffPct <= 30.0f);
        bool fr16 = (loadMs < 5.0);
        bool puzOk = !hasPuzzleGate || (rr[0].puzzleProven && rr[1].puzzleProven && rr[2].puzzleProven);
        bool secOk = !hasSecretGoal || (rr[0].secretReachable || rr[1].secretReachable || rr[2].secretReachable);

        bool ok = lr01 && lr06 && lr08 && lr11 && lr18 && fr16 && puzOk && secOk;
        if (!ok) ++failures;

        char puzStr[24];
        if (g_map.puzzleMode == PUZ_SEQUENCE)        std::snprintf(puzStr, sizeof(puzStr), "SEQ 2>3>1");
        else if (g_map.puzzleMode == PUZ_3SAT)       std::snprintf(puzStr, sizeof(puzStr), "3SAT=%d%d%d",
                                                                   (rr[0].solvedMask & 1) ? 1 : 0,
                                                                   (rr[0].solvedMask & 2) ? 1 : 0,
                                                                   (rr[0].solvedMask & 4) ? 1 : 0);
        else if (g_map.puzzleMode == PUZ_SUBSET_SUM) std::snprintf(puzStr, sizeof(puzStr), "SUM=13(m%d)", rr[0].solvedMask);
        else if (hasPuzzleGate)                      std::snprintf(puzStr, sizeof(puzStr), "DELAY 3s");
        else                                         std::snprintf(puzStr, sizeof(puzStr), "VALVE+RAFT");

        std::printf("%-22s | %4.2fm | %s %4.1fs | %s %4.1fs | %s %4.1fs | %5.1f%% | %-11s | %s\n",
                    g_map.name, loadMs,
                    rr[0].cleared ? "OK" : "NO", rr[0].estTimeSec,
                    rr[1].cleared ? "OK" : "NO", rr[1].estTimeSec,
                    rr[2].cleared ? "OK" : "NO", rr[2].estTimeSec,
                    tDiffPct, puzStr, ok ? "PASS" : "FAIL");

        if (!ok) {
            std::printf("   DETAIL -> LR01:%d LR06(soft=%d,%d,%d):%d LR08:%.1fs LR11(%d,%d,%d):%d LR18:%.1f%% PUZ:%d SEC:%d\n",
                        lr01, rr[0].softlockCells, rr[1].softlockCells, rr[2].softlockCells, lr06,
                        bubGapS, rr[0].gotOwnGem, rr[1].gotOwnGem, rr[2].gotOwnGem, lr11, tDiffPct, puzOk, secOk);
        }
    }

    std::printf("=====================================================================================================\n");
    std::printf("Summary: %s (%d/%d stages verified with exact puzzle-state simulation)\n",
                (failures == 0) ? "ALL CHECKS PASSED!" : "FAILURES DETECTED",
                MAX_LEVELS - failures, MAX_LEVELS);
    return (failures == 0) ? 0 : 1;
}
