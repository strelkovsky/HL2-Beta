#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef ARRAYSIZE
#include <cstdio>
#include <cstdint>
#include <initializer_list>
#include <cmath>
#include "vulkanpost.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/imaterialsystemstats.h"
#include "shaderapi.h"
#include "shaderapi/IShaderDevice.h"
#include "materialsystem/imesh.h"
#include "pixelwriter.h"
#include "materialsystem/ivulkanlights.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "Failed: %s (line %d)\n", #test, __LINE__); return 1; } } while (0)

static void Vertex(CMeshBuilder &b, float x, float y, int r, int g, int blue)
{
    b.Position3f(x, y, 0.5f);
    b.Color3ub(r, g, blue);
    b.AdvanceVertex();
}

static void Quad(CMeshBuilder &b, float center, int r, int g, int blue)
{
    Vertex(b, center - 0.35f,  0.65f, r, g, blue);
    Vertex(b, center + 0.35f,  0.65f, r, g, blue);
    Vertex(b, center + 0.35f, -0.65f, r, g, blue);
    Vertex(b, center - 0.35f, -0.65f, r, g, blue);
}

static bool Pixel(IShaderAPI *api, int x, int y, int r, int g, int b)
{
    unsigned char result[4]{};
    api->ReadPixels(x, y, 1, 1, result, IMAGE_FORMAT_BGRA8888);
    if (result[0] == b && result[1] == g && result[2] == r && result[3] == 255)
        return true;
    fprintf(stderr, "Pixel %d,%d = %u,%u,%u,%u (expected %d,%d,%d,255)\n",
        x, y, result[2], result[1], result[0], result[3], r, g, b);
    return false;
}

static int TestTextures(IShaderAPI *api)
{
    CHECK(api->CanDownloadTextures());
    api->ClearBuffers(true, true, 320, 240);
    const auto fmt = IMAGE_FORMAT_BGRA8888;
    unsigned char base[] = {0, 0, 255, 255, 255, 255, 128, 255};
    unsigned char mip[] = {128, 0, 128, 255};
    api->CreateTexture(10, 2, 1, fmt, 2, 1, 0);
    api->ModifyTexture(10);
    api->TexImage2D(0, 0, fmt, 2, 1, fmt, base);
    api->TexImage2D(1, 0, fmt, 1, 1, fmt, mip);
    api->BindTexture(SHADER_TEXTURE_STAGE0, 10);
    api->CreateTexture(11, 2, 1, fmt, 1, 1, 0);
    api->ModifyTexture(11);
    CPixelWriter writer;
    CHECK(!api->TexLock(0, 0, 1, 0, 2, 1, writer));
    CHECK(api->TexLock(0, 0, 0, 0, 2, 1, writer));
    writer.WritePixel(255, 70, 20);
    writer.WritePixel(0, 0, 0);
    api->TexUnlock();
    api->BindTexture(SHADER_TEXTURE_STAGE1, 11);

    // Independent UV sets select the second base texel and first lightmap texel.
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION), false);
    CMeshBuilder b;
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        b.TexCoord2f(0, 0.75f, 0.5f);
        b.TexCoord2f(1, 0.25f, 0.5f);
        Vertex(b, i == 0 || i == 3 ? -0.5f : 0.5f, i < 2 ? 0.5f : -0.5f, 255, 255, 255);
    }
    b.End();
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 128, 70, 20));
    api->ClearBuffers(true, true, 320, 240);
    // Large derivatives select the 1x1 mip, while the lightmap UV stays fixed.
    b.BeginModify(mesh, 0, 4);
    for (int i = 0; i < 4; ++i)
    {
        b.TexCoord2f(0, i == 0 || i == 3 ? 0.f : 512.f, 0.5f);
        b.AdvanceVertex();
    }
    b.EndModify();
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 128, 0, 10));
    api->ClearBuffers(true, true, 320, 240);
    b.BeginModify(mesh, 0, 4);
    for (int i = 0; i < 4; ++i)
    {
        b.TexCoord2f(0, 0.75f, 0.5f);
        b.AdvanceVertex();
    }
    b.EndModify();
    unsigned char patch[] = {99, 64, 255, 255, 0, 0, 0, 0};
    api->TexSubImage2D(0, 0, 0, 0, 1, 1, fmt, 8, patch);
    mesh->Draw();
    // Pending descriptors must survive ID reuse and destruction of the mesh.
    api->DeleteTexture(10);
    CHECK(!api->IsTexture(10));
    api->CreateTexture(10, 1, 1, fmt, 1, 1, 0);
    api->DeleteTexture(11);
    api->DeleteTexture(10);
    api->DestroyStaticMesh(mesh);
    CHECK(Pixel(api, 160, 120, 128, 64, 99));
    api->SwapBuffers();
    return 0;
}

static int TestSRGBReads(IShaderAPI *api)
{
    // Halfway between texels, decoding before filtering preserves half of
    // white and gives half of linearized 128 in the green channel.
    unsigned char texels[] = {0, 0, 0, 255, 255, 128, 255, 255};
    const auto fmt = IMAGE_FORMAT_BGRA8888;
    api->CreateTexture(81, 2, 1, fmt, 1, 1, 0);
    api->ModifyTexture(81);
    api->TexImage2D(0, 0, fmt, 2, 1, fmt, texels);
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION), false);
    CMeshBuilder b;
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        b.TexCoord2f(0, 0.5f, 0.5f);
        Vertex(b, i == 0 || i == 3 ? -0.5f : 0.5f, i < 2 ? 0.5f : -0.5f, 255, 255, 255);
    }
    b.End();
    auto check = [&](int x, int green) {
        unsigned char pixel[4]{};
        api->ReadPixels(x, 120, 1, 1, pixel, fmt);
        return abs(pixel[0] - 128) <= 1 && abs(pixel[1] - green) <= 1 &&
               abs(pixel[2] - 128) <= 1 && pixel[3] == 255;
    };
    api->ClearBuffers(true, true, 320, 240);
    api->BindTexture(SHADER_TEXTURE_STAGE0, 81);
    mesh->Draw();
    CHECK(check(160, 64));
    api->SwapBuffers();

    // A cached texture must support both views within the next frame.
    api->ClearBuffers(true, true, 320, 240);
    api->BindTexture(SHADER_TEXTURE_STAGE0, 81);
    api->Viewport(0, 0, 160, 240);
    mesh->Draw();
    api->EnableSRGBRead(SHADER_TEXTURE_STAGE0, true);
    api->Viewport(160, 0, 160, 240);
    mesh->Draw();
    api->EnableSRGBRead(SHADER_TEXTURE_STAGE0, false);
    api->Viewport(0, 0, 320, 240);
    CHECK(check(80, 64));
    CHECK(check(240, 28));
    api->SwapBuffers();
    api->DeleteTexture(81);
    api->DestroyStaticMesh(mesh);
    puts("Mixed linear and sRGB views and filter order passed");
    return 0;
}

