// Motion Blur HLSL Shaders (Shader Model 3.0) for Direct3D 9

// Vertex Shader Constants
row_major float4x4 g_currWVP  : register(c0);
row_major float4x4 g_prevWVP  : register(c4);
float4             g_currWV_Z : register(c8);
float4             g_prevWV_Z : register(c9);

// Pixel Shader Constants - Velocity
float4 g_velParams : register(c0); // x = velScale, y = maxRadiusPx, z = 0, w = 0
float4 g_texelSize : register(c1); // x = 1/W, y = 1/H, z = W, w = H

// Pixel Shader Constants - TileMax / NeighborMax
float4 g_tileStep : register(c0); // xy = stepUV, zw = startOffsetUV (or neighbor texelSize.xy)
float4 g_tileInfo : register(c1); // x = tileSize (loop tap count)

// Pixel Shader Constants - Gather
float4 g_gatherParams : register(c0); // x = 1/W, y = 1/H, z = W, w = H
float4 g_gatherCfg    : register(c1); // x = softZExtent, y = minVelPx, z = frameSeed, w = 0
float4 g_nmUvScale    : register(c2); // xy = (physW/(tileW*tileSize), physH/(tileH*tileSize)), zw = 0

sampler2D s0 : register(s0);
sampler2D s1 : register(s1);
sampler2D s2 : register(s2);

struct VS_VEL_IN {
    float3 pos : POSITION0;
};

struct VS_VEL_OUT {
    float4 outPos   : POSITION0;
    float4 currClip : TEXCOORD0;
    float4 prevClip : TEXCOORD1;
    float2 linDepth : TEXCOORD2; // x = currLinDepth, y = prevLinDepth
};

VS_VEL_OUT VS_Velocity(VS_VEL_IN v) {
    VS_VEL_OUT o;
    float4 p = float4(v.pos, 1.0f);
    o.outPos     = mul(p, g_currWVP);
    o.currClip   = o.outPos;
    o.prevClip   = mul(p, g_prevWVP);
    o.linDepth.x = -dot(p, g_currWV_Z) * 0.001f;
    o.linDepth.y = -dot(p, g_prevWV_Z) * 0.001f;
    return o;
}

float SafeLen2(float2 v) {
    return sqrt(dot(v, v) + 1e-12f);
}

float4 PS_Velocity(
    float4 currClip : TEXCOORD0,
    float4 prevClip : TEXCOORD1,
    float2 linDepth : TEXCOORD2
) : COLOR0 {
    float2 velUv = float2(0.0f, 0.0f);
    float  velZ  = 0.0f;
    if (currClip.w > 1e-4f && prevClip.w > 1e-4f) {
        float2 currNdc = currClip.xy / currClip.w;
        float2 prevNdc = prevClip.xy / prevClip.w;
        velUv = float2((currNdc.x - prevNdc.x) * 0.5f, -(currNdc.y - prevNdc.y) * 0.5f);
        // Reject single-frame teleports
        if (dot(velUv, velUv) > 0.1225f) {
            velUv = float2(0.0f, 0.0f);
            velZ  = 0.0f;
        } else {
            velUv *= g_velParams.x;
            velZ   = (linDepth.x - linDepth.y) * g_velParams.x;
            float2 velPx = velUv * g_texelSize.zw;
            float lenPx = SafeLen2(velPx);
            if (lenPx > g_velParams.y && lenPx > 1e-5f) {
                float clampScale = g_velParams.y / lenPx;
                velPx *= clampScale;
                velUv  = velPx * g_texelSize.xy;
                velZ  *= clampScale;
            }
        }
    }
    // Positive currLinDepth (>= 0.001f) distinguishes geometry from cleared sky (0.0f); alpha stores depth velocity.
    return float4(velUv.x, velUv.y, max(linDepth.x, 0.001f), velZ);
}

float4 PS_TileMax1D(float2 uv : TEXCOORD0) : COLOR0 {
    float2 bestVel = float2(0.0f, 0.0f);
    float  bestMag = -1.0f;
    float2 baseUv  = uv + g_tileStep.zw;
    int    count   = (int)g_tileInfo.x;
    [loop]
    for (int i = 0; i < count; ++i) {
        float2 v = tex2Dlod(s0, float4(baseUv + g_tileStep.xy * (float)i, 0.0f, 0.0f)).xy;
        float m = dot(v, v);
        if (m > bestMag) {
            bestMag = m;
            bestVel = v;
        }
    }
    return float4(bestVel.x, bestVel.y, 0.0f, 1.0f);
}

