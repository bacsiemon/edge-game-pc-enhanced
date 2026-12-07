#include "config/mod_state.h"
#include "menus/smooth/smooth_shared.h"
#include <cmath>
#include <cstring>
#include <vector>

namespace {

using namespace edgemod;

EDGE_STATIC_WSTR(g_wstrDot, ".");

// ------------------------------------------------------------------
// 5. Time Format hooks (time_format.py)
// ------------------------------------------------------------------
static const char kFmtLvlModern[] = "%d:%.2d.%.2d";
static const char kFmtEdgeNeg[]   = "-%d.%.2d";
static const char kFmtEdgePos[]   = "%d.%.2d";

static const char* __cdecl PickLevelFmt() {
    return g_timeFmt ? kFmtLvlModern : reinterpret_cast<const char*>(0x58cc58);
}

static void __declspec(naked) hk_timeFmtPush() {
    __asm {
        push eax
        push ecx
        push edx
        call PickLevelFmt
        pop edx
        pop ecx
        xchg DWORD PTR [esp + 4], eax
        xchg DWORD PTR [esp], eax
        ret
    }
}

static void __declspec(naked) hk_fmtSelEdge() {
    __asm {
        mov ecx, 0x58cc70
        mov edx, 0x58cc80
        cmp BYTE PTR g_timeFmt, 0
        je fse_go
        mov ecx, OFFSET kFmtEdgeNeg
        mov edx, OFFSET kFmtEdgePos
    fse_go:
        cmp DWORD PTR [ebp - 0xfc], 0
        jle fse_out
        mov ecx, edx
    fse_out:
        ret
    }
}

static void __declspec(naked) hk_sepScaleYPush() {
    __asm {
        push eax
        mov eax, 0x1000
        cmp BYTE PTR g_timeFmt, 0
        je ssy_go
        mov eax, 0x2000
    ssy_go:
        xchg DWORD PTR [esp + 4], eax
        xchg DWORD PTR [esp], eax
        ret
    }
}

static const EdgeWString* __cdecl PickSep2Wstr() {
    return g_timeFmt ? &g_wstrDot : reinterpret_cast<const EdgeWString*>(0x58d0d8);
}

static void __declspec(naked) hk_sep2WstrPush() {
    __asm {
        push eax
        push ecx
        push edx
        call PickSep2Wstr
        pop edx
        pop ecx
        xchg DWORD PTR [esp + 4], eax
        xchg DWORD PTR [esp], eax
        ret
    }
}

// ------------------------------------------------------------------
// 6. Skip Intro hooks (skip_intro.py)
// ------------------------------------------------------------------
static void __cdecl InitSkipIntro_Impl(uint8_t* ms) {
    if (!g_skipIntro) return;
    constexpr float kFrame253 = 253.0f;
    *reinterpret_cast<float*>(ms + 0x164) = kFrame253;
    ms[0x11c] = 1; // silence logo_splash SFX
    uint8_t* node0 = *reinterpret_cast<uint8_t**>(ms + 0x120);
    if (node0 != nullptr) *reinterpret_cast<float*>(node0 + 0x20) = kFrame253;
    uint8_t* node1 = *reinterpret_cast<uint8_t**>(ms + 0x128);
    if (node1 != nullptr) *reinterpret_cast<float*>(node1 + 0x20) = kFrame253;
}

static void __declspec(naked) hk_initSkipIntro() {
    __asm {
        push ecx
        push esi
        call InitSkipIntro_Impl
        add esp, 4
        pop ecx
        mov eax, 0x421ff0
        jmp eax
    }
}

static void __declspec(naked) hk_getCamIntroT() {
    __asm {
        movss xmm0, DWORD PTR [esi + 0x164]
        cmp BYTE PTR g_skipIntro, 0
        je gcit_ret
        movss xmm0, DWORD PTR [esi + 0x158]
    gcit_ret:
        ret
    }
}

static void __declspec(naked) hk_getCamIntroT1() {
    __asm {
        movss xmm1, DWORD PTR [esi + 0x164]
        cmp BYTE PTR g_skipIntro, 0
        je gcit1_ret
        movss xmm1, DWORD PTR [esi + 0x158]
    gcit1_ret:
        ret
    }
}

static void __declspec(naked) hk_evalSplineCurve() {
    __asm {
        cmp BYTE PTR g_skipIntro, 0
        je esc_go
        test ecx, ecx
        je esc_go
        mov eax, DWORD PTR [ecx + 0x30]
        test eax, eax
        je esc_go
        cmp DWORD PTR [eax], 0x3fc00000 // 1.5f
        jne esc_go
        mov DWORD PTR [esp + 4], 0x43a00000 // 320.0f
    esc_go:
        mov eax, 0x4392e0
        jmp eax
    }
}

// Helper to emit a SkipIntro intro gate (`0x49c26b`, `0x49c30f`, `0x49c884`, `0x49c97d`) referencing &g_skipIntro
static void RegIntroGate(uint32_t siteVa, uint8_t rmModRm, uint32_t runVa, uint32_t skipVa) {
    // Original 37B:
    // +0: 80 b8/be 5c 01 00 00 00 (7B) cmp byte ptr [reg+0x15c], 0
    // +7: 75 rel8 (2B -> skipVa)
    // +9: f3 0f 10 80/86 64 01 00 00 (8B)
    // +17: f3 0f 10 88/8e 58 01 00 00 (8B)
    // +25: 0f 5a c0 0f 5a c9 (6B)
    // +31: 66 0f 2f c1 (4B)
    // +35: 76 rel8 (2B -> skipVa)
    uint8_t exp[37] = {
        0x80, rmModRm, 0x5c, 0x01, 0x00, 0x00, 0x00,
        0x75, static_cast<uint8_t>(skipVa - (siteVa + 9)),
        0xf3, 0x0f, 0x10, static_cast<uint8_t>(rmModRm == 0xb9 ? 0x81 : 0x86), 0x64, 0x01, 0x00, 0x00,
        0xf3, 0x0f, 0x10, static_cast<uint8_t>(rmModRm == 0xb9 ? 0x89 : 0x8e), 0x58, 0x01, 0x00, 0x00,
        0x0f, 0x5a, 0xc0, 0x0f, 0x5a, 0xc9,
        0x66, 0x0f, 0x2f, 0xc1,
        0x76, static_cast<uint8_t>(skipVa - (siteVa + 37))
    };
    uint32_t gAddr = reinterpret_cast<uint32_t>(&g_skipIntro);
    // Replacement (35B + 2 NOPs = 37B):
    // +0: 80 3d <addr> 00 (7B)
    // +7: 75 rel8 (2B -> runVa)
    // +9: 80 rm 5c 01 00 00 00 (7B)
    // +16: 75 rel8 (2B -> skipVa)
    // +18: f3 0f 10 81/86 64 01 00 00 (8B)
    // +26: 0f 2e 81/86 58 01 00 00 (7B) ucomiss xmm0, [reg+0x158]
    // +33: 76 rel8 (2B -> skipVa)
    // +35: 90 90
    uint8_t rep[37] = {
        0x80, 0x3d, 0, 0, 0, 0, 0x00,
        0x75, static_cast<uint8_t>(runVa - (siteVa + 9)),
        0x80, rmModRm, 0x5c, 0x01, 0x00, 0x00, 0x00,
        0x75, static_cast<uint8_t>(skipVa - (siteVa + 18)),
        0xf3, 0x0f, 0x10, static_cast<uint8_t>(rmModRm == 0xb9 ? 0x81 : 0x86), 0x64, 0x01, 0x00, 0x00,
        0x0f, 0x2e, static_cast<uint8_t>(rmModRm == 0xb9 ? 0x81 : 0x86), 0x58, 0x01, 0x00, 0x00,
        0x76, static_cast<uint8_t>(skipVa - (siteVa + 35)),
        0x90, 0x90
    };
    std::memcpy(&rep[2], &gAddr, 4);
    RegBytes(siteVa, exp, rep, 37);
}

// ------------------------------------------------------------------
// 7. Music Start hook (Cube::update 0x490302: bypass cube->state==3 wait when "fall")
// ------------------------------------------------------------------
static void __declspec(naked) hk_musicStartGate() {
    __asm {
        cmp BYTE PTR g_musicStart, 0
        jne msg_go
        cmp eax, 3
        je msg_skip
    msg_go:
        mov eax, 0x490307
        jmp eax
    msg_skip:
        mov eax, 0x49034b
        jmp eax
    }
}


} // namespace

