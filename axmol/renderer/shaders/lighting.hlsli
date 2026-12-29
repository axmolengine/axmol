//------------------------------------------------------------------------------
// Specular highlight and shadow of the lit mesh shaders
//------------------------------------------------------------------------------

// Packs a depth in [0, 1) into the channels of an RGBA8 render target, which every backend can render to and sample.
float4 packDepth(float depth)
{
    float4 enc = frac(clamp(depth, 0.0, 0.999999) * float4(1.0, 255.0, 65025.0, 16581375.0));
    return enc - enc.yzww * float4(1.0 / 255.0, 1.0 / 255.0, 1.0 / 255.0, 0.0);
}

float unpackDepth(float4 rgba)
{
    return dot(rgba, float4(1.0, 1.0 / 255.0, 1.0 / 65025.0, 1.0 / 16581375.0));
}

// Blinn-Phong highlight. specular: rgb = color, a = shininess
float3 computeSpecular(float3 normal, float3 lightDirection, float3 viewDirection, float3 lightColor, float attenuation,
                       float4 specular)
{
    float3 halfway = normalize(lightDirection + viewDirection);
    float facing = step(0.0001, dot(normal, lightDirection));
    float highlight = pow(max(dot(normal, halfway), 0.0001), max(specular.a, 1.0));
    return lightColor * specular.rgb * (highlight * attenuation * facing);
}

float shadowTap(Texture2D shadowMap, float2 uv, float depth)
{
    return step(depth, unpackDepth(shadowMap.SampleLevel(PointClamp, uv, 0.0)));
}

// Returns how much light arrives, 0 = fully shadowed.
// coord: position in the shadow map, xyz in [0, 1]
// params: x = texel size, y = strength, z = depth bias, w = index of the directional light (used by the caller)
float computeShadow(Texture2D shadowMap, float3 coord, float4 params)
{
    // Fade out towards the border, the area outside of the map is lit.
    float2 border = abs(coord.xy - 0.5) * 2.0;
    float fade = saturate((1.0 - max(border.x, border.y)) * 10.0);
    float strength = params.y * fade * step(coord.z, 1.0);
    if (strength <= 0.0)
        return 1.0;

    // Average of 3x3 bilinear comparisons, computed from 4x4 texels
    float depth = coord.z - params.z;
    float2 texel = coord.xy / params.x - 0.5;
    float2 f = frac(texel);
    float2 origin = (floor(texel) - 0.5) * params.x;
    float4 wx = float4(1.0 - f.x, 1.0, 1.0, f.x);
    float4 wy = float4(1.0 - f.y, 1.0, 1.0, f.y);
    float lit = 0.0;
    for (int y = 0; y < 4; ++y)
    {
        for (int x = 0; x < 4; ++x)
            lit += wx[x] * wy[y] * shadowTap(shadowMap, origin + float2(x, y) * params.x, depth);
    }
    return lerp(1.0, lit / 9.0, strength);
}
