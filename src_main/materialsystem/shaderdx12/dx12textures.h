#pragma once

struct Resource
{
    ComPtr<ID3D12Resource> object;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;

    void Transition(ID3D12GraphicsCommandList *cmd, D3D12_RESOURCE_STATES next)
    {
        if (state == next) return;
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {object.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, state, next};
        cmd->ResourceBarrier(1, &b);
        state = next;
    }

    void Allocate(ID3D12Device *device, const D3D12_RESOURCE_DESC &desc,
        D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES initial, const D3D12_CLEAR_VALUE *clear = nullptr)
    {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = type;
        heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        Check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, initial,
            clear, IID_PPV_ARGS(object.ReleaseAndGetAddressOf())), "CreateCommittedResource");
        state = initial;
    }

    void Buffer(ID3D12Device *device, UINT64 bytes, bool readback = false)
    {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = bytes;
        d.Height = d.DepthOrArraySize = d.MipLevels = d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        Allocate(device, d, readback ? D3D12_HEAP_TYPE_READBACK : D3D12_HEAP_TYPE_UPLOAD,
            readback ? D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_GENERIC_READ);
    }
};

struct Descriptors
{
    ComPtr<ID3D12DescriptorHeap> heap;
    UINT stride = 0, capacity = 0;
    void Reserve(ID3D12Device *device, D3D12_DESCRIPTOR_HEAP_TYPE type, UINT count)
    {
        if (count <= capacity) return;
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = type;
        desc.NumDescriptors = count;
        if (type == D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV || type == D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER)
            desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        Check(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(heap.ReleaseAndGetAddressOf())), "CreateDescriptorHeap");
        stride = device->GetDescriptorHandleIncrementSize(type);
        capacity = count;
    }
    D3D12_CPU_DESCRIPTOR_HANDLE CPU(UINT index) const
    {
        return {heap->GetCPUDescriptorHandleForHeapStart().ptr + index * stride};
    }
    D3D12_GPU_DESCRIPTOR_HANDLE GPU(UINT index) const
    {
        return {heap->GetGPUDescriptorHandleForHeapStart().ptr + index * stride};
    }
};

struct Upload
{
    Resource buffer;
    size_t capacity = 0;
    uint8_t *mapped = nullptr;

    void Reserve(ID3D12Device *device, size_t bytes)
    {
        if (bytes <= capacity) return;
        // Avoid recreating a committed resource for each small increase in draw count.
        if (bytes <= SIZE_MAX - 65535) bytes = (bytes + 65535) & ~size_t(65535);
        buffer.Buffer(device, bytes);
        D3D12_RANGE empty{};
        Check(buffer.object->Map(0, &empty, reinterpret_cast<void **>(&mapped)), "Map upload buffer");
        capacity = bytes;
    }
    D3D12_GPU_VIRTUAL_ADDRESS Address() const { return buffer.object->GetGPUVirtualAddress(); }
    template<class T> void Write(ID3D12Device *device, const std::vector<T> &values)
    {
        Reserve(device, std::max<size_t>(1, values.size()) * sizeof(T));
        if (!values.empty()) memcpy(mapped, values.data(), values.size() * sizeof(T));
    }
};

D3D12_RESOURCE_DESC TextureDesc(UINT width, UINT height, DXGI_FORMAT format)
{
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = width;
    d.Height = height;
    d.Format = format;
    d.DepthOrArraySize = d.MipLevels = d.SampleDesc.Count = 1;
    return d;
}

struct Image
{
    Resource color, depth;
    DXGI_FORMAT linear = ColorFormat, srgb = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    std::weak_ptr<VulkanTexture> source;
    UINT mips = 1, layers = 1;
    uint64_t revision = 0;
    bool initialized = false;
    std::array<float, 4> fastClear{0, 0, 0, 1};

    void Target(ID3D12Device *device, UINT width, UINT height, bool depthOnly = false)
    {
        if (!depthOnly)
        {
            auto d = TextureDesc(width, height, DXGI_FORMAT_B8G8R8A8_TYPELESS);
            d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            D3D12_CLEAR_VALUE clear{};
            clear.Format = ColorFormat;
            std::copy(fastClear.begin(), fastClear.end(), clear.Color);
            color.Allocate(device, d, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_RENDER_TARGET, &clear);
        }
        auto z = TextureDesc(width, height, DXGI_FORMAT_R32_TYPELESS);
        z.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clear{};
        clear.Format = DepthFormat;
        clear.DepthStencil.Depth = 1;
        depth.Allocate(device, z, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear);
        initialized = false;
    }

    void View(ID3D12Device *device, D3D12_CPU_DESCRIPTOR_HANDLE handle, bool gamma, bool z = false) const
    {
        D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
        desc.Format = z ? DXGI_FORMAT_R32_FLOAT : gamma ? srgb : linear;
        desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (layers == 6 && !z)
        {
            desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
            desc.TextureCube.MipLevels = mips;
        }
        else
        {
            desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            desc.Texture2D.MipLevels = z ? 1 : mips;
        }
        device->CreateShaderResourceView(z ? depth.object.Get() : color.object.Get(), &desc, handle);
    }

