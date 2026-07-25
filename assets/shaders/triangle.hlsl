cbuffer PassCB : register(b0)
{
    float4x4 viewProj;
};

cbuffer ObjectCB : register(b1)
{
    float4x4 world;
};

cbuffer MaterialCB : register(b2)
{
    float4 baseColorFactor;
    float4 emissiveFactor;

    float metallicFactor;
    float roughnessFactor;
    float2 materialPadding;
};

Texture2D gMaterialTexture[4] : register(t0);
SamplerState gMaterialSampler : register(s0);

#define MATERIAL_TEX_BASE_COLOR          0
#define MATERIAL_TEX_NORMAL              1
#define MATERIAL_TEX_METALLIC_ROUGHNESS  2
#define MATERIAL_TEX_EMISSIVE            3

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
    float4 baseColorTex = gMaterialTexture[MATERIAL_TEX_BASE_COLOR].Sample(gMaterialSampler, input.uv);

    float3 emissiveTex = gMaterialTexture[MATERIAL_TEX_EMISSIVE].Sample(gMaterialSampler, input.uv).rgb;
    
    float4 baseColor = baseColorTex * baseColorFactor;
    float3 emissive = emissiveTex * emissiveFactor.rgb;

    //return float4(emissiveFactor.rgb, 1.0f);
    return float4(baseColor.rgb * input.color.rgb + emissive, baseColor.a * input.color.a);
}