#pragma once

#include "const.h"
#include "imaterialsysteminternal.h"
#include "imaterialinternal.h"
#include "materialsystem/ishader.h"

// Material proxies have already run by the time IShaderAPI::Bind is called.
// Capture their parameters and let ITextureInternal select the animation frame.
inline void BindVulkanMaterial(IMaterial *mat, VulkanDrawState &state, IShaderUtil *util,
                               IMaterialSystemInternal *materials)
{
    state.textures = {};
    state.spriteBlend = 0;
    state.srgbReads = 0;
    state.cullModel = state.caster = state.modelShadow = state.lit = false;
    state.useLightmap = state.water = state.shadow = state.refract = false;
    state.blend = VulkanBlend::Opaque;
    auto &c = state.constants;
    auto &s = state.surface;
    c = VulkanConstants{c.mvp};
    s = VulkanSurface{s.model, s.eye};
    state.noFog = mat && mat->GetMaterialVarFlag(MATERIAL_VAR_NOFOG);
    if (!mat) return;

    auto var = [mat](const char *name) -> IMaterialVar * {
        bool found = false;
        auto value = mat->FindVar(name, &found, false);
        return found && value && value->IsDefined() ? value : nullptr;
    };
    auto number = [&](const char *name, float fallback) {
        auto value = var(name);
        return value ? value->GetFloatValue() : fallback;
    };
    auto rgb = [&](const char *name, VulkanSurface::Row &out) {
        auto value = var(name);
        if (value && value->GetType() == MATERIAL_VAR_TYPE_VECTOR) value->GetVecValue(out.data(), 3);
    };
    auto transform = [&](const char *name, VulkanSurface::Row &u, VulkanSurface::Row &v) {
        auto value = var(name);
        if (!value || value->GetType() != MATERIAL_VAR_TYPE_MATRIX) return;
        const auto &m = value->GetMatrixValue();
        memcpy(u.data(), m[0], sizeof(u));
        memcpy(v.data(), m[1], sizeof(v));
    };
    auto bind = [&](VulkanSlot slot, const char *name, const char *frame) -> ITexture * {
        auto value = var(name);
        if (!value || value->GetType() != MATERIAL_VAR_TYPE_TEXTURE) return nullptr;
        auto texture = value->GetTextureValue();
        // ShaderSystem represents env_cubemap with a sentinel, not an ITexture.
        if (texture == reinterpret_cast<ITexture *>(-1))
            texture = slot == Environment && materials ? materials->GetLocalCubemap() : nullptr;
        if (!texture) return nullptr;
        auto index = var(frame);
        static_cast<ITextureInternal *>(texture)->Bind(TextureStage_t(slot), index ? index->GetIntValue() : 0);
        return state.textures[slot] ? texture : nullptr;
    };

    const auto shader = static_cast<IMaterialInternal *>(mat)->GetShader();
    if (shader && !_strnicmp(shader->GetName(), "ShadowBuild", 11))
    {
        state.caster = true;
        auto source = var("$translucent_material");
        if (source && source->GetType() == MATERIAL_VAR_TYPE_MATERIAL && source->GetMaterialValue())
        {
            mat = source->GetMaterialValue();
            bind(Base, "$basetexture", "$frame");
            transform("$basetexturetransform", c.transformS, c.transformT);
        }
        return;
    }
    state.modelShadow = shader && !_strnicmp(shader->GetName(), "ShadowModel", 11);
    if (shader && (state.modelShadow || !_stricmp(shader->GetName(), "Shadow") || !_strnicmp(shader->GetName(), "Shadow_DX", 9)))
    {
        state.shadow = true;
        bind(Base, "$basetexture", "$frame");
        transform("$basetexturetransform", c.transformS, c.transformT);
        rgb("$color", c.tint);
        if (state.modelShadow)
        {
            s.detail = {0, 0, 1, 1};
            auto m = var("$basetexturetransform");
            if (m && m->GetType() == MATERIAL_VAR_TYPE_MATRIX)
                memcpy(s.maskS.data(), m->GetMatrixValue()[2], sizeof(s.maskS));
            if (auto v = var("$basetextureoffset")) v->GetVecValue(s.detail.data(), 2);
            if (auto v = var("$basetexturescale")) v->GetVecValue(s.detail.data() + 2, 2);
            s.envControl = {number("$falloffoffset", 0), number("$falloffdistance", 100),
                            number("$falloffamount", 0.9f), 0};
        }
        c.params[2] = 0;
        return;
    }
    if (shader && _strnicmp(shader->GetName(), "Water", 5) == 0)
    {
        state.water = true;
        if (bind(Bump, "$normalmap", "$bumpframe")) s.flags[0] = 1;
        transform("$bumptransform", s.bumpS, s.bumpT);
        if (!number("$forceexpensive", 0) && !mat->GetMaterialVarFlag(MATERIAL_VAR_DECAL))
            bind(Environment, "$envmap", "$envmapframe");
        if (!number("$forcecheap", 0))
        {
            // Water reuses the mask and detail samplers for the two scene views.
            bind(WaterReflection, "$reflecttexture", "$frame");
            bind(WaterRefraction, "$refracttexture", "$frame");
        }
        rgb("$reflecttint", s.reflectTint);
        rgb("$refracttint", s.refractTint);
        rgb("$fogcolor", s.waterFog);
        s.reflectTint[3] = number("$reflectamount", 0);
        s.refractTint[3] = number("$refractamount", 0);
        s.detail[0] = number("$cheapwaterstartdistance", 500);
        s.detail[1] = number("$cheapwaterenddistance", 1000);
        s.waterFog[3] = std::max(0.f, number("$waterdepth", 100));
        return;
    }

    if (shader && !_stricmp(shader->GetName(), "Refract"))
    {
        // Refract.ps20 samples the pre-translucency scene, then writes the
        // composited result directly. MATERIAL_VAR_TRANSLUCENT sorts the draw.
        state.refract = true;
        // Refract enables sRGB reads for the framebuffer, environment and
        // tint texture. The normal/displacement sampler always reads raw data.
        state.srgbReads = (1u << Base) | (1u << Environment) | (1u << Mask);
        state.cullModel = !mat->GetMaterialVarFlag(MATERIAL_VAR_NOCULL);
        if (util) util->BindFBTexture(TextureStage_t(Base));
        if (bind(Bump, "$normalmap", "$bumpframe")) s.flags[0] = 1;
        transform("$bumptransform", s.bumpS, s.bumpT);
        rgb("$refracttint", s.refractTint);
        s.refractTint[3] = number("$refractamount", 0);
        if (bind(Mask, "$refracttinttexture", "$refracttinttextureframe")) s.flags[2] |= 1;
        if (number("$bluramount", 0) > 0) s.flags[2] |= 2;
        if (number("$fadeoutonsilhouette", 0)) s.flags[2] |= 4;
        if (bind(Environment, "$envmap", "$envmapframe"))
        {
            s.flags[2] |= 8;
            rgb("$envmaptint", s.envTint);
            s.envControl[0] = number("$envmapcontrast", 0);
            s.envControl[1] = number("$envmapsaturation", 1);
        }
        return;
    }

    auto base = bind(Base, "$basetexture", "$frame");
    if (shader && !_stricmp(shader->GetName(), "UnlitTwoTexture") && bind(SecondBase, "$texture2", "$frame2"))
    {
        // UnlitTwoTexture.psh multiplies both samples, including alpha.
        // The second layer can scroll independently of the model UVs.
        transform("$texture2transform", s.base2S, s.base2T);
        s.flags[2] = 3;
    }
    else if (bind(SecondBase, "$basetexture2", "$frame2"))
    {
        transform("$basetexturetransform2", s.base2S, s.base2T);
        // The DX8 transition stores the first layer's weight in lightmap alpha.
        s.flags[2] = shader && !_stricmp(shader->GetName(), "WorldVertexTransition_DX8") ? 2 : 1;
    }
    transform("$basetexturetransform", c.transformS, c.transformT);
    rgb("$color", c.tint);
    c.tint[3] = number("$alpha", 1);
    if (shader && (!_stricmp(shader->GetName(), "Sprite") || !_strnicmp(shader->GetName(), "Sprite_DX", 9)))
    {
        const int mode = int(number("$spriterendermode", kRenderNormal));
        const bool glow = mode == kRenderGlow || mode == kRenderWorldGlow;
        const bool add = mode == kRenderTransAdd || mode == kRenderTransAddFrameBlend;
        if (glow) state.depth = VulkanDepth::Disabled;
        if (add || glow) state.blend = VulkanBlend::Additive;
        else if (mode == kRenderTransAlphaAdd) state.blend = VulkanBlend::Premultiplied;
        else if (mode != kRenderNormal) state.blend = VulkanBlend::Alpha;
        // Sprite_DX6 modulates additive beams with the material color.
        const bool vertex = mode != kRenderNormal && (!add || !number("$ignorevertexcolors", 1));
        c.params[2] = c.params[3] = vertex ? 1.f : 0.f;
        if (!add) c.tint = {1, 1, 1, 1};
        if (mode == kRenderTransAddFrameBlend && base && base->GetNumAnimationFrames() > 0)
        {
            const float frame = std::max(0.f, number("$frame", 0));
            const int next = (int(frame) + 1) % base->GetNumAnimationFrames();
            static_cast<ITextureInternal *>(base)->Bind(TextureStage_t(SecondBase), next);
            s.flags[2] = 0; // Each additive pass samples just one frame.
            if (state.textures[SecondBase]) state.spriteBlend = frame - int(frame);
            c.tint = {c.tint[3], c.tint[3], c.tint[3], 1};
        }
        return;
    }
    state.lit = mat->IsVertexLit();
    state.cullModel = (state.lit || mat->GetMaterialVarFlag(MATERIAL_VAR_MODEL)) &&
                      !mat->GetMaterialVarFlag(MATERIAL_VAR_NOCULL);
    if (state.lit && mat->GetMaterialVarFlag(MATERIAL_VAR_HALFLAMBERT)) s.flags[1] |= 128;
    if (mat->GetMaterialVarFlag(MATERIAL_VAR_DECAL) || mat->GetMaterialVarFlag(MATERIAL_VAR_ZNEARER))
    {
        s.flags[1] |= 32; // Projected overlays receive light but never cast shadows.
        if (util)
        {
            const auto &cfg = util->GetConfig();
            // MaterialSystem stores reciprocal bias values, as in CShaderAPIDX8::ApplyZBias.
            const auto bias = [](float value) { return value != 0.f ? 1.f / value : 0.f; };
            s.raster = {bias(cfg.m_DepthBias_Decal), bias(cfg.m_SlopeScaleDepthBias_Decal), 0, 0};
        }
    }
    state.useLightmap = mat->GetPropertyFlag(MATERIAL_PROPERTY_NEEDS_LIGHTMAP) ||
                        mat->GetPropertyFlag(MATERIAL_PROPERTY_NEEDS_BUMPED_LIGHTMAPS);
    if (mat->GetMaterialVarFlag(MATERIAL_VAR_ADDITIVE)) state.blend = VulkanBlend::Additive;
    else if (mat->IsTranslucent())
        state.blend = VulkanBlend::Alpha;
    if (mat->GetMaterialVarFlag(MATERIAL_VAR_ALPHATEST))
    {
        float cutoff = number("$alphatestreference", 0);
        // SetDefaultShadowState uses GEQUAL 0.7, truncated to an 8-bit reference.
        c.params[1] = cutoff > 0 ? cutoff : 178.f / 255.f;
    }
    // BSP vertex colors can be random debug values even for adjacent faces.
    c.params[2] = mat->GetMaterialVarFlag(MATERIAL_VAR_VERTEXCOLOR) ? 1.f : 0.f;
    c.params[3] = !state.textures[SecondBase] && mat->GetMaterialVarFlag(MATERIAL_VAR_VERTEXALPHA) ? 1.f : 0.f;

    const auto config = util ? &util->GetConfig() : nullptr;
    if (state.lit && config) c.params[0] = std::max(1.f, config->overbright);
    if (!config || (config->bBumpmap && !config->m_bFastNoBump))
    {
        auto bump = bind(Bump, "$bumpmap", "$bumpframe");
        if (!bump) bump = bind(Bump, "$normalmap", "$bumpframe");
        if (bump)
        {
            // VertexLitGeneric.ps20 always expands RGB to a tangent normal,
            // even for a VTF tagged as SSBump. World materials can use weights.
            s.flags[0] = !state.lit && bump->IsSelfShadowedBump() ? 2 : 1;
            transform("$bumptransform", s.bumpS, s.bumpT);
            s.envControl[3] = config && config->bShowNormalMap ? 1.f : 0.f;
        }
    }

    if ((!config || config->bShowSpecular) && bind(Environment, "$envmap", "$envmapframe"))
    {
        bind(Mask, "$envmapmask", "$envmapmaskframe");
        transform("$envmapmasktransform", s.maskS, s.maskT);
        rgb("$envmaptint", s.envTint);
        s.envTint[3] = number("$fresnelreflection", 1);
        s.envControl[0] = number("$envmapcontrast", 0);
        s.envControl[1] = number("$envmapsaturation", 1);
        s.envControl[2] = state.textures[Base] ? 0.f : 1.f;
        if (mat->GetMaterialVarFlag(MATERIAL_VAR_BASEALPHAENVMAPMASK)) s.flags[1] |= 1;
        if (mat->GetMaterialVarFlag(MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK)) s.flags[1] |= 2;
    }
    // Without HDR, BindLightmapAlpha returns white in the non-bumped
    // WorldVertexTransition PS 2.0 path, selecting the first base texture.
    const bool transition = shader && !_stricmp(shader->GetName(), "WorldVertexTransition");
    if (transition)
    {
        s.flags[1] |= 512;
        if (!state.textures[Bump]) s.flags[2] = 0;
        // The bumped transition shader has no separate environment mask.
        // Reuse that sampler and its UV transform for the second normal map.
        else if (!state.textures[Mask] && bind(Mask, "$bumpmap2", "$bumpframe2"))
        {
            s.flags[1] |= 256;
            transform("$bumptransform2", s.maskS, s.maskT);
        }
    }
    if (auto detail = bind(Detail, "$detail", "$detailframe"))
    {
        s.detail[0] = number("$detailscale", 4);
        s.detail[1] = number("$detailblendfactor", 1);
        const int mode = int(number("$detailblendmode", 0));
        s.detail[2] = mode == 8 ? 1.f : 2.f;
        if (transition)
        {
            s.detail[3] = 2.f + (detail->IsSelfShadowedBump() ? 10 : std::clamp(mode, 0, 11));
        }
        else if (shader && (!_stricmp(shader->GetName(), "LightmappedGeneric") ||
                            !_stricmp(shader->GetName(), "VertexLitGeneric") ||
                            !_stricmp(shader->GetName(), "UnlitGeneric")))
            s.detail[3] = 1.f; // SM2 combines detail before lighting, clamping and fog.
    }
    if (mat->GetMaterialVarFlag(MATERIAL_VAR_SELFILLUM))
    {
        rgb("$selfillumtint", s.selfTint);
        s.selfTint[3] = 1;
    }
}