    DXGI_FORMAT SelectFormat(const VulkanTexture &t)
    {
        using C = VulkanTexture::Compression;
        switch (t.compression)
        {
        case C::BC1:
            linear = DXGI_FORMAT_BC1_UNORM; srgb = DXGI_FORMAT_BC1_UNORM_SRGB;
            return DXGI_FORMAT_BC1_TYPELESS;
        case C::BC2:
            linear = DXGI_FORMAT_BC2_UNORM; srgb = DXGI_FORMAT_BC2_UNORM_SRGB;
            return DXGI_FORMAT_BC2_TYPELESS;
        case C::BC3:
            linear = DXGI_FORMAT_BC3_UNORM; srgb = DXGI_FORMAT_BC3_UNORM_SRGB;
            return DXGI_FORMAT_BC3_TYPELESS;
        default:
            if (t.signedChannels == 2) return linear = srgb = DXGI_FORMAT_R8G8_SNORM;
            if (t.signedChannels == 4) return linear = srgb = DXGI_FORMAT_R8G8B8A8_SNORM;
            return DXGI_FORMAT_B8G8R8A8_TYPELESS;
        }
    }
};

// All pages remain alive until the queue fence completes. Keep only the
// first page between frames to bound the Win32 address space after loading.
struct TextureUploads
{
    std::vector<Upload> pages;
    size_t offset = 0;
    void Reset()
    {
        if (pages.size() > 1) pages.resize(1);
        offset = 0;
    }

    void Update(ID3D12Device *device, ID3D12GraphicsCommandList *cmd, const VulkanTexture &t, Image &image)
    {
        if (image.initialized && image.revision == t.revision) return;
        UINT levels = 0;
        while (levels < t.levels.size() && !t.levels[levels].empty()) ++levels;
        if (!levels) throw std::runtime_error("Missing top-level texture data");
        auto desc = TextureDesc(t.width, t.height, image.SelectFormat(t));
        desc.MipLevels = UINT16(levels);
        desc.DepthOrArraySize = UINT16(t.layers);
        if (!image.color.object || image.mips != levels)
        {
            image.color.Allocate(device, desc, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST);
            image.mips = levels;
            image.layers = t.layers;
        }
        image.color.Transition(cmd, D3D12_RESOURCE_STATE_COPY_DEST);
        const UINT count = t.layers * levels;
        std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> footprints(count);
        std::vector<UINT> rows(count);
        std::vector<UINT64> sizes(count);
        UINT64 bytes;
        device->GetCopyableFootprints(&desc, 0, count, 0, footprints.data(), rows.data(), sizes.data(), &bytes);
        if (bytes > SIZE_MAX - 512) throw std::runtime_error("Invalid texture footprint");
        if (pages.empty() || offset + bytes > pages.back().capacity)
        {
            pages.emplace_back().Reserve(device, std::max<size_t>(4 << 20, size_t(bytes)));
            offset = 0;
        }
        auto &page = pages.back();
        for (UINT n = 0; n < count; ++n)
        {
            auto &fp = footprints[n];
            fp.Offset += offset;
            const auto &mip = t.levels[n % levels];
            const size_t pitch = size_t(sizes[n]);
            if (mip.size() != pitch * rows[n] * t.layers) throw std::runtime_error("Invalid VTF mip size");
            const auto *src = mip.data() + (n / levels) * pitch * rows[n];
            auto *dst = page.mapped + size_t(fp.Offset);
            for (UINT row = 0; row < rows[n]; ++row)
                memcpy(dst + row * fp.Footprint.RowPitch, src + row * pitch, pitch);
            D3D12_TEXTURE_COPY_LOCATION from{}, to{};
            from.pResource = page.buffer.object.Get();
            from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            from.PlacedFootprint = fp;
            to.pResource = image.color.object.Get();
            to.SubresourceIndex = n;
            cmd->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        }
        offset += (size_t(bytes) + 511) & ~size_t(511);
        image.color.Transition(cmd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        image.revision = t.revision;
        image.initialized = true;
    }
};

struct TextureCache
{
    using Texture = std::shared_ptr<VulkanTexture>;
    using Key = std::pair<std::array<VulkanTexture *, SlotCount>, UINT>;
    Texture white = std::make_shared<VulkanTexture>(1, 1, 1);
    Texture black = std::make_shared<VulkanTexture>(1, 1, 1, true);
    std::unordered_map<VulkanTexture *, Image> images;
    std::unordered_set<VulkanTexture *> targets, copies;
    Descriptors views, samplers;
    TextureUploads uploads;
    std::map<Key, UINT> tables;
    std::map<int, UINT> filters;
    UINT nextView = 0;
    Image shadow;
    bool useShadow = false;

    TextureCache()
    {
        white->levels[0].assign(4, 255);
        black->levels[0].assign(24, 0);
    }

