// =============================================================================================
//  waypts_model.h - [waypts1] the pure part of waypts.h (no engine access; tested by
//  test\waypts_test.cpp). Notes 81.
//
//  ModAreaAccepts(...) decides whether a map waypoint the game refused may be placed: only when the
//  game's own preconditions hold (a player character that is in play, a satnav with a destination
//  slot, a loaded default map) and the point lies in an area target whose index is >= kFirstModArea
//  (the shipped CompleteLandNetwork has 4; areas 0 and 2 carry game-state conditions and are never
//  touched). The point-in-area test is handed in (the engine's own 0x140B94E20 in the game).
//  Search budget: the two immediates the hook rewrites, as plain values with their shipped bytes.
// =============================================================================================
#pragma once
#include <cstdint>
#include <cstring>

namespace wpm {

static const int      kFirstModArea   = 4;
static const uint32_t kPoolStock      = 0x800,  kPoolMod   = 0x1000;   // search records (mov edx, imm32)
static const uint32_t kExpandStock    = 0xC8,   kExpandMod = 0x200;    // expansions per call (mov r8d, imm32)

// the shipped instruction bytes the budget patch must find (imm32 little endian after the opcode)
static const uint8_t kPoolInsn[5]   = { 0xBA, 0x00, 0x08, 0x00, 0x00 };          // 0x140B94585 mov edx, 0x800
static const uint8_t kExpandInsn[6] = { 0x41, 0xB8, 0xC8, 0x00, 0x00, 0x00 };    // 0x1409F117A mov r8d, 0xC8

// in-memory NaviMap (loader 0x140B96820) and area target (reader 0x140B974E0) offsets
static const size_t MAP_STATE = 0x30, MAP_AREAS = 0x18, MAP_AREA_COUNT = 0x3A, AREA_STRIDE = 0x20;
static const size_t CHR_INPLAY = 0x3E1, SAT_ACTIVE = 0xD8, SAT_DEFMAP = 0x100;

typedef bool (*PipFn)(const void* area, const float* xz);
typedef const uint8_t* (*MapFn)(uint16_t index);

struct Inputs
{
    const uint8_t* satnav;   // *(0x1417EC870)
    const uint8_t* chr;      // the player character the map asks for
    const float*   pos;      // x, y, z, w (the map cursor's world point)
    MapFn          map;      // NaviSystem lookup 0x140B94480 (index -> map or null)
    PipFn          pip;      // 0x140B94E20
};

// -1 = no; otherwise the area index that accepts the point
static int ModAreaAccepts(const Inputs& in)
{
    if (!in.satnav || !in.chr || !in.pos || !in.map || !in.pip) return -1;
    if (in.chr[CHR_INPLAY] == 0) return -1;
    uint64_t active; std::memcpy(&active, in.satnav + SAT_ACTIVE, 8);
    if (!active) return -1;
    uint16_t idx; std::memcpy(&idx, in.satnav + SAT_DEFMAP, 2);
    if (idx == 0xFFFF) return -1;
    const uint8_t* m = in.map(idx);
    if (!m) return -1;
    int32_t state; std::memcpy(&state, m + MAP_STATE, 4);
    if (state != 2) return -1;
    uint16_t n; std::memcpy(&n, m + MAP_AREA_COUNT, 2);
    const uint8_t* areas; std::memcpy(&areas, m + MAP_AREAS, sizeof areas);
    if (!areas || n <= kFirstModArea) return -1;
    const float xz[2] = { in.pos[0], in.pos[2] };
    if (!(xz[0] == xz[0]) || !(xz[1] == xz[1])) return -1;           // NaN
    for (int i = kFirstModArea; i < n; ++i)
        if (in.pip(areas + static_cast<size_t>(i) * AREA_STRIDE, xz)) return i;
    return -1;
}

// the imm32 to write over a found instruction, or false if the bytes are not the shipped ones
static bool BudgetPatchOk(const uint8_t* insn, const uint8_t* expect, size_t len)
{
    return insn && std::memcmp(insn, expect, len) == 0;
}

}  // namespace wpm