float4 PS_NeighborMax(float2 uv : TEXCOORD0) : COLOR0 {
    float2 bestVel = float2(0.0f, 0.0f);
    float  bestMag = -1.0f;
    [unroll]
    for (int dy = -1; dy <= 1; ++dy) {
        [unroll]
        for (int dx = -1; dx <= 1; ++dx) {
            float2 v = tex2D(s0, uv + float2((float)dx, (float)dy) * g_tileStep.xy).xy;
            float m = dot(v, v);
            if (m > bestMag) {
                bestMag = m;
                bestVel = v;
            }
        }
    }
    return float4(bestVel.x, bestVel.y, 0.0f, 1.0f);
}

float ConeWeight(float distPx, float velLenPx) {
    return saturate(1.0f - distPx / max(velLenPx, 1e-4f));
}

float CylinderWeight(float distPx, float velLenPx) {
    float ramp = saturate((1.05f * velLenPx - distPx) / max(0.1f * velLenPx, 1e-4f));
    return ramp * saturate(velLenPx * 100.0f);
}

float GatherTapWeight(
    float2 offset,
    float2 dir,
    float  distPx,
    float  cDepth,
    float2 cVel,
    float  cVelLenPx,
    float  cVelLenUv,
    float4 sVD,
    float  invSoftZ,
    bool   fgOnly
) {
    bool   sValid    = (sVD.z > 1e-4f);
    float  sDepth    = sValid ? sVD.z : 1000.0f;
    float2 sVel      = sValid ? sVD.xy : float2(0.0f, 0.0f);
    float  sVelZ     = sValid ? sVD.w : 0.0f;
    float2 sVelPx    = sVel * g_gatherParams.zw;
    float  sVelLenPx = sValid ? SafeLen2(sVelPx) : 0.0f;

    // Extrapolate sample s's linear depth to the time tau when its 3D trajectory crosses center uv
    float sVelSq    = dot(sVel, sVel);
    float tau       = (sVelSq > 1e-10f) ? clamp(dot(-offset, sVel) / sVelSq, -1.5f, 1.5f) : 0.0f;
    float sDepthAtC = sDepth + sVelZ * tau;

    // Strictly foreground test past FP16 depth quantization guard (2.5 world units)
    float depthDiff = cDepth - sDepthAtC;
    float f = saturate((depthDiff - 0.0025f) * invSoftZ);

    // Directional alignment in pixel space prevents hijacked tiles from smearing perpendicular to real motion
    float sAlign = (sVelLenPx > 0.5f) ? saturate(abs(dot(sVelPx, dir)) / sVelLenPx) : 0.0f;
    float sCone  = f * ConeWeight(distPx, sVelLenPx) * (sAlign * sAlign);

    if (fgOnly) {
        return sCone;
    }

    float  b      = 1.0f - f;
    float2 cVelPx = cVel * g_gatherParams.zw;
    float  cAlign = (cVelLenPx > 0.5f) ? saturate(abs(dot(cVelPx, dir)) / cVelLenPx) : 0.0f;
    float  cCone  = b * ConeWeight(distPx, cVelLenPx) * (cAlign * cAlign);

    float velAlign = (cVelLenPx > 0.5f && sVelLenPx > 0.5f)
        ? saturate(dot(cVel, sVel) / (cVelLenUv * SafeLen2(sVel)))
        : 0.0f;
    float sameDepth = saturate(1.0f - abs(depthDiff) * (0.5f * invSoftZ));

    return sCone
         + cCone
         + velAlign * sameDepth * (cAlign * sAlign) * CylinderWeight(distPx, sVelLenPx) * CylinderWeight(distPx, cVelLenPx) * 2.0f;
}