    void Prepare(ID3D12Device *device, const VulkanFrame &frame)
    {
        uploads.Reset();
        tables.clear();
        targets.clear();
        copies.clear();
        nextView = 0;
        for (auto it = images.begin(); it != images.end(); )
            if (it->second.source.expired()) it = images.erase(it);
            else ++it;

        useShadow = frame.shadows.control[0] > 0 && frame.shadows.control[1] > 0;
        if (useShadow && !shadow.depth.object)
            shadow.Target(device, VulkanShadowData::Tile * VulkanShadowData::Columns,
                VulkanShadowData::Tile * VulkanShadowData::Rows, true);

        auto allocate = [&](const Texture &t) {
            auto &image = images[t.get()];
            image.source = t;
            if (!image.color.object)
            {
                if (t->shadowAtlas) image.fastClear = {1, 1, 1, 0};
                image.Target(device, t->width, t->height);
            }
        };
        // Offscreen views are submitted before the scene. The projected
        // shadow atlas can be updated one tile at a time across frames.
        std::unordered_set<VulkanTexture *> sampled;
        for (const auto &draw : frame.draws)
            if (draw.indexCount)
                for (const auto &t : draw.state.textures)
                    if (t && t->renderTarget) sampled.insert(t.get());
        for (const auto &draw : frame.draws)
        {
            const auto &t = draw.state.target;
            if (t && (t->shadowAtlas || sampled.count(t.get())) && targets.insert(t.get()).second)
                allocate(t);
        }
        if (frame.composite != SIZE_MAX)
        {
            targets.insert(frame.scene.get());
            allocate(frame.scene);
        }
        UINT copyCount = 0;
        for (const auto &draw : frame.draws)
        {
            const auto &t = draw.copyTo;
            if (!t || !sampled.count(t.get()) || targets.count(t.get())) continue;
            if (copies.insert(t.get()).second) allocate(t);
            ++copyCount;
        }

        // At most one unique table per draw, plus space for ordered blits.
        const UINT count = (UINT(frame.draws.size()) + copyCount + 1) * ViewCount;
        views.Reserve(device, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, (count + 1023) & ~1023u);
        samplers.Reserve(device, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, 2048);
    }

    const Texture &Resolve(const VulkanDrawState &s, UINT slot) const
    {
        const auto &t = s.textures[slot];
        if (t && t != s.target)
        {
            if (!t->renderTarget || copies.count(t.get())) return t;
            if (!s.target && targets.count(t.get())) return t;
            if (t->shadowAtlas && images.count(t.get()) && (images.at(t.get()).initialized || targets.count(t.get())))
                return t;
        }
        return slot == Environment ? black : white;
    }

    UINT Sampler(ID3D12Device *device, const VulkanTexture &t, UINT slot, int anisotropy)
    {
        const bool clamp = slot == Environment || slot == Lightmap || t.renderTarget;
        const bool u = clamp || t.clampS, v = clamp || t.clampT;
        const int aniso = !clamp && t.mipmapped && t.levels.size() > 1 && !t.minPoint && !t.magPoint ? anisotropy : 1;
        const int key = u | (v << 1) | (t.minPoint << 2) | (t.magPoint << 3) |
            (t.mipmapped << 4) | (t.trilinear << 5) | (aniso << 6);
        auto [it, added] = filters.emplace(key, UINT(filters.size()));
        if (added)
        {
            D3D12_SAMPLER_DESC d{};
            d.AddressU = u ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            d.AddressV = v ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            d.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            d.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            d.Filter = aniso > 1 ? D3D12_FILTER_ANISOTROPIC :
                D3D12_ENCODE_BASIC_FILTER(!t.minPoint, !t.magPoint, t.trilinear, D3D12_FILTER_REDUCTION_TYPE_STANDARD);
            d.MaxAnisotropy = aniso;
            d.MaxLOD = t.mipmapped ? D3D12_FLOAT32_MAX : 0;
            device->CreateSampler(&d, samplers.CPU(it->second));
        }
        return it->second;
    }

    void Bind(ID3D12Device *device, ID3D12GraphicsCommandList *cmd, const VulkanDrawState &s, int anisotropy)
    {
        Key key{};
        key.second = s.srgbReads;
        for (UINT i = 0; i < SlotCount; ++i)
        {
            auto *t = key.first[i] = Resolve(s, i).get();
            cmd->SetGraphicsRootDescriptorTable(Samplers + i, samplers.GPU(Sampler(device, *t, i, anisotropy)));
        }
        auto [entry, added] = tables.emplace(key, nextView);
        if (added)
        {
            for (UINT i = 0; i < SlotCount; ++i)
            {
                const auto &t = Resolve(s, i);
                auto &image = images[t.get()];
                image.source = t;
                if (!t->renderTarget) uploads.Update(device, cmd, *t, image);
                image.View(device, views.CPU(nextView++), (s.srgbReads & (1u << i)) != 0);
            }
            auto &floor = images.at(key.first[WaterRefraction]);
            floor.View(device, views.CPU(nextView++), false, key.first[WaterRefraction]->renderTarget);
            shadow.View(device, views.CPU(nextView++), false, true);
        }
        cmd->SetGraphicsRootDescriptorTable(Textures, views.GPU(entry->second));
    }
};