namespace edgemod {

// ------------------------------------------------------------------
// 8. Reset Score helpers (used by in-place Reset Normal/Turbo Score confirm popups)
// ------------------------------------------------------------------
void ResetNormalScores_Impl() {
    uint8_t* sm = GetScreenMgr();
    if (sm == nullptr) return;
    uint8_t* saveData = sm + 0x298;
    // Clear std::map<int, LevelSaveInfo> values (completed, time, prismCount, rank) at saveData+0x4
    uint8_t* head = *reinterpret_cast<uint8_t**>(saveData + 0x8);
    if (head != nullptr) {
        uint8_t* node = *reinterpret_cast<uint8_t**>(head + 0x0); // leftmost node
        while (node != nullptr && node != head && node[0x21] == 0) {
            std::memset(node + 0x10, 0, 16);
            uint8_t* r = *reinterpret_cast<uint8_t**>(node + 0x8);
            if (r[0x21] == 0) {
                node = r;
                while ((*reinterpret_cast<uint8_t**>(node + 0x0))[0x21] == 0) {
                    node = *reinterpret_cast<uint8_t**>(node + 0x0);
                }
            } else {
                uint8_t* p = *reinterpret_cast<uint8_t**>(node + 0x4);
                while (p[0x21] == 0 && node == *reinterpret_cast<uint8_t**>(p + 0x8)) {
                    node = p;
                    p = *reinterpret_cast<uint8_t**>(p + 0x4);
                }
                node = p;
            }
        }
    }
    *reinterpret_cast<int32_t*>(saveData + 0x2c) = 0; // lastPlayedLevelType
    *reinterpret_cast<int32_t*>(saveData + 0x30) = 0; // lastPlayedLevelIndex[standard]
    *reinterpret_cast<int32_t*>(saveData + 0x34) = 0; // lastPlayedLevelIndex[extended]
    *reinterpret_cast<int32_t*>(saveData + 0x38) = 0; // lastPlayedLevelIndex[bonus]
    Game_SaveUserSettings(saveData);
    ResetNormalCustomLastPlayed(true);
    DeleteAllPbGhosts(false);
}


} // namespace edgemod

