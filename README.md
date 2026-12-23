# NativeD3D12 (UNTESTED)

NativeD3D12 is an independent Linux implementation project for the Microsoft Direct3D 12 and DXGI COM APIs. The target is CachyOS/x86_64, with eventual NVIDIA, AMD, and Intel support.

The graphics backend is Linux DRM. The runtime contains no Vulkan or OpenGL backend and does not use VKD3D, DXVK, or VKD3D-Proton. Wine is used by the desktop launcher only to load and run PE/Win32 executables. The launcher routes supported D3D12/DXGI exports to NativeD3D12 and disables Wine's other D3D implementations, so a program cannot silently fall back to a translation backend.

## Current milestone

Implemented now:

- Public D3D12 and DXGI ABI declarations from Wine's SDK headers, with standard interface IDs, calling conventions, signatures, and COM vtable ordering.
- `CreateDXGIFactory1`, `IDXGIFactory1::EnumAdapters[1]`, and `IDXGIAdapter[1]` COM identity and description queries.
- Adapter discovery through libdrm render nodes for PCI devices, with PCI vendor/device IDs and stable PCI-location LUIDs.
- `D3D12CreateDevice` returns the implemented base `ID3D12Device` COM object for an accessible AMDGPU adapter. The currently accepted minimum feature level is 11.0; this is device bring-up, not a feature-level rendering claim.
- On AMD's `amdgpu` kernel driver, `CreateCommandQueue` can create a real kernel GPU execution context for a normal-priority direct queue. Queue COM identity, `GetDevice`, and `GetDesc` are implemented.
- Direct command allocator/list COM objects support creation, `GetDevice`, `GetType`, close, and reset lifecycle checks. An untouched, closed empty list is accepted by `ExecuteCommandLists` as a no-op; command recording and GPU work are not implemented.
- Wine builtin modules exposing the implemented `D3D12CreateDevice` and `CreateDXGIFactory1` exports, plus a Qt GUI launcher that stores `.exe` files and starts programs or installers with Wine.
- CTest cases for factory/adapter COM behavior, adapter enumeration, GPU-independent command-object lifecycle, plus device, queue, and GPU-detection checks that require DRM access.

This is not yet a D3D12 renderer. A successful `D3D12CreateDevice` proves that the selected AMDGPU render node can be opened and initialized. An AMD direct queue creates a real amdgpu kernel context. It does not claim that feature level 11.0 rendering is implemented. Non-empty command-list submission, command recording, resources, descriptors, synchronization, shaders, and swap chains remain unsupported, so D3D12 games will not render yet. NVIDIA devices are enumerated, but device creation is unsupported until a native NVIDIA UAPI backend exists. The GUI uses the NativeD3D12 Wine builtins when installed and disables Wine's D3D9/10/11 and D3D12Core implementations. Those modules export only the two listed entry points; other imports fail rather than falling back to VKD3D or DXVK.

Read [the compatibility notes](docs/compatibility.md) for precise limitations and the vendor backend plan.

## Build on CachyOS

Install the compiler, CMake, libdrm, Wine development headers, and Qt 6 Widgets:

```sh
sudo pacman -S --needed base-devel cmake pkgconf libdrm wine qt6-base
```

Configure and build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Install the runtime, launcher, and desktop entry:

```sh
sudo cmake --install build
```

On CachyOS or Arch Linux, the repository also includes a `PKGBUILD`. From the project directory, build and install the package with:

```sh
makepkg -si
```

The package installs the same runtime, launcher, and desktop entry as the CMake install step. It does not include a prebuilt binary; `makepkg` builds it on the target system.

Then start `natived3d12-launcher` from the application menu or terminal. Wine must be installed to launch `.exe` files. The first run can initialize the launcher's default Wine prefix automatically.

## ABI references

The API entry points and COM interfaces follow the Microsoft declarations and contracts: [D3D12CreateDevice](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-d3d12createdevice), [CreateDXGIFactory1](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-createdxgifactory1), [IDXGIFactory1::EnumAdapters1](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgifactory1-enumadapters1), and [IDXGIAdapter1::GetDesc1](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgiadapter1-getdesc1). Wine headers are used as the available Linux declaration set; no Wine graphics implementation is linked into the runtime.
