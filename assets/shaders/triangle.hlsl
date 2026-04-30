cbuffer PassCB : register(b0)
{
    float4x4 viewProj;
};

cbuffer ObjectCB : register(b1)
{
    float4x4 world;
};

struct VSInput
{
    float3 position : POSITION;
    float4 color : COLOR;
};

struct PSInput
{
    float4 position : SV_Position;
    float4 color : COLOR;
};

PSInput VS_Main(VSInput input)
{
    PSInput o;

    float4 localPos = float4(input.position, 1.0f);
    float4 worldPos = mul(localPos, world);
    o.position = mul(worldPos, viewProj);
    o.color = input.color;

    return o;
}

float4 PS_Main(PSInput input) : SV_Target0
{
    return input.color;
}