static int TestCompressedTextures(IShaderAPI *api)
{
    CMeshBuilder b;
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION), false);
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        b.TexCoord2f(0, 0.75f, 0.5f);
        Vertex(b, i == 0 || i == 3 ? -0.5f : 0.5f, i < 2 ? 0.5f : -0.5f, 255, 255, 255);
    }
    b.End();
    for (auto fmt : {IMAGE_FORMAT_DXT1, IMAGE_FORMAT_DXT1_ONEBITALPHA, IMAGE_FORMAT_DXT3, IMAGE_FORMAT_DXT5})
    {
        api->ClearBuffers(true, true, 320, 240);
        api->CreateTexture(19, 8, 4, fmt, 4, 1, 0);
        api->ModifyTexture(19);
        CPixelWriter writer;
        CHECK(!api->TexLock(0, 0, 0, 0, 4, 4, writer));
        unsigned char black[32]{}, block[16]{};
        const int offset = fmt == IMAGE_FORMAT_DXT3 || fmt == IMAGE_FORMAT_DXT5 ? 8 : 0;
        memset(block, 255, offset);
        // Full-scale RGB565 endpoints distinguish BC decoding from 248/252/248.
        block[offset] = 0xe0;
        block[offset + 1] = 0xff;
        api->TexImage2D(0, 0, fmt, 8, 4, fmt, black);
        api->TexSubImage2D(0, 0, 4, 0, 4, 4, fmt, 16, block);
        api->TexImage2D(1, 0, fmt, 4, 2, fmt, black);
        api->TexImage2D(2, 0, fmt, 2, 1, fmt, black);
        api->TexImage2D(3, 0, fmt, 1, 1, fmt, black);
        api->BindTexture(SHADER_TEXTURE_STAGE0, 19);
        mesh->Draw();
        CHECK(Pixel(api, 160, 120, 255, 255, 0));
        api->SwapBuffers();
        api->DeleteTexture(19);
    }
    api->DestroyStaticMesh(mesh);
    puts("BC1, BC2 and BC3 block updates and small mip uploads passed");
    return 0;
}

static int TestLayers(IShaderAPI *api)
{
    // One directional lobe contributes green, detail scales it by 2*64/255,
    // and the reflection pass adds red or blue according to the sampled normal.
    const auto fmt = IMAGE_FORMAT_BGRA8888;
    unsigned char lights[] = {0, 0, 0, 255, 0, 100, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255};
    unsigned char normal[] = {128, 128, 255, 255};
    unsigned char detail[] = {128, 64, 128, 255};
    unsigned char mask[] = {255, 255, 128, 255};
    auto bind = [&](int slot, int w, unsigned char *data) {
        api->CreateTexture(20 + slot, w, 1, fmt, 1, 1, 0);
        api->ModifyTexture(20 + slot);
        api->TexImage2D(0, 0, fmt, w, 1, fmt, data);
        api->BindTexture(TextureStage_t(slot), 20 + slot);
    };
    bind(1, 4, lights);
    bind(2, 1, normal);
    bind(4, 1, mask);
    bind(5, 1, detail);
    api->CreateTexture(23, 1, 1, fmt, 1, 1, TEXTURE_CREATE_CUBEMAP);
    api->ModifyTexture(23);
    api->TexMagFilter(SHADER_TEXFILTERMODE_NEAREST);
    api->TexMinFilter(SHADER_TEXFILTERMODE_NEAREST);
    for (int face = 0; face < 6; ++face)
    {
        unsigned char texel[] = {uint8_t(face == 5 ? 90 : 0), 0, uint8_t(face == 4 ? 120 : 0), 255};
        api->TexImage2D(0, face, fmt, 1, 1, fmt, texel);
    }
    api->BindTexture(SHADER_TEXTURE_STAGE3, 23);
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION), false);
    CMeshBuilder b;
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        const float u = i == 0 || i == 3 ? 0.f : 1.f;
        const float v = i < 2 ? 1.f : 0.f;
        b.TexCoord2f(0, u, v);
        b.TexCoord2f(1, 0.125f, 0.5f);
        b.TexCoord2f(2, 0.25f, 0);
        b.Normal3f(0, 0, 1);
        Vertex(b, u - 0.5f, v - 0.5f, 255, 255, 255);
    }
    b.End();
    api->ClearBuffers(true, true, 320, 240);
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 60, 41, 0));
    api->ClearBuffers(true, true, 320, 240);
    unsigned char flat[] = {255, 128, 128, 255};
    api->ModifyTexture(22);
    api->TexImage2D(0, 0, fmt, 1, 1, fmt, flat);
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 0, 29, 90));
    api->DestroyStaticMesh(mesh);
    api->SwapBuffers();
    for (int i = 21; i <= 25; ++i) api->DeleteTexture(i);
    puts("Directional lightmap, detail, reflection mask and cube face checks passed");
    return 0;
}

static int TestStudioSurface(IShaderAPI *api)
{
    const auto fmt = IMAGE_FORMAT_BGRA8888;
    api->CreateTexture(26, 1, 1, fmt, 1, 1, TEXTURE_CREATE_CUBEMAP);
    api->ModifyTexture(26);
    // Isolate face selection from seamless filtering across 1x1 cube faces.
    api->TexMagFilter(SHADER_TEXFILTERMODE_NEAREST);
    api->TexMinFilter(SHADER_TEXFILTERMODE_NEAREST);
    for (int face = 0; face < 6; ++face)
    {
        unsigned char texel[] = {0, uint8_t(face == 1 ? 180 : 0), uint8_t(face == 0 ? 120 : 0), 255};
        api->TexImage2D(0, face, fmt, 1, 1, fmt, texel);
    }
    api->BindTexture(SHADER_TEXTURE_STAGE3, 26);
    LightDesc_t light{};
    light.m_Type = MATERIAL_LIGHT_DIRECTIONAL;
    light.m_Color.Init(0, 0, 0);
    light.m_Direction.Init(0, 0, -1);
    api->SetLight(0, light);
    CMeshBuilder b;
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_NORMAL | VERTEX_TANGENT_SPACE), false);
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        // With the view along +Z the studio transpose must select +X, not -X.
        b.Normal3f(0.707107f, 0, 0.707107f);
        b.TangentS3f(0.707107f, 0, -0.707107f);
        b.TangentT3f(0, 1, 0);
        Vertex(b, i == 0 || i == 3 ? -0.5f : 0.5f, i < 2 ? 0.5f : -0.5f, 255, 255, 255);
    }
    b.End();
    api->ClearBuffers(true, true, 320, 240);
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 120, 0, 0));
    api->SwapBuffers();
    api->DeleteTexture(26);

    // Flat normal, uniform ambient cube. All three lobes together must
    // reproduce the same light as the unbumped material.
    unsigned char normal[] = {255, 128, 128, 255};
    api->CreateTexture(27, 1, 1, fmt, 1, 1, 0);
    api->ModifyTexture(27);
    api->TexImage2D(0, 0, fmt, 1, 1, fmt, normal);
    api->BindTexture(SHADER_TEXTURE_STAGE2, 27);
    api->SetAmbientLight(0, 1, 0);
    api->ClearBuffers(true, true, 320, 240);
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 0, 255, 0));
    api->SwapBuffers();
    api->SetAmbientLight(0, 0, 0);
    light.m_Type = MATERIAL_LIGHT_DISABLE;
    api->SetLight(0, light);
    api->DeleteTexture(27);
    api->DestroyStaticMesh(mesh);
    puts("Studio cube orientation and three-lobe bump lighting passed");
    return 0;
}

