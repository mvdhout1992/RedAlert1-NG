cbuffer CopyUniforms : register(b0, space3)
{
    uint flags;
    uint pad0;
    uint pad1;
    uint pad2;
    uint4 remapBits[16];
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

uint getByte(uint4 bits[16], uint index)
{
    uint word = bits[index >> 4][(index >> 2) & 3];
    return (word >> ((index & 3) * 8)) & 0xFF;
}

PSOutput main(PSInput input)
{
    PSOutput output;
    uint src = (uint)clamp(round(u_texture.Sample(u_sampler, input.v_uv).r * 255.0), 0.0, 255.0);

    if ((flags & 1) && src == 0) {
        discard;
    }

    uint idx = src;
    if (flags & 2) {
        idx = getByte(remapBits, src);
        if ((flags & 4) && idx == 0) {
            discard;
        }
    }

    float v = (float)idx / 255.0;
    output.o_color = float4(v, v, v, idx != 0 ? 1.0 : 0.0) * input.v_color;
    return output;
}