void RegisterMiscGameplay() {
    using namespace edgemod;

    // 5. Time Format
    {
        const uint8_t exA[5] = {0x68, 0x58, 0xcc, 0x58, 0x00};
        RegRelCall(0x4aa139, exA, 5, 5, &hk_timeFmtPush);
        const uint8_t exB[5] = {0x68, 0x88, 0xcc, 0x58, 0x00};
        RegRelCall(0x4aa96f, exB, 5, 5, &hk_timeFmtPush);

        const uint8_t exEdge[14] = {0x7e, 0x07, 0x68, 0x70, 0xcc, 0x58, 0x00, 0xeb, 0x05, 0x68, 0x80, 0xcc, 0x58, 0x00};
        // Wait: after calling hk_fmtSelEdge, original flow needs `push ecx`! Put call at +0 (5B), push ecx (1B, 0x51), pad 8 NOPs!
        std::vector<uint8_t> repEdge(14, 0x90);
        repEdge[0] = 0xe8;
        int32_t relEdge = static_cast<int32_t>(reinterpret_cast<uint32_t>(&hk_fmtSelEdge)) - static_cast<int32_t>(0x4aa5e6 + 5);
        std::memcpy(&repEdge[1], &relEdge, 4);
        repEdge[5] = 0x51; // push ecx
        RegBytes(0x4aa5e6, exEdge, repEdge.data(), 14);

        const uint8_t exSy[5] = {0x68, 0x00, 0x10, 0x00, 0x00};
        for (uint32_t va : {0x4b022c, 0x4b034b, 0x4b743f, 0x4b75aa}) {
            RegRelCall(va, exSy, 5, 5, &hk_sepScaleYPush);
        }
        const uint8_t exD8[5] = {0x68, 0xd8, 0xd0, 0x58, 0x00};
        RegRelCall(0x4b031e, exD8, 5, 5, &hk_sep2WstrPush);
        const uint8_t exF8[5] = {0x68, 0xf8, 0xd4, 0x58, 0x00};
        RegRelCall(0x4b757c, exF8, 5, 5, &hk_sep2WstrPush);
    }

    // 6. Skip Intro
    {
        const uint8_t exCtor[5] = {0xe8, 0x89, 0x2d, 0xf8, 0xff};
        RegRelCall(0x49f262, exCtor, 5, 5, &hk_initSkipIntro);

        RegIntroGate(0x49c26b, 0xb9, 0x49c290, 0x49c2a9);
        RegIntroGate(0x49c30f, 0xb9, 0x49c334, 0x49c353);
        RegIntroGate(0x49c884, 0xbe, 0x49c8a9, 0x49c8c0);
        RegIntroGate(0x49c97d, 0xbe, 0x49c9a2, 0x49c9ba);

        const uint8_t exUpdSkip[47] = {
            0x80, 0xbe, 0x5c, 0x01, 0x00, 0x00, 0x00, 0x75, 0x1c,
            0xf3, 0x0f, 0x10, 0x86, 0x64, 0x01, 0x00, 0x00,
            0xf3, 0x0f, 0x10, 0x8e, 0x58, 0x01, 0x00, 0x00,
            0x0f, 0x5a, 0xc0, 0x0f, 0x5a, 0xc9, 0x66, 0x0f, 0x2f, 0xc1, 0x77, 0x06,
            0xc6, 0x45, 0x9b, 0x00, 0xeb, 0x04, 0xc6, 0x45, 0x9b, 0x01
        };
        uint8_t rpUpdSkip[47] = {
            0xc6, 0x45, 0x9b, 0x01,                               // mov byte ptr [ebp-0x65], 1
            0x80, 0x3d, 0, 0, 0, 0, 0x00,                         // cmp byte ptr [g_skipIntro], 0
            0x75, static_cast<uint8_t>(0x49ca86 - (0x49ca01 + 13)), // jnz 0x49ca86
            0x80, 0xbe, 0x5c, 0x01, 0x00, 0x00, 0x00,             // cmp byte ptr [esi+0x15c], 0
            0x75, 0x11,                                           // jne +17 (.not_done)
            0xf3, 0x0f, 0x10, 0x86, 0x64, 0x01, 0x00, 0x00,       // movss xmm0, [esi+0x164]
            0x0f, 0x2e, 0x86, 0x58, 0x01, 0x00, 0x00,             // ucomiss xmm0, [esi+0x158]
            0x77, static_cast<uint8_t>(0x49ca30 - (0x49ca01 + 39)), // ja 0x49ca30
            0xc6, 0x45, 0x9b, 0x00,                               // .not_done: mov byte ptr [ebp-0x65], 0
            0x90, 0x90, 0x90, 0x90
        };
        uint32_t gAddr = reinterpret_cast<uint32_t>(&g_skipIntro);
        std::memcpy(&rpUpdSkip[6], &gAddr, 4);
        RegBytes(0x49ca01, exUpdSkip, rpUpdSkip, 47);

        const uint8_t exT_esi64[8] = {0xf3, 0x0f, 0x10, 0x86, 0x64, 0x01, 0x00, 0x00};
        RegRelCall(0x49cb21, exT_esi64, 8, 8, &hk_getCamIntroT);
        RegRelCall(0x49cb34, exT_esi64, 8, 8, &hk_getCamIntroT);
        const uint8_t exT1_esi64[8] = {0xf3, 0x0f, 0x10, 0x8e, 0x64, 0x01, 0x00, 0x00};
        RegRelCall(0x49ccf7, exT1_esi64, 8, 8, &hk_getCamIntroT1);

        const uint8_t exSpl[5] = {0xe8, 0x0c, 0x6f, 0x00, 0x00};
        RegRelCall(0x4323cf, exSpl, 5, 5, &hk_evalSplineCurve);
    }

    // 7. Music Start
    {
        const uint8_t exMs[5] = {0x83, 0xf8, 0x03, 0x74, 0x44};
        RegRelJmp(0x490302, exMs, 5, 5, &hk_musicStartGate, 0x90);
    }
}