static int TestSkinning(IShaderAPI *api)
{
    CMeshBuilder b;
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_BONEWEIGHT(2) | VERTEX_BONE_INDEX), false);
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        b.BoneWeight(0, 0.25f);
        b.BoneWeight(1, 0.25f);
        b.BoneMatrix(0, 1);
        b.BoneMatrix(1, 17);
        b.BoneMatrix(2, 52);
        Vertex(b, i == 0 || i == 3 ? -0.07f : 0.07f, i < 2 ? 0.5f : -0.5f, 19, 90, 150);
    }
    b.End();
    api->ClearColor3ub(1, 2, 3);
    api->ClearBuffers(true, true, 320, 240);
    api->MatrixMode(MATERIAL_MODEL);
    api->PushMatrix();
    api->Translate(2, 0, 0); // palette already includes the entity transform
    api->SetNumBoneWeights(3);
    api->MatrixMode(MATERIAL_MODEL_MATRIX(52));
    api->PushMatrix();
    api->Translate(-1, 0, 0);
    mesh->Draw();
    api->Translate(2, 0, 0);
    mesh->Draw();
    api->PopMatrix();
    api->SetNumBoneWeights(0);
    api->MatrixMode(MATERIAL_MODEL);
    api->PopMatrix();
    api->DestroyStaticMesh(mesh);
    CHECK(Pixel(api, 80, 120, 19, 90, 150));
    CHECK(Pixel(api, 240, 120, 19, 90, 150));
    CHECK(Pixel(api, 160, 120, 1, 2, 3));
    api->SwapBuffers();
    puts("Per-strip bone palettes, implicit weight and matrix restore passed");
    return 0;
}

static int TestSkinnedLighting(IShaderAPI *api)
{
    CMeshBuilder b;
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_NORMAL |
        VERTEX_BONEWEIGHT(2) | VERTEX_BONE_INDEX), false);
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        b.Normal3f(1, 0, 0);
        b.BoneWeight(0, 0.5f);
        b.BoneWeight(1, 0.5f);
        b.BoneMatrix(0, 1);
        b.BoneMatrix(1, 2);
        Vertex(b, i == 0 || i == 3 ? -0.5f : 0.5f, i < 2 ? 0.5f : -0.5f, 255, 255, 255);
    }
    b.End();
    LightDesc_t light{};
    light.m_Type = MATERIAL_LIGHT_DIRECTIONAL;
    light.m_Color.Init(0, 0, 0);
    light.m_Direction.Init(0, 0, -1);
    api->SetLight(0, light);
    api->SetAmbientLight(0, 1, 0);
    api->SetNumBoneWeights(2);
    api->MatrixMode(MATERIAL_MODEL_MATRIX(2));
    api->PushMatrix();
    for (int pose = 0; pose < 2; ++pose)
    {
        if (pose) api->Rotate(120, 0, 0, 1);
        api->ClearBuffers(true, true, 320, 240);
        mesh->Draw();
        // Halfway between two unit normals 120 degrees apart, |N| = 0.5.
        // AmbientCube uses N squared, so the gamma-encoded green is 136.
        CHECK(Pixel(api, 160, 120, 0, pose ? 136 : 255, 0));
        api->SwapBuffers();
    }
    api->PopMatrix();
    api->MatrixMode(MATERIAL_MODEL);
    api->SetNumBoneWeights(0);
    api->SetAmbientLight(0, 0, 0);
    light.m_Type = MATERIAL_LIGHT_DISABLE;
    api->SetLight(0, light);
    api->DestroyStaticMesh(mesh);
    puts("Two-bone studio lighting across poses passed");
    return 0;
}

static int TestSceneTexture(IShaderAPI *api)
{
    api->CreateTexture(40, 64, 64, IMAGE_FORMAT_BGRA8888, 1, 1, TEXTURE_CREATE_RENDERTARGET);
    CMeshBuilder b;
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION), false);
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        b.TexCoord2f(0, 0.5f, 0.5f);
        Vertex(b, i == 0 || i == 3 ? -0.6f : 0.6f, i < 2 ? 0.6f : -0.6f, 255, 255, 255);
    }
    b.End();
    for (int i = 0; i < 2; ++i)
    {
        api->SetRenderTarget(40);
        api->Viewport(0, 0, 64, 64);
        api->ClearColor3ub(20, 40, 60);
        api->ClearBuffers(true, true, 64, 64);
        api->SetHeightClipZ(0.75f);
        api->SetHeightClipMode(i ? MATERIAL_HEIGHTCLIPMODE_RENDER_ABOVE_HEIGHT :
                                   MATERIAL_HEIGHTCLIPMODE_RENDER_BELOW_HEIGHT);
        mesh->Draw();
        api->SetHeightClipMode(MATERIAL_HEIGHTCLIPMODE_DISABLE);
        api->SetRenderTarget();
        api->Viewport(0, 0, 320, 240);
        api->ClearColor3ub(1, 2, 3);
        api->ClearBuffers(true, true, 320, 240);
        api->BindTexture(SHADER_TEXTURE_STAGE0, 40);
        mesh->Draw();
        api->BindTexture(SHADER_TEXTURE_STAGE0, 0);
        CHECK(Pixel(api, 160, 120, i ? 20 : 255, i ? 40 : 255, i ? 60 : 255));
        CHECK(Pixel(api, 10, 10, 1, 2, 3));
        api->SwapBuffers();
    }
    // V8U8 displacement is signed. A negative V clamps to black in a
    // color attachment, and the missing alpha channel samples as one.
    unsigned char uv[] = {127, 192};
    api->CreateTexture(42, 1, 1, IMAGE_FORMAT_UV88, 1, 1, 0);
    api->ModifyTexture(42);
    api->TexImage2D(0, 0, IMAGE_FORMAT_UV88, 1, 1, IMAGE_FORMAT_UV88, uv);
    api->BindTexture(SHADER_TEXTURE_STAGE0, 42);
    api->ClearBuffers(true, true, 320, 240);
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 255, 0, 0));
    api->SwapBuffers();
    api->DeleteTexture(42);
    api->DeleteTexture(40);
    api->DestroyStaticMesh(mesh);
    puts("Offscreen rendering, height clipping and sampling across frames passed");
    return 0;
}

static int TestFramebufferCopy(IShaderAPI *api)
{
    api->CreateTexture(41, 64, 64, IMAGE_FORMAT_BGRA8888, 1, 1, TEXTURE_CREATE_RENDERTARGET);
    CMeshBuilder b;
    auto quad = [&](float x, float u, int r, int g, int blue) {
        auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_COLOR), false);
        b.Begin(mesh, MATERIAL_QUADS, 1);
        for (int i = 0; i < 4; ++i)
        {
            b.TexCoord2f(0, u, 0.5f);
            Vertex(b, x + (i == 0 || i == 3 ? -0.3f : 0.3f), i < 2 ? 0.6f : -0.6f, r, g, blue);
        }
        b.End();
        return mesh;
    };
    auto red = quad(-0.5f, 0, 200, 30, 20);
    auto right = quad(0.5f, 0.25f, 255, 255, 255);
    auto blue = quad(-0.5f, 0, 10, 20, 220);
    auto center = quad(0, 0.25f, 255, 255, 255);
    api->ClearColor3ub(2, 4, 6);
    api->ClearBuffers(true, true, 320, 240);
    red->Draw();
    api->CopyRenderTargetToTexture(41);
    api->BindTexture(SHADER_TEXTURE_STAGE0, 41);
    right->Draw();
    api->BindTexture(SHADER_TEXTURE_STAGE0, 0);
    api->DepthRange(0, 0.5f);
    blue->Draw();
    api->CopyRenderTargetToTexture(41);
    api->DepthRange(0.5f, 1);
    red->Draw(); // Behind blue. Depth must survive the second pass break.
    api->DepthRange(0, 1);
    api->BindTexture(SHADER_TEXTURE_STAGE0, 41);
    center->Draw();
    api->BindTexture(SHADER_TEXTURE_STAGE0, 0);
    CHECK(Pixel(api, 240, 120, 200, 30, 20));
    CHECK(Pixel(api, 160, 120, 10, 20, 220));
    CHECK(Pixel(api, 80, 120, 10, 20, 220));
    CHECK(Pixel(api, 10, 10, 2, 4, 6));
    api->SwapBuffers();
    api->DeleteTexture(41);
    for (auto mesh : {red, right, blue, center}) api->DestroyStaticMesh(mesh);
    puts("Ordered framebuffer copies, scaling and depth preservation passed");
    return 0;
}

