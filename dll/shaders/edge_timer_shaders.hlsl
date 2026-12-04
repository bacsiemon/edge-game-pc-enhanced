// 3D Edge Timer HLSL Shaders (Shader Model 3.0) for Direct3D 9
// Single-quad-per-glyph 4x4 Rotated-Grid Supersampling (RGSS) anti-aliasing

row_major float4x4 g_VP : register(c0);

sampler2D sGlyph : register(s0);

struct VS_IN {
    float3 pos    : POSITION0;
    float4 color  : COLOR0;
    float2 localP : TEXCOORD0;
    float3 glyph  : TEXCOORD1; // x = atlasX, y = glyphW, z = glyphH
};

struct VS_OUT {
    float4 pos    : POSITION0;
    float4 color  : COLOR0;
    float2 localP : TEXCOORD0;
    float3 glyph  : TEXCOORD1;
};

VS_OUT VS_EdgeTimer3D(VS_IN v) {
    VS_OUT o;
    o.pos    = mul(float4(v.pos, 1.0f), g_VP);
    o.color  = v.color;
    o.localP = v.localP;
    o.glyph  = v.glyph;
    return o;
}

float4 PS_EdgeTimer3D(
    float4 color  : COLOR0,
    float2 localP : TEXCOORD0,
    float3 glyph  : TEXCOORD1
) : COLOR0 {
    // Compute derivatives unconditionally before any clip/branch so 2x2 quad gradients are valid.
    float2 du = ddx(localP);
    float2 dv = ddy(localP);

    float atlasX = glyph.x;
    float gw     = glyph.y;
    float gh     = glyph.z;

    float cov = 0.0f;
    [unroll]
    for (int j = 0; j < 4; ++j) {
        [unroll]
        for (int i = 0; i < 4; ++i) {
            float ox = ((float)i + 0.5f) * 0.25f - 0.5f + ((float)j - 1.5f) * 0.0625f;
            float oy = ((float)j + 0.5f) * 0.25f - 0.5f - ((float)i - 1.5f) * 0.0625f;
            float2 p = localP + du * ox + dv * oy;
            float inside = step(0.0f, p.x) * step(0.0f, p.y)
                         * (1.0f - step(gw, p.x)) * (1.0f - step(gh, p.y));
            float2 texUv = float2(
                (atlasX + floor(clamp(p.x, 0.0f, gw - 0.001f)) + 0.5f) * (1.0f / 64.0f),
                (floor(clamp(p.y, 0.0f, gh - 0.001f)) + 0.5f) * (1.0f / 8.0f)
            );
            cov += inside * tex2Dlod(sGlyph, float4(texUv, 0.0f, 0.0f)).a;
        }
    }
    cov *= (1.0f / 16.0f);
    clip(cov - 1e-4f);
    return float4(color.rgb, color.a * cov);
}
