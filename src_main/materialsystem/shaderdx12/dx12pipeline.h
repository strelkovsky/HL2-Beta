#pragma once

#include "vertexCode.h"
#include "pixelCode.h"
#include "shadowCode.h"
#include "copyVS.h"
#include "copyPS.h"
#include "clearPS.h"

// SPIRV-Cross preserves the shared shaders' binding numbers. Raw buffers
// use root addresses. Separate sampler tables avoid the 2048 sampler limit
// on scenes with thousands of distinct texture combinations.
enum Root : UINT { Transform, Surface, Bones, Lights, Shadows, Textures, Samplers };
constexpr UINT ViewCount = SlotCount + 2;
constexpr DXGI_FORMAT ColorFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr DXGI_FORMAT DepthFormat = DXGI_FORMAT_D32_FLOAT;

ComPtr<ID3D12RootSignature> CreateRoot(ID3D12Device *device)
{
    D3D12_ROOT_PARAMETER params[Samplers + SlotCount]{};
    params[Transform].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[Transform].Constants = {0, 0, sizeof(VulkanConstants) / 4};
    // The solid clear pixel shader also consumes the first four values of b0.
    const UINT registers[] = {7, 8, 10, 12};
    for (UINT i = 0; i < std::size(registers); ++i)
    {
        auto &p = params[Surface + i];
        p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        p.Descriptor.ShaderRegister = registers[i];
    }
    const D3D12_DESCRIPTOR_RANGE views[] = {
        {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, SlotCount, 0, 0, 0},
        {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 9, 0, SlotCount},
        {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 11, 0, SlotCount + 1}
    };
    params[Textures].DescriptorTable = {UINT(std::size(views)), views};
    params[Textures].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_DESCRIPTOR_RANGE ranges[SlotCount]{};
    for (UINT i = 0; i < SlotCount; ++i)
    {
        ranges[i] = {D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 1, i, 0, 0};
        params[Samplers + i].DescriptorTable = {1, &ranges[i]};
        params[Samplers + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    D3D12_STATIC_SAMPLER_DESC fixed[2]{};
    for (UINT i = 0; i < 2; ++i)
    {
        auto &s = fixed[i];
        s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        s.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        s.ShaderRegister = 9 + 2 * i;
        s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    }
    D3D12_ROOT_SIGNATURE_DESC desc{UINT(std::size(params)), params, 2, fixed,
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    ComPtr<ID3DBlob> blob, error;
    HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error);
    if (FAILED(hr) && error) throw std::runtime_error(static_cast<const char *>(error->GetBufferPointer()));
    Check(hr, "SerializeRootSignature");
    ComPtr<ID3D12RootSignature> root;
    Check(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
        IID_PPV_ARGS(&root)), "CreateRootSignature");
    return root;
}

enum class Pass { Mesh, Shadow, Copy, Clear };

struct PipelineCache
{
    using Key = std::tuple<Pass, VulkanPrimitive, VulkanDepth, VulkanBlend, D3D12_CULL_MODE, float>;
    std::map<Key, ComPtr<ID3D12PipelineState>> states;
    ComPtr<ID3D12RootSignature> root;
    explicit PipelineCache(ID3D12Device *device) : root(CreateRoot(device)) {}

    ID3D12PipelineState *Get(ID3D12Device *device, Pass pass, VulkanPrimitive primitive,
        const VulkanDrawState &s)
    {
        const bool mesh = pass == Pass::Mesh, copy = pass == Pass::Copy;
        const bool fullscreen = copy || pass == Pass::Clear;
        const auto depth = mesh ? s.depth : fullscreen ? VulkanDepth::Disabled : VulkanDepth::LessEqual;
        const auto blend = mesh ? s.blend : VulkanBlend::Opaque;
        const auto cull = mesh && s.cullModel ? (s.reverseCull ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_BACK)
                                             : D3D12_CULL_MODE_NONE;
        const float slope = mesh ? s.surface.raster[1] : 0;
        auto &pso = states[{pass, primitive, depth, blend, cull, slope}];
        if (pso) return pso.Get();

        static const D3D12_INPUT_ELEMENT_DESC layout[] = {
#define ATTR(i, field, fmt) {"TEXCOORD", i, DXGI_FORMAT_##fmt, 0, offsetof(VulkanVertex, field), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
            ATTR(0, position, R32G32B32_FLOAT), ATTR(1, bgra, R8G8B8A8_UNORM),
            ATTR(2, uv, R32G32_FLOAT), ATTR(3, lightUV, R32G32_FLOAT),
            ATTR(4, normal, R32G32B32_FLOAT), ATTR(5, tangent, R32G32B32A32_FLOAT),
            ATTR(6, bitangent, R32G32B32_FLOAT), ATTR(7, lightStep, R32_FLOAT),
            ATTR(8, weights, R32G32_FLOAT), ATTR(9, bones, R8G8B8A8_UINT)
#undef ATTR
        };
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature = root.Get();
        if (!fullscreen) p.InputLayout = {layout, UINT(std::size(layout))};
        p.VS = {vertexCode, sizeof(vertexCode)};
        p.PS = {pixelCode, sizeof(pixelCode)};
        if (fullscreen)
        {
            p.VS = {copyVS, sizeof(copyVS)};
            p.PS = {copyPS, sizeof(copyPS)};
        }
        if (pass == Pass::Clear) p.PS = {clearPS, sizeof(clearPS)};
        if (pass == Pass::Shadow) p.PS = {shadowCode, sizeof(shadowCode)};
        p.PrimitiveTopologyType = primitive == VulkanPrimitive::Points ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT :
            primitive == VulkanPrimitive::Lines ? D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE : D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        p.SampleMask = UINT_MAX;
        p.SampleDesc.Count = 1;
        p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        p.RasterizerState.CullMode = cull;
        p.RasterizerState.DepthClipEnable = TRUE;
        p.RasterizerState.SlopeScaledDepthBias = slope;
        auto &z = p.DepthStencilState;
        z.DepthEnable = depth != VulkanDepth::Disabled;
        z.DepthWriteMask = depth == VulkanDepth::LessEqual && blend == VulkanBlend::Opaque ?
            D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        z.DepthFunc = depth == VulkanDepth::Equal ? D3D12_COMPARISON_FUNC_EQUAL : D3D12_COMPARISON_FUNC_LESS_EQUAL;
        if (!copy) p.DSVFormat = DepthFormat;
        if (pass != Pass::Shadow)
        {
            p.NumRenderTargets = 1;
            p.RTVFormats[0] = ColorFormat;
        }
        auto &rt = p.BlendState.RenderTarget[0];
        rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        rt.BlendEnable = blend != VulkanBlend::Opaque;
        rt.BlendOp = rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rt.SrcBlend = blend == VulkanBlend::Premultiplied ? D3D12_BLEND_ONE : D3D12_BLEND_SRC_ALPHA;
        rt.DestBlend = blend == VulkanBlend::Additive ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        if (blend == VulkanBlend::Modulate2x)
        {
            rt.SrcBlend = D3D12_BLEND_DEST_COLOR;
            rt.DestBlend = D3D12_BLEND_SRC_COLOR;
            rt.SrcBlendAlpha = D3D12_BLEND_ZERO;
            rt.DestBlendAlpha = D3D12_BLEND_ONE;
        }
        Check(device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&pso)), "CreateGraphicsPipelineState");
        return pso.Get();
    }
};