static int TestMeshes(IShaderAPI *api)
{
    CMeshBuilder b;
    IMesh *left = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_COLOR), false);
    IMesh *right = api->CreateStaticMesh(static_cast<IMaterial *>(nullptr), true);
    CHECK(left && right && left != right);
    b.Begin(left, MATERIAL_QUADS, 2);
    Quad(b, -0.5f, 255, 0, 0);
    b.End();
    CHECK(left->NumVertices() == 4);
    b.BeginModify(left, 1, 1);
    b.Normal3f(0, 0, 1);
    b.TexCoord3f(2, 0.125f, 0.5f, 1);
    b.AdvanceVertex();
    b.EndModify();
    b.Begin(right, MATERIAL_TRIANGLES, 4, 6);
    Quad(b, 0.5f, 0, 0, 255);
    const unsigned short quad[] = {0, 1, 2, 0, 2, 3};
    for (auto index : quad) b.FastIndex(index);
    b.End();

    MeshDesc_t d;
    left->ModifyBegin(0, 4, 0, 6, d);
    CHECK(d.m_ActualVertexSize == 88 && !memcmp(d.m_pIndices, quad, sizeof(quad)));
    left->ModifyEnd();
    unsigned short out[9]{};
    left->GeneratePolygonIndexBuffer(out, 9, 2);
    const unsigned short fan[] = {2,3,4, 2,4,5, 2,5,6};
    CHECK(!memcmp(out, fan, sizeof(fan)));
    left->GenerateLineLoopIndexBuffer(out, 6, 5);
    const unsigned short loop[] = {7,5, 5,6, 6,7};
    CHECK(!memcmp(out, loop, sizeof(loop)));

    api->ClearColor3ub(9, 10, 11);
    api->ClearBuffers(true, false, 320, 240);
    CPrimList halves[] = {{0, 3}, {3, 3}};
    left->Draw(halves, 2);
    b.BeginModify(left, 0, 4);
    for (int j = 0; j < 4; ++j)
    {
        b.Color3ub(0, 255, 0);
        b.AdvanceVertex();
    }
    b.EndModify();
    right->Draw();
    CHECK(Pixel(api, 80, 120, 255, 0, 0));
    CHECK(Pixel(api, 240, 120, 0, 0, 255));
    CHECK(Pixel(api, 160, 120, 9, 10, 11));
    left->Draw();
    CHECK(Pixel(api, 80, 120, 0, 255, 0));

    // World geometry uses static vertices and per-frame indices. Studio models
    // can supply the opposite combination on the very next dynamic mesh lock.
    api->ClearBuffers(true, false, 320, 240);
    IMesh *mesh = api->GetDynamicMesh(nullptr, false, left, nullptr);
    b.Begin(mesh, MATERIAL_TRIANGLES, 0, 6);
    for (auto index : quad) b.FastIndex(index);
    b.End(false, true);
    mesh = api->GetDynamicMesh(nullptr, false, nullptr, right);
    b.Begin(mesh, MATERIAL_HETEROGENOUS, 4, 0);
    Quad(b, 0.5f, 255, 128, 16);
    b.End();
    mesh->SetPrimitiveType(MATERIAL_TRIANGLES);
    mesh->Draw(0, 6);
    CHECK(Pixel(api, 80, 120, 0, 255, 0));
    CHECK(Pixel(api, 240, 120, 255, 128, 16));

    api->ClearBuffers(true, false, 320, 240);
    mesh = api->GetDynamicMesh(nullptr);
    b.Begin(mesh, MATERIAL_TRIANGLES, 8, 12);
    left->CopyToMeshBuilder(0, 4, 0, 6, 0, b);
    right->CopyToMeshBuilder(0, 4, 0, 6, 4, b);
    b.End(false, true);
    b.BeginModify(mesh, 1, 1);
    CHECK(b.Normal()[2] == 1 && b.TexCoord(2)[0] == 0.125f && b.TexCoord(2)[1] == 0.5f);
    b.EndModify();
    CHECK(Pixel(api, 240, 120, 0, 0, 255));
    right->SetColorMesh(left);
    right->Draw();
    right->SetColorMesh(nullptr);
    CHECK(Pixel(api, 80, 120, 0, 255, 0));
    CHECK(Pixel(api, 240, 120, 0, 255, 0));

    IMesh *lighting = api->CreateStaticMesh(VertexFormat_t(VERTEX_SPECULAR), false);
    b.Begin(lighting, MATERIAL_HETEROGENOUS, 4, 0);
    for (int j = 0; j < 4; ++j)
    {
        b.Specular3ub(77, 51, 2);
        b.AdvanceVertex();
    }
    b.End();
    right->SetColorMesh(lighting);
    right->Draw();
    api->DestroyStaticMesh(lighting);
    CHECK(Pixel(api, 240, 120, 77, 51, 2));
    right->Draw();
    CHECK(Pixel(api, 240, 120, 0, 0, 255));

    // A vertex-only lock must retain the previous indices.
    right->LockMesh(4, -1, d);
    CHECK(!d.m_pIndices);
    right->UnlockMesh(4, 0, d);
    right->ModifyBegin(0, 0, 0, 6, d);
    CHECK(d.m_pIndices && !memcmp(d.m_pIndices, quad, sizeof(quad)));
    right->ModifyEnd();

    // An index-only update must leave the vertices and the other half intact.
    api->ClearBuffers(true, false, 320, 240);
    b.BeginModify(left, 0, 0, 3, 3);
    b.Index(0); b.AdvanceIndex();
    b.Index(1); b.AdvanceIndex();
    b.Index(2); b.AdvanceIndex();
    b.EndModify();
    left->Draw(3, 3);
    api->DestroyStaticMesh(left);
    api->DestroyStaticMesh(right);
    CHECK(Pixel(api, 100, 90, 0, 255, 0));
    CHECK(Pixel(api, 60, 150, 9, 10, 11));

    api->ClearBuffers(true, false, 320, 240);
    mesh = api->GetDynamicMesh(nullptr);
    b.Begin(mesh, MATERIAL_TRIANGLE_STRIP, 2);
    Vertex(b, -0.9f, -0.6f, 36, 45, 54);
    Vertex(b, -0.1f, -0.6f, 36, 45, 54);
    Vertex(b, -0.9f,  0.6f, 36, 45, 54);
    Vertex(b, -0.1f,  0.6f, 36, 45, 54);
    b.End(false, true);
    b.Begin(mesh, MATERIAL_LINE_STRIP, 1);
    Vertex(b, 0, 0, 255, 255, 255);
    Vertex(b, 1, 1, 255, 255, 255);
    b.End(false, true);
    b.Begin(mesh, MATERIAL_POINTS, 1);
    Vertex(b, 0.5f, 0, 255, 255, 255);
    b.End(false, true);
    CHECK(Pixel(api, 80, 120, 36, 45, 54));
    api->SwapBuffers();

    // Grow both mapped buffers after submission, with a different color in the
    // final quad. Reusing the same dynamic mesh must not change earlier draws.
    mesh = api->GetDynamicMesh(nullptr);
    b.Begin(mesh, MATERIAL_QUADS, 400);
    for (int j = 0; j < 400; ++j) Quad(b, -0.5f, 12, 34, 56);
    b.End(false, true);
    b.Begin(mesh, MATERIAL_QUADS, 1);
    Quad(b, 0.5f, 65, 43, 21);
    b.End(false, true);
    CHECK(Pixel(api, 80, 120, 12, 34, 56));
    CHECK(Pixel(api, 240, 120, 65, 43, 21));
    api->SwapBuffers();
    CHECK(Pixel(api, 80, 120, 9, 10, 11));

    // One frame can exceed 65536 vertices. Only local indices are 16-bit.
    for (int j = 0; j < 3; ++j)
    {
        b.Begin(mesh, MATERIAL_TRIANGLES, 33000, 6);
        b.AdvanceVertices(32996);
        Quad(b, j == 2 ? 0.5f : -0.5f, 85, 100 + j, 42);
        for (auto index : quad) b.FastIndex(32996 + index);
        b.End(false, true);
    }
    CHECK(Pixel(api, 80, 120, 85, 101, 42));
    CHECK(Pixel(api, 240, 120, 85, 102, 42));
    api->SwapBuffers();
    puts("IMesh and GPU pixel checks passed");
    return 0;
}

