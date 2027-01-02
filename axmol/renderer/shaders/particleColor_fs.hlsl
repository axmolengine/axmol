struct PS_IN {
    float2 v_texCoord : TEXCOORD0; // unused, but the inputs have to match the outputs of particle_vs
    float4 v_color : COLOR0;
};

cbuffer fs_ub {
    float4 u_color;
};

float4 main(PS_IN input) : SV_Target0
{
    return input.v_color * u_color;
}
