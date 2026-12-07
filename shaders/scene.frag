#version 330 core

in vec3 vFragPos;
in vec3 vNormal;
in vec2 vUV;

out vec4 FragColor;

uniform sampler2D uTex;

uniform vec3  uViewPos;
uniform vec3  uFogColor;      // 雾颜色
uniform float uFogDensity;    // 雾浓度（指数平方雾）
uniform float uAmbient;       // 环境光下限，避免死黑

uniform int   uLightCount;    // 实际参与计算的点光源数（<= 8）
uniform vec3  uLightPos[8];   // 与荧光灯板一一对应
uniform vec3  uLightColor[8]; // 颜色 * 亮度（闪烁就改这里）

uniform int   uUnlit;         // 0 = 受光照；1 = 纯色不受光；2 = 剪影（alpha test）
uniform int   uEmissive;      // 1 = 自发光（灯板）
uniform vec3  uBaseColor;     // uUnlit 时使用的纯色

void main()
{
    if (uUnlit == 2)
    {
        // 黑影：用剪影贴图的 alpha 做 alpha test，再按雾衰减
        vec4 texel = texture(uTex, vUV);
        if (texel.a < 0.5) discard;
        float d2 = length(vFragPos - uViewPos);
        float f2 = exp(-pow(uFogDensity * d2, 2.0));
        FragColor = vec4(mix(uFogColor, texel.rgb, clamp(f2, 0.0, 1.0)), 1.0);
        return;
    }

    vec3 base = (uUnlit == 1) ? uBaseColor : texture(uTex, vUV).rgb;
    vec3 color;

    if (uUnlit == 1 || uEmissive == 1)
    {
        color = base;
    }
    else
    {
        vec3 N = normalize(vNormal);
        vec3 sum = vec3(0.0);
        for (int i = 0; i < 8; ++i)
        {
            if (i >= uLightCount) break;
            vec3  L    = uLightPos[i] - vFragPos;
            float d    = length(L);
            vec3  Ldir = L / max(d, 1e-4);
            // 距离衰减（常数/一次/二次项）
            float att  = 1.0 / (1.0 + 0.22 * d + 0.20 * d * d);
            float ndl  = abs(dot(N, Ldir));   // 双面受光：墙的两面都亮
            sum += uLightColor[i] * att * (0.18 + 0.82 * ndl);
        }
        // 朝下的面（天花板）给一点额外环境补光，否则只剩纯黑
        float amb = uAmbient * (1.0 + 0.8 * max(0.0, -N.y));
        color = base * (amb + sum);
    }

    // 指数平方雾：远处的走廊溶进黑暗
    float dist = length(vFragPos - uViewPos);
    float f    = exp(-pow(uFogDensity * dist, 2.0));
    color = mix(uFogColor, color, clamp(f, 0.0, 1.0));

    FragColor = vec4(color, 1.0);
}