static bool Close(float a, float b)
{
    return fabsf(a - b) < 0.0001f;
}

static void Panel(IShaderAPI *api, float depth, int r, int g, int blue)
{
    CMeshBuilder b;
    api->MatrixMode(MATERIAL_MODEL);
    api->PushMatrix();
    api->Translate(0, 0, depth - 0.5f);
    b.Begin(api->GetDynamicMesh(nullptr), MATERIAL_QUADS, 1);
    Quad(b, 0, r, g, blue);
    b.End(false, true);
    api->PopMatrix();
}

static int TestLighting(IShaderAPI *api, IVulkanLights *lights)
{
    CHECK(lights);
    lights->SubmitLights(nullptr, 0, 0, 0);
    CHECK(api->GetMaxLights() >= 4);
    CMeshBuilder b;
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_NORMAL), false);
    b.Begin(mesh, MATERIAL_QUADS, 1);
    for (int i = 0; i < 4; ++i)
    {
        b.Normal3f(0, 0, 1);
        Vertex(b, i == 0 || i == 3 ? -0.3f : 0.3f, i < 2 ? 0.6f : -0.6f, 255, 255, 255);
    }
    b.End();
    api->ClearBuffers(true, true, 320, 240);
    Vector4D cube[6]{};
    for (auto &side : cube) side.Init(0, 0, 0, 1);
    cube[4].Init(0, 0, 1, 1);
    api->SetAmbientLightCube(cube);
    LightDesc_t light{};
    light.m_Type = MATERIAL_LIGHT_DIRECTIONAL;
    light.m_Direction.Init(0, 0, -1);
    light.m_Color.Init(1, 0, 0);
    api->SetLight(3, light);
    api->MatrixMode(MATERIAL_MODEL);
    api->Translate(-0.5f, 0, 0);
    mesh->Draw();

    api->SetAmbientLight(0, 0, 0);
    light.m_Type = MATERIAL_LIGHT_SPOT;
    light.m_Position.Init(0.5f, 0, 2.5f);
    light.m_Color.Init(0, 1, 0);
    light.m_Range = 3;
    light.m_Attenuation0 = 1;
    light.m_ThetaDot = 0.999f;
    light.m_PhiDot = 0.995f;
    light.m_Falloff = 1;
    api->SetLight(3, light);
    api->Translate(1, 0, 0);
    mesh->Draw();
    api->LoadIdentity();
    CHECK(Pixel(api, 80, 120, 255, 0, 255));
    CHECK(Pixel(api, 240, 120, 0, 255, 0));
    CHECK(Pixel(api, 240, 70, 0, 0, 0));
    api->SwapBuffers();

    api->ClearBuffers(true, true, 320, 240);
    // The same narrow spot misses all four vertices in classic mode.
    light.m_Position.Init(0, 0, 2.5f);
    api->SetLight(3, light);
    mesh->Draw();
    CHECK(Pixel(api, 160, 120, 0, 0, 0));
    api->SwapBuffers();

    api->ClearBuffers(true, true, 320, 240);
    lights->SubmitLights(nullptr, 0, 0, 0);
    light.m_Type = MATERIAL_LIGHT_POINT;
    light.m_Position.Init(0, 0, 2.5f);
    light.m_Attenuation0 = 0;
    light.m_Attenuation2 = 1;
    api->SetLight(3, light);
    mesh->Draw();
    CHECK(api->GetLight(3).m_Type == MATERIAL_LIGHT_POINT);
    CHECK(Pixel(api, 160, 120, 0, 136, 0));
    light.m_Type = MATERIAL_LIGHT_DISABLE;
    api->SetLight(3, light);
    api->DestroyStaticMesh(mesh);
    api->SwapBuffers();
    puts("Ambient cube, directional, spot cone and point attenuation passed");
    return 0;
}

