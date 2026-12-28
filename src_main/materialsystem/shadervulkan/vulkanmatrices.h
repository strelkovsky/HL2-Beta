#pragma once

#include <DirectXMath.h>
#include <array>
#include <vector>

// Operate on row vectors, matching the engine's float[16] matrix API.
// The VMatrix overloads already transpose in CMaterialSystem.
class VulkanMatrices
{
    using Matrix = DirectX::XMFLOAT4X4;
    std::array<std::vector<Matrix>, NUM_MATRIX_MODES> stacks;
    MaterialMatrixMode_t mode = MATERIAL_MODEL;

    DirectX::XMMATRIX Get(MaterialMatrixMode_t index) const
    {
        return DirectX::XMLoadFloat4x4(&stacks[index].back());
    }

public:
    VulkanMatrices() { Reset(); }

    void Reset()
    {
        Matrix identity;
        DirectX::XMStoreFloat4x4(&identity, DirectX::XMMatrixIdentity());
        for (auto &stack : stacks) stack.assign(1, identity);
        mode = MATERIAL_MODEL;
    }

    void Select(MaterialMatrixMode_t index)
    {
        if (unsigned(index) < NUM_MATRIX_MODES) mode = index;
    }

    void Push() { stacks[mode].push_back(stacks[mode].back()); }

    void Pop()
    {
        if (stacks[mode].size() > 1) stacks[mode].pop_back();
    }

    void Load(DirectX::FXMMATRIX value)
    {
        DirectX::XMStoreFloat4x4(&stacks[mode].back(), value);
    }

    void Multiply(DirectX::FXMMATRIX value, bool local = true)
    {
        Load(local ? value * Get(mode) : Get(mode) * value);
    }

    static DirectX::XMMATRIX FromArray(const float *data)
    {
        Matrix matrix;
        memcpy(&matrix, data, sizeof(matrix));
        return DirectX::XMLoadFloat4x4(&matrix);
    }

    void Copy(MaterialMatrixMode_t index, float *data) const
    {
        if (unsigned(index) < NUM_MATRIX_MODES)
            memcpy(data, &stacks[index].back(), sizeof(Matrix));
    }

    DirectX::XMMATRIX CameraToWorld() const
    {
        DirectX::XMVECTOR det;
        auto inverse = DirectX::XMMatrixInverse(&det, Get(MATERIAL_VIEW));
        return DirectX::XMVectorGetX(det) == 0 ? DirectX::XMMatrixIdentity() : inverse;
    }

    void Update(VulkanFrame &frame) const
    {
        static_assert(std::tuple_size<decltype(frame.bones)>::value == NUM_MODEL_TRANSFORMS);
        auto &state = frame.state;
        if (mode >= MATERIAL_MODEL && mode < MATERIAL_MODEL_MAX)
            Copy(mode, frame.bones[mode - MATERIAL_MODEL].data());
        if (mode > MATERIAL_MODEL) return;
        const auto projection = Get(MATERIAL_PROJECTION);
        Matrix result;
        state.projectionX = stacks[MATERIAL_PROJECTION].back()._11;
        state.projectionY = stacks[MATERIAL_PROJECTION].back()._22;
        frame.projectionZ = stacks[MATERIAL_PROJECTION].back()._33;
        frame.projectionW = stacks[MATERIAL_PROJECTION].back()._43;
        const auto vp = Get(MATERIAL_VIEW) * projection;
        DirectX::XMStoreFloat4x4(&result, vp);
        memcpy(frame.viewProjection.data(), &result, sizeof(result));
        DirectX::XMStoreFloat4x4(&result, Get(MATERIAL_MODEL) * vp);
        Copy(MATERIAL_MODEL, state.surface.model.data());
        DirectX::XMFLOAT4 eye;
        DirectX::XMStoreFloat4(&eye, CameraToWorld().r[3]);
        memcpy(state.surface.eye.data(), &eye, sizeof(eye));
        memcpy(state.constants.mvp.data(), &result, sizeof(result));
        state.perspective = stacks[MATERIAL_PROJECTION].back()._34 != 0;
    }
};
