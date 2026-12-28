#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef ARRAYSIZE
#include <cstdio>
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "shaderapi.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "Failed: %s (line %d)\n", #test, __LINE__); return 1; } } while (0)

int main(int argc, char **argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    auto module = LoadLibraryA("shaderapivulkan.dll");
    CHECK(module);
    auto factory = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, CREATEINTERFACE_PROCNAME));
    CHECK(factory);
    auto api = static_cast<IShaderAPI *>(factory(SHADERAPI_INTERFACE_VERSION, nullptr));
    auto config = static_cast<IMaterialSystemHardwareConfig *>(factory(MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, nullptr));
    CHECK(api && config && factory(SHADERSHADOW_INTERFACE_VERSION, nullptr));
    HWND window = CreateWindowA("STATIC", "Vulkan smoke", WS_POPUP, 0, 0, 320, 240,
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
    for (int i = 0; i < 12; ++i)
    {
        if (i == 6)
            CHECK(SetWindowPos(window, nullptr, 0, 0, 480, 270, SWP_NOZORDER | SWP_NOACTIVATE));
        api->ClearColor3ub(12, 24, 32 + i);
        api->ClearBuffers(true, false, 0, 0);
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
    api->SwapBuffers();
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
    puts("Vulkan smoke passed: 13 frames, resize and mode reset");
    return 0;
}
