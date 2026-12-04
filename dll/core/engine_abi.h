#pragma once

#include <cstdint>
#include <cstring>

namespace edgemod {

// MSVC 2010 std::wstring release layout (24 bytes)
struct EdgeWString {
    union {
        wchar_t buf[8];
        wchar_t* ptr;
    };
    uint32_t size;
    uint32_t cap;

    void clear_sso() {
        std::memset(this, 0, sizeof(*this));
        cap = 7;
    }

    void set_literal(const wchar_t* s, uint32_t len) {
        std::memset(this, 0, sizeof(*this));
        if (len < 8) {
            std::memcpy(buf, s, (len + 1) * sizeof(wchar_t));
            size = len;
            cap = 7;
        } else {
            ptr = const_cast<wchar_t*>(s);
            size = len;
            cap = len;
        }
    }

    void free_if_heap() {
        if (cap >= 8 && ptr != nullptr) {
            using FreeFn = void(__cdecl*)(void*);
            reinterpret_cast<FreeFn>(0x4ba62a)(ptr);
            ptr = nullptr;
        }
        size = 0;
        cap = 7;
    }
};
static_assert(sizeof(EdgeWString) == 24, "EdgeWString must be 24 bytes");

#define EDGE_STATIC_WSTR(name, lit) \
    static EdgeWString name = []() { \
        EdgeWString w{}; \
        w.set_literal(L##lit, static_cast<uint32_t>(sizeof(L##lit) / sizeof(wchar_t) - 1)); \
        return w; \
    }()

// MSVC 2010 std::string release layout (28 bytes)
struct EdgeString {
    union {
        char buf[16];
        char* ptr;
    };
    uint32_t size;
    uint32_t cap;
    uint32_t pad;

    const char* c_str() const { return cap >= 16 ? ptr : buf; }

    void ctor_cstr(const char* s) {
        using CtorFn = EdgeString*(__thiscall*)(EdgeString*, const char*);
        reinterpret_cast<CtorFn>(0x4014e0)(this, s);
    }

    void dtor() {
        using DtorFn = void(__thiscall*)(EdgeString*);
        reinterpret_cast<DtorFn>(0x51e620)(this);
    }
};
static_assert(sizeof(EdgeString) == 28, "EdgeString must be 28 bytes");

// Raw game singletons
inline uint8_t* GetScreenMgr()   { return *reinterpret_cast<uint8_t**>(0x5f9080); }
inline uint8_t* GetWorldScreen() { return *reinterpret_cast<uint8_t**>(0x5f9064); }
inline uint8_t* GetMenuScreen()  { return *reinterpret_cast<uint8_t**>(0x5f91b4); }
inline uint8_t* GetRenderer()    { return *reinterpret_cast<uint8_t**>(0x5f8770); }
inline uint8_t* GetAudioPlayer() { return *reinterpret_cast<uint8_t**>(0x5f903c); }
inline uint8_t* GetLevel()       { return *reinterpret_cast<uint8_t**>(0x5f9040); }
inline uint8_t* GetMatrixStack() { return *reinterpret_cast<uint8_t**>(0x5f87d0); }

// Engine functions called from C++
inline void Game_Free(void* p) {
    reinterpret_cast<void(__cdecl*)(void*)>(0x4ba62a)(p);
}

inline void Game_PlaySfx(void* screenMgr, int sfxId) {
    reinterpret_cast<void(__thiscall*)(void*, int)>(0x4815f0)(screenMgr, sfxId);
}

inline void Game_SaveUserSettings(void* userSettings) {
    reinterpret_cast<void(__thiscall*)(void*)>(0x4927d0)(userSettings);
}

inline int Game_DrawText(
    const EdgeWString* ws, int x, int y, int scaleX, int scaleY,
    int shadowFlag, int a7, int alignFlags
) {
    return reinterpret_cast<int(__cdecl*)(const EdgeWString*, int, int, int, int, int, int, int)>(0x4a6c80)(
        ws, x, y, scaleX, scaleY, shadowFlag, a7, alignFlags
    );
}

inline void Game_GetLocalizedWString(EdgeWString* out, int strId) {
    reinterpret_cast<EdgeWString*(__cdecl*)(EdgeWString*, int)>(0x49fd70)(out, strId);
}

inline void Game_DrawQuad(int x, int y, int w, int h, const void* rgba) {
    reinterpret_cast<void(__cdecl*)(int, int, int, int, const void*)>(0x488670)(x, y, w, h, rgba);
}

inline void Game_DrawTriangle(
    float x0, float y0, float x1, float y1, float x2, float y2,
    const void* rgba0, const void* rgba1, const void* rgba2
) {
    reinterpret_cast<void(__cdecl*)(
        float, float, float, float, float, float, const void*, const void*, const void*
    )>(0x488800)(x0, y0, x1, y1, x2, y2, rgba0, rgba1, rgba2);
}

inline uint32_t Game_ColorLerp(uint32_t c0, uint32_t c1, int pct) {
    return reinterpret_cast<uint32_t(__cdecl*)(uint32_t, uint32_t, int)>(0x488530)(c0, c1, pct);
}

inline void Game_SetBlend(void* renderer, int mode) {
    reinterpret_cast<void(__thiscall*)(void*, int)>(0x405de0)(renderer, mode);
}

inline void Game_SetD3DBlend(void* renderer, int srcBlend, int dstBlend) {
    reinterpret_cast<void(__thiscall*)(void*, int, int)>(0x405910)(renderer, srcBlend, dstBlend);
}

// Engine D3DXMatrixOrthoRH & D3DXMatrixPerspectiveFovRH
// Note: 0x4bb2ca / 0x4bb2d0 are thunks jmp DWORD PTR [IAT]; both are __stdcall (5 args)!
inline void Game_D3DXMatrixOrthoRH(void* pOut, float w, float h, float zn, float zf) {
    reinterpret_cast<void(__stdcall*)(void*, float, float, float, float)>(0x4bb2ca)(pOut, w, h, zn, zf);
}

inline void Game_D3DXMatrixPerspectiveFovRH(void* pOut, float fovy, float aspect, float zn, float zf) {
    reinterpret_cast<void(__stdcall*)(void*, float, float, float, float)>(0x4bb2d0)(pOut, fovy, aspect, zn, zf);
}

// True orthographic sentinel (0.01 deg -> fovy_rad = 0.000174533 rad <= kOrthoSentinelRadThreshold)
constexpr float kOrthoSentinelDeg          = 0.01f;
constexpr float kOrthoSentinelRadThreshold = 0.0005f;

// Renderer::SetTransform(int slot, int typeUnused): ecx=mat*, [esp+4]=0 __thiscall (ret 4)
inline void Game_SetProjectionTransform(const void* mat) {
    reinterpret_cast<void(__thiscall*)(const void*, int)>(0x435780)(mat, 0);
}

inline void Game_DrawRainbowRectBorder(int frame, int x, int y, int w, int h, int thickness, int alpha) {
    reinterpret_cast<void(__cdecl*)(int, int, int, int, int, int, int)>(0x495f30)(
        frame, x, y, w, h, thickness, alpha
    );
}

} // namespace edgemod
