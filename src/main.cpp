/*
 * StructureSizeUnlock - lifts the 64x64x64 structure block size limit.
 *
 * Minecraft Bedrock limits structure size to 64 in each direction in two
 * places; this mod rewrites the constants in both when it loads:
 *
 *  H. The shared "max structure size" helper. It returns the three limits
 *     (X, Y, Z) and is used by the structure block screen, the /structure
 *     command, the script structure manager and server-side validation.
 *       mov w9,#64 / mov w1,#64 / sub w8,w8,w0,sxth   -> mov wN,#kMaxSize
 *  A/B. The size setter clamps X and Z to [1, 64] (Y is not clamped). The
 *     compiler laid this function out two different ways across game
 *     versions, so there are two mutually exclusive variants:
 *       A: 1.26.60.4, 1.26.62.01     B: 1.26.70.03, 1.26.71.01
 *     Whichever one exists in the running game is patched.
 *
 * Every site is located by byte signature (patched instructions, relative
 * branches and adrp/add pairs are wildcarded) and its original instruction is
 * verified. All sites are checked first; if any one differs (other game build)
 * nothing is written and load() returns false.
 *
 * Idea and the two-variant structure follow StructureLimitRemover by
 * fangkuaichaoge (MIT); the signatures and code here were derived again from
 * the binaries.
 *
 * Edit kMaxSize below to change the limit (65..4095).
 */
#include <android/log.h>
#include <array>
#include <cstdint>
#include <cstring>

#include "pl/Mod.hpp"
#include "pl/memory/Patch.hpp"
#include "pl/memory/Signature.hpp"

/* ------------------------------ settings -------------------------------- */
constexpr uint32_t kMaxSize = 999; /* new limit for X, Y and Z (65..4095)     */
/* ------------------------------------------------------------------------ */

namespace {

constexpr const char *kTag = "StructureSizeUnlock";

static_assert(kMaxSize >= 65 && kMaxSize <= 4095,
              "kMaxSize must be 65..4095 (cmp #imm12 limit; sizes are int16)");

enum class Kind {
    MovzImm,   /* movz wd,#64        -> movz wd,#N  (imm16 field replaced)   */
    CmpImm,    /* cmp  wn,#64        -> cmp  wn,#N  (imm12 field replaced)   */
    SubToMovz8 /* sub w8,w8,w0,sxth  -> movz w8,#N                           */
};

constexpr uint32_t patchWord(Kind k, uint32_t orig, uint32_t n) {
    switch (k) {
    case Kind::MovzImm: return (orig & ~(0xFFFFu << 5)) | (n << 5);
    case Kind::CmpImm: return (orig & ~(0xFFFu << 10)) | (n << 10);
    case Kind::SubToMovz8: return 0x52800008u | (n << 5);
    }
    return orig;
}

/* The encoders must reproduce the known-good 999 patches exactly. */
static_assert(patchWord(Kind::MovzImm, 0x52800809u, 999) == 0x52807CE9u);
static_assert(patchWord(Kind::MovzImm, 0x52800801u, 999) == 0x52807CE1u);
static_assert(patchWord(Kind::SubToMovz8, 0x4B20A108u, 999) == 0x52807CE8u);
static_assert(patchWord(Kind::MovzImm, 0x5280080Cu, 999) == 0x52807CECu);
static_assert(patchWord(Kind::CmpImm, 0x7101013Fu, 999) == 0x710F9D3Fu);
static_assert(patchWord(Kind::CmpImm, 0x710101BFu, 999) == 0x710F9DBFu);
static_assert(patchWord(Kind::CmpImm, 0x7101015Fu, 999) == 0x710F9D5Fu);
static_assert(patchWord(Kind::CmpImm, 0x7101017Fu, 999) == 0x710F9D7Fu);

struct Site {
    uint32_t offset;   /* bytes from the signature match */
    uint32_t original; /* instruction the game ships     */
    Kind kind;
};

struct Group {
    const char *name;
    const char *signature;
    bool required;
    Site sites[3];
};

/* H: shared helper (6 instructions) */
const char *const kSigHelper =
    "28 3C 00 13 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? "
    "20 81 08 AA C0 03 5F D6";;

/* A: size setter clamp, 1.26.60.x layout */
const char *const kSigClampA =
    "6A 3C 00 13 ?? ?? ?? ?? 0D 88 40 B9 01 10 20 1E "
    "28 01 08 0B 09 2C 50 29 48 01 08 4B 4A A1 22 4B "
    "7F 01 08 6B 68 B1 88 1A ?? ?? ?? ?? 29 B1 8C 1A "
    "5F 01 08 6B 48 B1 88 1A ?? ?? ?? ?? AA B1 8C 1A ";;

/* B: size setter clamp, 1.26.70.x layout */
const char *const kSigClampB =
    "FF 83 01 D1 FD 7B 02 A9 F7 1B 00 F9 F6 57 04 A9 "
    "F4 4F 05 A9 FD 83 00 91 57 D0 3B D5 F3 03 00 AA "
    "00 60 01 91 E8 16 40 F9 F4 03 03 2A F5 03 02 2A "
    "F6 03 01 AA A8 83 1F F8 ?? ?? ?? ?? 08 00 40 F9 "
    "09 08 40 B9 60 62 01 91 E8 07 00 F9 E9 13 00 B9 "
    "?? ?? ?? ?? 88 3E 00 13 C9 06 40 B9 0A 04 40 B9 "
    "?? ?? ?? ?? 60 62 01 91 E1 23 00 91 09 01 09 4B "
    "08 A1 35 4B 29 01 0A 4B EA 2F 41 29 7F 01 09 6B "
    "69 B1 89 1A EB 13 40 B9 ?? ?? ?? ?? 4A B1 8C 1A "
    "1F 01 09 6B 08 B1 89 1A ?? ?? ?? ?? 69 B1 8C 1A ";;

const Group kGroups[] = {
    {"helper", kSigHelper, true,
     {{4, 0x52800809u, Kind::MovzImm},
      {8, 0x52800801u, Kind::MovzImm},
      {12, 0x4B20A108u, Kind::SubToMovz8}}},
    {"clampA", kSigClampA, false,
     {{4, 0x5280080Cu, Kind::MovzImm},
      {40, 0x7101013Fu, Kind::CmpImm},
      {56, 0x710101BFu, Kind::CmpImm}}},
    {"clampB", kSigClampB, false,
     {{96, 0x5280080Cu, Kind::MovzImm},
      {136, 0x7101015Fu, Kind::CmpImm},
      {152, 0x7101017Fu, Kind::CmpImm}}},
};
constexpr size_t kGroupCount = sizeof(kGroups) / sizeof(kGroups[0]);

constexpr std::array<uint8_t, 4> le(uint32_t w) {
    return {static_cast<uint8_t>(w), static_cast<uint8_t>(w >> 8),
            static_cast<uint8_t>(w >> 16), static_cast<uint8_t>(w >> 24)};
}

enum class State { Original, Patched, Bad };

State inspect(uintptr_t addr, uint32_t original, uint32_t patched) {
    const auto cur = pl::memory::readBytes(addr, 4);
    if (cur.size() != 4) return State::Bad;
    if (std::memcmp(cur.data(), le(patched).data(), 4) == 0) return State::Patched;
    if (std::memcmp(cur.data(), le(original).data(), 4) == 0) return State::Original;
    return State::Bad;
}

} // namespace

