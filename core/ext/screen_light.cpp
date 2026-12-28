#include "screen_light.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi1_6.h>

int screen_light(int x, int y, float *peak) {
    *peak = 0;
    HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    typedef HRESULT(WINAPI * Create)(REFIID, void **);
    const Create create = dxgi ? (Create) (void *) GetProcAddress(dxgi, "CreateDXGIFactory1") : nullptr;
    IDXGIFactory1 *factory = nullptr;
    int result = SCREEN_UNKNOWN;
    if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), (void **) &factory))) {
        IDXGIAdapter1 *card;
        for (UINT i = 0; result == SCREEN_UNKNOWN && factory->EnumAdapters1(i, &card) == S_OK; i++) {
            IDXGIOutput *output;
            for (UINT k = 0; result == SCREEN_UNKNOWN && card->EnumOutputs(k, &output) == S_OK; k++) {
                IDXGIOutput6 *screen;
                DXGI_OUTPUT_DESC1 d;
                if (SUCCEEDED(output->QueryInterface(__uuidof(IDXGIOutput6), (void **) &screen))) {
                    if (SUCCEEDED(screen->GetDesc1(&d)) && x >= d.DesktopCoordinates.left && x < d.DesktopCoordinates.right &&
                        y >= d.DesktopCoordinates.top && y < d.DesktopCoordinates.bottom) {
                        result = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 ? SCREEN_HDR : SCREEN_SDR;
                        *peak = d.MaxLuminance;
                    }
                    screen->Release();
                }
                output->Release();
            }
            card->Release();
        }
        factory->Release();
    }
    if (dxgi) FreeLibrary(dxgi);
    return result;
}
