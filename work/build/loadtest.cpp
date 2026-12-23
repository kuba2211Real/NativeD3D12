#define CINTERFACE
#define INITGUID
#include <windows.h>
#include <dxgi1_6.h>
#include <cstdio>
int main() {
    HMODULE module = LoadLibraryA("dxgi.dll");
    if (!module) { std::printf("LoadLibrary failed %lu\n", GetLastError()); return 1; }
    auto create = reinterpret_cast<HRESULT (WINAPI *)(REFIID, void **)>(GetProcAddress(module, "CreateDXGIFactory1"));
    if (!create) { std::printf("GetProcAddress failed %lu\n", GetLastError()); return 2; }
    IDXGIFactory1 *factory = nullptr;
    HRESULT result = create(IID_IDXGIFactory1, reinterpret_cast<void **>(&factory));
    std::printf("CreateDXGIFactory1 returned 0x%08lx, object %p\n", static_cast<unsigned long>(result), factory);
    if (factory) factory->lpVtbl->Release(factory);
    return result == S_OK && factory ? 0 : 3;
}
