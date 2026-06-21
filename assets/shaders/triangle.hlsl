cbuffer PassCB : register(b0)
{
    float4x4 viewProj;
};

cbuffer ObjectCB : register(b1)
{
    float4x4 world;
};

Texture2D gBaseColorTexture : register(t0);
SamplerState gBaseColorSampler : register(s0);

struct VSInput
{
    float3 position : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD0;
};

struct PSInput
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD0;
};

PSInput VS_Main(VSInput input)
{
    PSInput o;

    float4 localPos = float4(input.position, 1.0f);
    float4 worldPos = mul(localPos, world);
    o.position = mul(worldPos, viewProj);
    o.color = input.color;
    o.uv = input.uv;

    return o;
}

float4 PS_Main(PSInput input) : SV_Target0
{
    float4 albedo = gBaseColorTexture.Sample(gBaseColorSampler, input.uv);
    
    return albedo * input.color;
}