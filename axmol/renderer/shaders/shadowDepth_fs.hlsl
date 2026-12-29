#include "base.hlsli"
#include "lighting.hlsli"

struct PS_IN {
    float v_depth : TEXCOORD0;
};

float4 main(PS_IN input) : SV_Target0
{
    return packDepth(input.v_depth);
}
