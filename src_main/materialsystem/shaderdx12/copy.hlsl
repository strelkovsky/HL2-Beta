// Source CopyRenderTargetToTexture stretches the full view without filtering.
cbuffer ClearColor : register(b0) { float4 color; };

float4 ClearPS() : SV_Target
{
    return color;
}

Texture2D source : register(t0);
SamplerState nearestClamp : register(s9);

float4 VS(uint id : SV_VertexID, out float2 uv : TEXCOORD0) : SV_Position
{
    uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}

float4 PS(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    return source.SampleLevel(nearestClamp, uv, 0);
}