static int TestShadowMaps(IShaderAPI *api, IVulkanLights *lights)
{
    CHECK(lights);
    // One skinned mesh: the small elevated patch shadows the larger patch.
    // They do not overlap in camera space. Only the light sees the overlap.
    auto mesh = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_NORMAL |
        VERTEX_BONEWEIGHT(2) | VERTEX_BONE_INDEX), false);
    CMeshBuilder b;
    b.Begin(mesh, MATERIAL_QUADS, 2);
    for (int j = 0; j < 2; ++j)
    for (int i = 0; i < 4; ++i)
    {
        float side = j ? 0.095f : 0.8f;
        b.Position3f((j ? 0.4f : 0.f) + (i == 0 || i == 3 ? -side : side),
                     i < 2 ? side : -side, j ? 0.95f : 0.35f);
        b.Normal3f(0, 0, 1);
        b.Color3ub(255, 255, 255);
        b.BoneWeight(0, 1);
        b.BoneMatrix(0, j);
        b.AdvanceVertex();
    }
    b.End();
    api->SetNumBoneWeights(1);
    api->SetAmbientLight(0, 0, 0);
    LightDesc_t light{};
    light.m_Position.Init(0.8f, 0, 1.55f);
    light.m_Color.Init(1, 1, 1);
    light.m_Direction.Init(-0.5547f, 0, -0.83205f);
    light.m_Range = 4;
    light.m_Attenuation0 = 1;
    light.m_ThetaDot = 0.9f;
    light.m_PhiDot = 0.7f;
    light.m_Falloff = 1;
    VulkanLightSource src{{0.8f, 0, 1.55f}, 4, {1, 1, 1}, 1,
                          {-0.5547f, 0, -0.83205f}, -1, 0.9f, 0, 1};
    for (bool spot : {false, true})
    {
        light.m_Type = spot ? MATERIAL_LIGHT_SPOT : MATERIAL_LIGHT_POINT;
        src.outerCos = spot ? light.m_PhiDot : -1;
        api->SetLight(0, light);
        for (int mode = 0; mode < 4; ++mode)
        {
            lights->SubmitLights(&src, 1, mode == 3 ? 2 : mode, 5);
            api->ClearBuffers(true, true, 320, 240);
            api->MatrixMode(MATERIAL_MODEL_MATRIX(1));
            api->PushMatrix();
            if (mode == 3) api->Translate(0, 0.45f, 0);
            mesh->Draw();
            api->PopMatrix();
            unsigned char row[100][4]{};
            api->ReadPixels(110, 120, 100, 1, &row[0][0], IMAGE_FORMAT_BGRA8888);
            int partial = 0;
            for (auto &pixel : row) if (pixel[2] > 4 && pixel[2] < 190) ++partial;
            printf("Shadow check: spot %d mode %d center %d edge %d partial %d\n",
                   spot, mode, row[50][2], row[5][2], partial);
            CHECK(row[5][2] > 190);
            CHECK(mode == 0 || mode == 3 ? row[50][2] > 210 : row[50][2] < 5);
            if (mode == 1) CHECK(partial == 0);
            if (mode == 2) CHECK(partial >= 2);
            api->SwapBuffers();
        }
    }
    // Sweep the light across the -X/-Z cube seam while the receiver stays
    // inside the patch's shadow. A face selected before bias leaks light here.
    src.outerCos = -1;
    light.m_Type = MATERIAL_LIGHT_POINT;
    for (float x : {1.19f, 1.197f, 1.20f, 1.21f})
    {
        src.position[0] = light.m_Position.x = x;
        api->SetLight(0, light);
        lights->SubmitLights(&src, 1, 2, 3);
        api->ClearBuffers(true, true, 320, 240);
        api->MatrixMode(MATERIAL_MODEL_MATRIX(1));
        api->PushMatrix();
        api->Translate(0.2f, 0, 0);
        mesh->Draw();
        api->PopMatrix();
        CHECK(Pixel(api, 160, 120, 0, 0, 0));
        api->SwapBuffers();
    }
    src.position[0] = light.m_Position.x = 0.8f;

    // Rigid casters use the frustum tests. Only the red light is blocked.
    api->SetNumBoneWeights(0);
    api->MatrixMode(MATERIAL_MODEL);
    src.outerCos = -1;
    VulkanLightSource pair[] = {src, src};
    pair[1].position[0] = -0.8f;
    lights->SubmitLights(pair, 2, 2, 3);
    light.m_Type = MATERIAL_LIGHT_POINT;
    light.m_Color.Init(1, 0, 0);
    api->SetLight(0, light);
    light.m_Position.x = -0.8f;
    light.m_Color.Init(0, 1, 0);
    api->SetLight(1, light);
    api->ClearBuffers(true, true, 320, 240);
    mesh->Draw(0, 6);
    mesh->Draw(6, 6);
    unsigned char rgb[4]{};
    api->ReadPixels(160, 120, 1, 1, rgb, IMAGE_FORMAT_BGRA8888);
    CHECK(rgb[2] == 0 && rgb[1] > 210 && rgb[0] == 0);
    api->SwapBuffers();
    light.m_Type = MATERIAL_LIGHT_DISABLE;
    api->SetLight(0, light);
    api->SetLight(1, light);
    api->DestroyStaticMesh(mesh);
    puts("Independent lights, soft edges and animated self-shadow passed");
    return 0;
}

static int TestFog(IShaderAPI *api, IVulkanLights *lights)
{
    api->MatrixMode(MATERIAL_PROJECTION);
    api->PerspectiveX(90, 4.0 / 3.0, 1, 11);
    // At view depth 6, projected Z is 5.5. The plane at -3 covers half
    // the sight line. A second draw after disabling fog must stay clean.
    const struct
    {
        bool experimental, water;
        MaterialFogMode_t mode;
        float start, end;
        int r, g, b;
    } cases[] = {
        {true,  true,  MATERIAL_FOG_LINEAR, 4, 5, 18, 83, 91},
        {false, true,  MATERIAL_FOG_LINEAR, 4, 7, 109, 82, 61},
        {false, false, MATERIAL_FOG_LINEAR, 4, 7, 109, 82, 61},
        {false, true,  MATERIAL_FOG_LINEAR_BELOW_FOG_Z, 0, 5.5f, 109, 82, 61},
        {false, false, MATERIAL_FOG_LINEAR, 8, 10, 200, 81, 31}
    };
    for (const auto &test : cases)
    {
        api->ClearBuffers(true, true, 320, 240);
        if (test.experimental) lights->SubmitLights(nullptr, 0, 0, 0);
        if (test.water) api->SetFogZ(test.mode == MATERIAL_FOG_LINEAR ? 10 : -3);
        api->SceneFogMode(test.mode);
        api->SceneFogColor3ub(18, 83, 91);
        api->FogStart(test.start);
        api->FogEnd(test.end);
        Panel(api, -6, 200, 81, 31);
        api->SceneFogMode(MATERIAL_FOG_NONE);
        CHECK(Pixel(api, 160, 120, test.r, test.g, test.b));
        Panel(api, -2, 60, 170, 90);
        CHECK(Pixel(api, 160, 120, 60, 170, 90));
        api->SwapBuffers();
    }
    api->MatrixMode(MATERIAL_PROJECTION);
    api->LoadIdentity();
    puts("Range and water fog, post-process opt-in and HUD exclusion passed");
    return 0;
}