class StructureSizeUnlockMod {
public:
    /* All-or-nothing: resolve + verify every site first, then write. */
    bool load() {
        uintptr_t base[kGroupCount] = {};
        bool anyClamp = false;
        for (size_t g = 0; g < kGroupCount; ++g) {
            base[g] = pl::memory::resolveSignature(kGroups[g].signature,
                                                   "libminecraftpe.so");
            if (!base[g] && kGroups[g].required) {
                fail("required group not found", kGroups[g].name);
                return false;
            }
            if (base[g] && !kGroups[g].required) anyClamp = true;
        }
        if (!anyClamp) {
            fail("no size-clamp variant found", "clamp");
            return false;
        }

        struct Pending { uintptr_t addr; uint32_t word; };
        Pending todo[kGroupCount * 3];
        size_t n = 0;
        for (size_t g = 0; g < kGroupCount; ++g) {
            if (!base[g]) continue;
            for (const Site &s : kGroups[g].sites) {
                const uint32_t want = patchWord(s.kind, s.original, kMaxSize);
                const uintptr_t addr = base[g] + s.offset;
                const State st = inspect(addr, s.original, want);
                if (st == State::Bad) {
                    fail("unexpected instruction", kGroups[g].name);
                    return false;
                }
                if (st == State::Original) todo[n++] = {addr, want};
            }
        }
        for (size_t i = 0; i < n; ++i) {
            if (!pl::memory::writeBytes(todo[i].addr, le(todo[i].word),
                                        "structure_size")) {
                fail("write failed", "write");
                return false;
            }
        }
        __android_log_print(ANDROID_LOG_INFO, kTag, "limit raised to %u (%zu writes)",
                            kMaxSize, n);
        return true;
    }

private:
    static void fail(const char *why, const char *where) {
        __android_log_print(ANDROID_LOG_WARN, kTag,
                            "%s [%s] - different game build, nothing was changed",
                            why, where);
    }
};

static StructureSizeUnlockMod mod;
PL_REGISTER_MOD(StructureSizeUnlockMod, mod)
