#pragma once

#include <cstring>
#include <d3d9.h>

namespace edgemod {

inline void TransformPoint(const D3DMATRIX& m, float x, float y, float z, float out[3]) {
    out[0] = x * m._11 + y * m._21 + z * m._31 + m._41;
    out[1] = x * m._12 + y * m._22 + z * m._32 + m._42;
    out[2] = x * m._13 + y * m._23 + z * m._33 + m._43;
}

inline void TransformDir(const D3DMATRIX& m, float x, float y, float z, float out[3]) {
    out[0] = x * m._11 + y * m._21 + z * m._31;
    out[1] = x * m._12 + y * m._22 + z * m._32;
    out[2] = x * m._13 + y * m._23 + z * m._33;
}

inline float Dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline void GetCameraEyeFromDevice(IDirect3DDevice9* dev, float outEye[3]) {
    D3DMATRIX v{};
    if (SUCCEEDED(dev->GetTransform(D3DTS_VIEW, &v))) {
        outEye[0] = -(v._41 * v._11 + v._42 * v._12 + v._43 * v._13);
        outEye[1] = -(v._41 * v._21 + v._42 * v._22 + v._43 * v._23);
        outEye[2] = -(v._41 * v._31 + v._42 * v._32 + v._43 * v._33);
    } else {
        outEye[0] = 1000.0f;
        outEye[1] = 1000.0f;
        outEye[2] = 1000.0f;
    }
}

// 24 proper cube rotation matrices SO(3)_cube (det = +1) for wrap-free 90-degree alignment
struct CubeSymTable {
    float m[24][3][3]{};
    CubeSymTable() {
        static constexpr float kAxes[6][3] = {
            { 1.f, 0.f, 0.f}, {-1.f, 0.f, 0.f},
            { 0.f, 1.f, 0.f}, { 0.f,-1.f, 0.f},
            { 0.f, 0.f, 1.f}, { 0.f, 0.f,-1.f},
        };
        int idx = 0;
        for (int a = 0; a < 6; ++a) {
            for (int b = 0; b < 6; ++b) {
                if ((a / 2) == (b / 2)) continue;
                const float* r0 = kAxes[a];
                const float* r1 = kAxes[b];
                float r2[3] = {
                    r0[1] * r1[2] - r0[2] * r1[1],
                    r0[2] * r1[0] - r0[0] * r1[2],
                    r0[0] * r1[1] - r0[1] * r1[0],
                };
                for (int c = 0; c < 3; ++c) {
                    m[idx][0][c] = r0[c];
                    m[idx][1][c] = r1[c];
                    m[idx][2][c] = r2[c];
                }
                ++idx;
            }
        }
    }
};

inline const CubeSymTable& GetCubeSymTable() {
    static const CubeSymTable tbl;
    return tbl;
}

} // namespace edgemod
