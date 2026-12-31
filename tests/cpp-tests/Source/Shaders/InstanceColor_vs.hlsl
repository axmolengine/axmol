#include "base.hlsli"

struct VS_IN {
    float4 a_position : POSITION;
    float2 a_texCoord : TEXCOORD0;
    AX_INSTANCE_INPUT(TEXCOORD1);
    AX_INSTANCE_DATA_INPUT0;
};

struct VS_OUT {
    float2 v_texCoord : TEXCOORD0;
    float4 v_color : COLOR0;
    float4 position : SV_Position;
};

cbuffer vs_ub {
    float4x4 u_MVPMatrix;
};

VS_OUT main(VS_IN input) {
    VS_OUT output;
    output.position = AX_INSTANCE_TRANSFORM(input, float4(input.a_position.xyz, 1.0), u_MVPMatrix);
    output.v_texCoord = float2(input.a_texCoord.x, 1.0 - input.a_texCoord.y);
    output.v_color = AX_INSTANCE_DATA0(input);
    return output;
}
