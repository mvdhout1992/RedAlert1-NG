cbuffer ShapeUniforms : register(b0, space3)
{
    uint flags;
    uint fadeCount;
    uint pad0;
    uint pad1;
    uint4 fadeBits[16];
    uint4 ghostLookupBits[16];
    uint4 ghostTableBits[64];
};

Texture2D u_texture : register(t0, space2);
SamplerState u_sampler : register(s0, space2);
Texture2D u_dest : register(t1, space2);
SamplerState u_dest_sampler : register(s1, space2);

struct PSInput
{
    float4 v_color : COLOR0;
    float2 v_uv : TEXCOORD0;
};

struct PSOutput
{
    float4 o_color : SV_Target;
};

uint getWord(uint4 bits[16], uint index)
{
    return bits[index >> 2][index & 3];
}

uint getByte(uint4 bits[16], uint index)
{
    uint word = getWord(bits, index >> 2);
    return (word >> ((index & 3) * 8)) & 0xFF;
}

uint getTableByte(uint4 bits[64], uint index)
{
    uint word = bits[index >> 4][(index >> 2) & 3];
    return (word >> ((index & 3) * 8)) & 0xFF;
}

PSOutput main(PSInput input)
{
    PSOutput output;
    uint idx = (uint)clamp(round(u_texture.Sample(u_sampler, input.v_uv).r * 255.0), 0.0, 255.0);

    if ((flags & 1) && idx == 0) {
        discard;
    }

    if (flags & 2) {
        uint f = getByte(ghostLookupBits, idx);
        if (f != 0xFF) {
            // Shape textures are 1024x1024 and the ghost copy is in a 2048x2048 scratch target.
            uint dst = (uint)clamp(round(u_dest.Sample(u_dest_sampler, input.v_uv * 0.5).r * 255.0), 0.0, 255.0);
            idx = getTableByte(ghostTableBits, dst + f * 256);
        }
    }

    if (flags & 4) {
        for (uint i = 0; i < fadeCount; i++) {
            idx = getByte(fadeBits, idx);
        }
    }

    float v = (float)idx / 255.0;
    output.o_color = float4(v, v, v, idx != 0 ? 1.0 : 0.0) * input.v_color;
    return output;
}