float4 PS_Gather(float2 uv : TEXCOORD0, float2 vpos : VPOS) : COLOR0 {
    float4 cColor = tex2D(s0, uv);
    float2 vn     = tex2D(s2, uv * g_nmUvScale.xy).xy;
    float2 vnPx   = vn * g_gatherParams.zw;
    float  vnLenPx = SafeLen2(vnPx);
    [branch]
    if (vnLenPx < g_gatherCfg.y) {
        return float4(cColor.rgb, 1.0f);
    }

    float4 cVD       = tex2Dlod(s1, float4(uv, 0.0f, 0.0f));
    bool   cValid    = (cVD.z > 1e-4f);
    float  cDepth    = cValid ? cVD.z : 1000.0f;
    float2 cVel      = cValid ? cVD.xy : float2(0.0f, 0.0f);
    float2 cVelPx    = cVel * g_gatherParams.zw;
    float  cVelLenPx = cValid ? SafeLen2(cVelPx) : 0.0f;
    float  cVelLenUv = SafeLen2(cVel);
    float  invSoftZ  = 1.0f / max(g_gatherCfg.x, 1e-4f);

    float2 vnDir      = vnPx / max(vnLenPx, 1e-4f);
    float2 cVelDir    = cVelPx / max(cVelLenPx, 1e-4f);
    bool   useCenter  = (cVelLenPx >= 0.5f);
    float  dirCos     = useCenter ? abs(dot(cVelDir, vnDir)) : 1.0f;
    bool   useDualDir = useCenter && (dirCos < 0.92f || vnLenPx > cVelLenPx * 1.15f);

    float jitter = frac(52.9829189f * frac(dot(vpos + g_gatherCfg.z, float2(0.06711056f, 0.00583715f)))) - 0.5f;

    float  w0 = 1.0f / max(cVelLenPx, 0.5f);
    float3 sumColor = cColor.rgb * w0;
    float  sumWeight = w0;

    // Dual-direction gather:
    // - When aligned with neighborMax: 5 pairs along pixel's own cVel (or vn if static).
    // - When neighborMax differs in direction/speed (e.g. Turbo rolling cube corners over scrolling floor):
    //   3 pairs along cVel (scaled 5/3) + 2 foreground-only pairs along vn (scaled 5/2), eliminating tile seams.
    [loop]
    for (int k = 0; k < 5; ++k) {
        bool   fgPass    = useDualDir && (k >= 3);
        float  idx       = fgPass ? (float)(k - 3) : (float)k;
        float  denom     = useDualDir ? (fgPass ? 2.0f : 3.0f) : 5.0f;
        float  tapScale  = 5.0f / denom;
        float2 walkVel   = (!useCenter || fgPass) ? vn : cVel;
        float2 walkDir   = (!useCenter || fgPass) ? vnDir : cVelDir;
        float  walkLenPx = (!useCenter || fgPass) ? vnLenPx : cVelLenPx;

        float tPos = (idx + 0.5f + jitter) / denom;
        float tNeg = (idx + 0.5f - jitter) / denom;

        // Positive half
        {
            float2 offset = walkVel * tPos;
            float2 sUv    = uv + offset;
            float3 sCol   = tex2Dlod(s0, float4(sUv, 0.0f, 0.0f)).rgb;
            float4 sVD    = tex2Dlod(s1, float4(sUv, 0.0f, 0.0f));
            float  w      = GatherTapWeight(offset, walkDir, abs(tPos) * walkLenPx, cDepth, cVel, cVelLenPx, cVelLenUv, sVD, invSoftZ, fgPass) * tapScale;
            sumColor  += sCol * w;
            sumWeight += w;
        }

        // Negative half
        {
            float2 offset = -walkVel * tNeg;
            float2 sUv    = uv + offset;
            float3 sCol   = tex2Dlod(s0, float4(sUv, 0.0f, 0.0f)).rgb;
            float4 sVD    = tex2Dlod(s1, float4(sUv, 0.0f, 0.0f));
            float  w      = GatherTapWeight(offset, walkDir, abs(tNeg) * walkLenPx, cDepth, cVel, cVelLenPx, cVelLenUv, sVD, invSoftZ, fgPass) * tapScale;
            sumColor  += sCol * w;
            sumWeight += w;
        }
    }

    return float4(sumColor / max(sumWeight, 1e-5f), 1.0f);
}