static int TestPostPasses()
{
    VulkanFrame f;
    f.draws.resize(4);
    for (auto &draw : f.draws)
    {
        draw.indexCount = 3;
        draw.state.width = 321;
        draw.state.height = 241;
        draw.state.perspective = true;
        draw.state.projectionX = draw.state.projectionY = 1;
    }
    f.draws[1].state.maxDepth = 0.3f; // viewmodel
    f.draws[2].state.perspective = false; // HUD
    f.draws[3].state.target = std::make_shared<VulkanTexture>(64, 64, 0);
    for (int mode = 0; mode < 8; ++mode)
    {
        CHECK(f.postBegin == SIZE_MAX && f.draws.size() == 4 && f.indices.empty() && f.vertices.empty());
        const bool ao = (mode & 2) != 0;
        const bool bloom = (mode & 4) != 0;
        VulkanPostProcess post(f, 321, 241, (mode & 1) != 0, ao ? 1.f : 0.f, bloom ? 0.5f : 0.f);
        if (!mode) { CHECK(f.postBegin == SIZE_MAX); continue; }
        CHECK(f.postBegin == 2 && f.indices.size() == 3 && f.vertices.size() == 3);
        CHECK(f.postScene->width == 321 && f.postScene->height == 241);
        const size_t first = ao ? 3 : 2;
        const auto &resolve = f.draws[first + (bloom ? 3 : 0)].state;
        CHECK(resolve.surface.waterFog[1] == (bloom ? 0.5f : 0.f));
        CHECK(resolve.textures[SecondBase] == f.bloom.back());
        for (size_t i = 0; i < f.bloom.size(); ++i)
        {
            if (!bloom) { CHECK(!f.bloom[i]); continue; }
            CHECK(f.bloom[i] && f.bloom[i]->postTarget && f.bloom[i]->width == 81 && f.bloom[i]->height == 61);
            const auto &pass = f.draws[first + i].state;
            CHECK(pass.surface.flags[3] == BloomExtractPass + i);
            CHECK(pass.textures[SecondBase] == (i ? f.bloom[i - 1] : nullptr));
        }
        CHECK(resolve.surface.flags[3] == ResolvePass && resolve.surface.flags[0] == (mode & 1));
        CHECK(resolve.textures[WaterRefraction] == f.postScene && resolve.textures[Mask] == f.occlusion);
        if (ao)
        {
            CHECK(f.draws[2].state.surface.flags[3] == OcclusionPass);
            CHECK(f.occlusion->width == 161 && f.occlusion->height == 121);
        }
    }
    CHECK(f.draws.size() == 4 && !f.draws[2].state.perspective && f.draws[3].state.target);
    f.composite = 1;
    VulkanPostProcess underwater(f, 321, 241, true, 1.f, 0.f);
    CHECK(f.postBegin == 2 && !f.occlusion && !f.bloom[0] && f.draws[2].state.surface.flags[3] == ResolvePass);
    puts("FXAA/SSAO/bloom routing, odd extents, repeated readback and HUD ordering passed");
    return 0;
}

static int TestWorld(IShaderAPI *api)
{
    float m[16]{};
    api->MatrixMode(MATERIAL_MODEL);
    api->LoadIdentity();
    api->Translate(3, 0, 0);
    api->GetMatrix(MATERIAL_MODEL, m);
    CHECK(Close(m[12], 3));
    api->PushMatrix();
    api->LoadIdentity();
    api->ScaleXY(2, 4);
    api->MultMatrixLocal(m);
    float t[16]{};
    api->GetMatrix(MATERIAL_MODEL, t);
    CHECK(Close(t[12], 6) && Close(t[5], 4));
    api->LoadIdentity();
    api->ScaleXY(2, 4);
    api->MultMatrix(m);
    api->GetMatrix(MATERIAL_MODEL, t);
    CHECK(Close(t[12], 3));
    api->PopMatrix();
    api->GetMatrix(MATERIAL_MODEL, t);
    CHECK(!memcmp(m, t, sizeof(m)));
    api->LoadIdentity();

    // Same view construction as CRender::SetViewMatrix: +X forward, +Z up.
    api->MatrixMode(MATERIAL_VIEW);
    api->Rotate(-90, 1, 0, 0);
    api->Rotate(90, 0, 0, 1);
    api->Translate(-100, -20, -8);
    float eye[3];
    api->GetWorldSpaceCameraPosition(eye);
    CHECK(Close(eye[0], 100) && Close(eye[1], 20) && Close(eye[2], 8));
    api->MatrixMode(MATERIAL_TEXTURE0);
    api->LoadCameraToWorld();
    api->GetMatrix(MATERIAL_TEXTURE0, m);
    CHECK(Close(m[12], 0) && Close(m[13], 0) && Close(m[14], 0));
    api->LoadIdentity();
    api->MatrixMode(MATERIAL_PROJECTION);
    api->PerspectiveX(90, 4.0 / 3.0, 1, 50);
    api->GetMatrix(MATERIAL_PROJECTION, m);
    CHECK(Close(m[0], 1) && Close(m[5], 4.f / 3) && Close(m[11], -1));
    api->ClearColor3ub(9, 10, 11);
    api->ClearBuffers(true, true, 320, 240);

    // Reproduce BSP submission: a persistent, vertex-only mesh with an
    // independent visible index list. Transform it twice before a single submit.
    auto wall = api->CreateStaticMesh(VertexFormat_t(VERTEX_POSITION | VERTEX_COLOR), false);
    CMeshBuilder b;
    b.Begin(wall, MATERIAL_HETEROGENOUS, 4, 0);
    for (int j = 0; j < 4; ++j)
    {
        b.Position3f(110, 20 + (j < 2 ? 2 : -2), 8 + (j == 0 || j == 3 ? 2 : -2));
        b.Color3ub(224, 120, 32);
        b.AdvanceVertex();
    }
    b.End();
    api->MatrixMode(MATERIAL_MODEL);
    for (int j = 0; j < 2; ++j)
    {
        api->PushMatrix();
        api->Translate(0, j ? -5 : 5, 0);
        b.Begin(api->GetDynamicMesh(nullptr, false, wall, nullptr), MATERIAL_TRIANGLES, 0, 6);
        for (auto index : {0, 1, 2, 0, 2, 3}) b.FastIndex(index);
        b.End(false, true);
        api->PopMatrix();
    }
    api->DestroyStaticMesh(wall);
    api->MatrixMode(MATERIAL_VIEW);
    api->LoadIdentity();
    api->MatrixMode(MATERIAL_PROJECTION);
    api->LoadIdentity();
    CHECK(Pixel(api, 80, 120, 224, 120, 32));
    CHECK(Pixel(api, 240, 120, 224, 120, 32));
    CHECK(Pixel(api, 160, 120, 9, 10, 11));

    api->ClearBuffers(true, true, 320, 240);
    Panel(api, 0.2f, 250, 10, 20);
    Panel(api, 0.8f, 5, 6, 250);
    CHECK(Pixel(api, 160, 120, 250, 10, 20));
    api->ClearBuffers(false, true, 320, 240);
    CHECK(Pixel(api, 160, 120, 250, 10, 20));
    Panel(api, 0.8f, 5, 6, 250);
    Panel(api, 0.4f, 40, 200, 40);
    CHECK(Pixel(api, 160, 120, 40, 200, 40));
    api->ClearBuffers(true, false, 320, 240);
    Panel(api, 0.7f, 255, 0, 0);
    CHECK(Pixel(api, 160, 120, 9, 10, 11));
    api->ForceDepthFuncEquals(true);
    Panel(api, 0.3f, 205, 0, 0);
    CHECK(Pixel(api, 160, 120, 9, 10, 11));
    Panel(api, 0.4f, 20, 30, 40);
    api->ForceDepthFuncEquals(false);
    CHECK(Pixel(api, 160, 120, 20, 30, 40));
    api->DepthRange(0, 0.25f);
    Panel(api, 0.9f, 1, 2, 3);
    api->DepthRange(0, 1);
    CHECK(Pixel(api, 160, 120, 1, 2, 3));
    api->OverrideDepthEnable(true, false);
    Panel(api, 0.96f, 70, 80, 90);
    api->OverrideDepthEnable(false, true);
    CHECK(Pixel(api, 160, 120, 70, 80, 90));

    api->ClearBuffers(true, true, 320, 240);
    api->Viewport(0, 0, 160, 240);
    api->MatrixMode(MATERIAL_PROJECTION);
    api->Ortho(-1, -1, 1, 1, 0, 10);
    Panel(api, -5, 12, 34, 56);
    api->MatrixMode(MATERIAL_PROJECTION);
    api->LoadIdentity();
    api->Viewport(0, 0, 320, 240);
    CHECK(Pixel(api, 80, 120, 12, 34, 56));
    CHECK(Pixel(api, 160, 120, 9, 10, 11));
    api->SwapBuffers();
    puts("MVP, BSP-style submission, viewport and depth checks passed");
    return 0;
}

