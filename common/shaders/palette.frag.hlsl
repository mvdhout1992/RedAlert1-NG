cbuffer PaletteUniforms : register(b0, space3)
{
    float4 palette[256];
};

Texture2D u_texture : register(t0, space2);
SamplerState u_sampler : register(s0, space2);

struct PSInput
{
    float4 v_color : COLOR0;
    float2 v_uv : TEXCOORD0;
};

struct PSOutput
{
    float4 o_color : SV_Target;
};

PSOutput main(PSInput input)
{
    PSOutput output;
    float r = u_texture.Sample(u_sampler, input.v_uv).r;
    uint idx = (uint)clamp(round(r * 255.0), 0.0, 255.0);
    output.o_color = palette[idx] * input.v_color;
    return output;
}
