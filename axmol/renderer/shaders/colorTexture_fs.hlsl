#include "base.hlsli"

struct PS_IN {
    float2 v_texCoord : TEXCOORD0;
};

cbuffer fs_ub {
    float4 u_color;
#ifdef USE_ALPHA_TEST
    float u_alphaCutoff;
#endif
};

Texture2D u_tex0;

float4 main(PS_IN input) : SV_Target0
{
    float4 texColor = u_tex0.Sample(LinearClamp, input.v_texCoord);
#ifdef USE_ALPHA_TEST
    if (texColor.a < u_alphaCutoff)
        discard;
    texColor.a = 1.0;
#endif
    return texColor * u_color;
}