static void DrawDemo(IShaderAPI *api)
{
    CMeshBuilder b;
    b.Begin(api->GetDynamicMesh(nullptr), MATERIAL_TRIANGLES, 1);
    Vertex(b, 0, 0.65f, 255, 115, 20);
    Vertex(b, 0.65f, -0.6f, 38, 204, 255);
    Vertex(b, -0.65f, -0.6f, 77, 38, 242);
    b.End(false, true);
}

int main(int argc, char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    auto module = LoadLibraryA(FRAME_API_DLL ".dll");
    CHECK(module);
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, CREATEINTERFACE_PROCNAME));
    CHECK(factory);
    auto api = static_cast<IShaderAPI *>(factory(SHADERAPI_INTERFACE_VERSION, nullptr));
    auto config = static_cast<IMaterialSystemHardwareConfig *>(factory(MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, nullptr));
    CHECK(config && !strcmp(config->GetShaderDLLName(), FRAME_API_DLL));
    CHECK(api && config && factory(SHADERSHADOW_INTERFACE_VERSION, nullptr));
    auto device = static_cast<IShaderDevice *>(factory(SHADER_DEVICE_INTERFACE_VERSION, nullptr));
    CHECK(device && factory(SHADER_DEVICE_MGR_INTERFACE_VERSION, nullptr));
    auto stats = static_cast<IMaterialSystemStats *>(factory(MATERIAL_SYSTEM_STATS_INTERFACE_VERSION, nullptr));
    CHECK(stats);
    HWND window = CreateWindowA("STATIC", FRAME_API_NAME " smoke", WS_POPUP, 0, 0, 320, 240,
                                nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
    CHECK(window);
    puts("Checking rejection of invalid adapter -1");
    CHECK(!api->Init(nullptr, nullptr, -1, 0));
    CHECK(api->Init(nullptr, nullptr, 0, 0));
    CHECK(api->GetDisplayAdapterCount() > 0 && api->GetModeCount(0) > 0);
    Material3DDriverInfo_t driver{};
    api->Get3DDriverInfo(driver);
    printf("GPU: %s\n", driver.m_pDriverDescription);
    MaterialVideoMode_t mode{};
    api->GetModeInfo(0, 0, mode);
    CHECK(mode.m_Width && mode.m_Height);
    CHECK(!api->SetMode(nullptr, mode, MATERIAL_VIDEO_MODE_WINDOWED));
    CHECK(api->SetMode(window, mode, MATERIAL_VIDEO_MODE_WINDOWED));
    CHECK(config->GetFrameBufferColorDepth() == 4 && api->GetBackBufferFormat() == IMAGE_FORMAT_BGRA8888);
#ifdef SHADERAPIDX12
    CHECK(GetModuleHandleA("d3d12.dll") && GetModuleHandleA("dxgi.dll"));
    CHECK(!GetModuleHandleA("d3d9on12.dll") && !GetModuleHandleA("shaderapidx9.dll") &&
          !GetModuleHandleA("shaderapivulkan.dll"));
#endif
    CHECK(TestTextures(api) == 0);
    CHECK(TestSRGBReads(api) == 0);
    CHECK(config->MaximumAnisotropicLevel() >= 1);
    if (config->SupportsCompressedTextures())
    {
        CHECK(TestCompressedTextures(api) == 0);
        // Recreate the same mip chains with a request beyond the device limit.
        // Constant UVs must still resolve to the original top-level BC block.
        api->SetAnisotropicLevel(config->MaximumAnisotropicLevel() + 1);
        CHECK(TestCompressedTextures(api) == 0);
        api->SetAnisotropicLevel(1);
    }
    CHECK(TestLayers(api) == 0);
    CHECK(TestStudioSurface(api) == 0);
    CHECK(TestSkinning(api) == 0);
    CHECK(TestSkinnedLighting(api) == 0);
    CHECK(TestSceneTexture(api) == 0);
    CHECK(TestFramebufferCopy(api) == 0);
    auto lights = static_cast<IVulkanLights *>(factory(VULKAN_LIGHTS_VERSION, nullptr));
    CHECK(TestLighting(api, lights) == 0);
    CHECK(TestShadowMaps(api, lights) == 0);
    CHECK(TestFog(api, lights) == 0);
    CHECK(TestPostPasses() == 0);
    CHECK(TestMeshes(api) == 0);
    stats->BeginFrame();
    CHECK(TestWorld(api) == 0);
    CHECK(stats->CountedStatInFrame(MATERIAL_SYSTEM_STATS_NUM_PRIMITIVES) > 0);
    stats->EndFrame();
    for (int i = 0; i < 12; ++i)
    {
        if (i == 6)
            CHECK(SetWindowPos(window, nullptr, 0, 0, 480, 270, SWP_NOZORDER | SWP_NOACTIVATE));
        api->ClearColor3ub(12, 24, 32 + i);
        api->ClearBuffers(true, false, 0, 0);
        DrawDemo(api);
        api->SwapBuffers();
        CHECK(api->IsUsingGraphics());
        int w, h;
        api->GetBackBufferDimensions(w, h);
        CHECK(w == (i < 6 ? 320 : 480) && h == (i < 6 ? 240 : 270));
    }
    int left, top, width, height;
    api->GetViewport(left, top, width, height);
    CHECK(!left && !top && width == 480 && height == 270);
    CHECK(api->SetMode(window, mode, MATERIAL_VIDEO_MODE_WINDOWED));
    CHECK(device->GetCurrentAdapter() == 0);
    device->ReleaseResources();
    CHECK(!device->IsUsingGraphics());
    device->ReacquireResources();
    CHECK(device->IsUsingGraphics());
    DrawDemo(api);
    device->Present();
    CHECK(api->IsUsingGraphics());
    if (argc > 1 && !strcmp(argv[1], "--show"))
    {
        SetWindowLongA(window, GWL_STYLE, WS_OVERLAPPEDWINDOW);
        SetWindowPos(window, nullptr, 100, 100, 800, 600, SWP_FRAMECHANGED | SWP_NOZORDER);
        ShowWindow(window, SW_SHOWNORMAL);
        while (IsWindow(window))
        {
            MSG message;
            while (PeekMessage(&message, nullptr, 0, 0, PM_REMOVE))
            {
                if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE)
                    PostMessage(window, WM_CLOSE, 0, 0);
                DispatchMessage(&message);
            }
            if (IsWindow(window) && !IsIconic(window))
            {
                DrawDemo(api);
                api->SwapBuffers();
                CHECK(api->IsUsingGraphics());
            }
            else if (IsWindow(window))
                WaitMessage();
        }
    }
    api->Shutdown();
    CHECK(!api->IsUsingGraphics());
    if (IsWindow(window)) DestroyWindow(window);
    FreeLibrary(module);
    puts(FRAME_API_NAME " smoke passed: texture and lightmap sampling, indexed draws, resize and mode reset");
    return 0;
}
