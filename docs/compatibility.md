# Compatibility and architecture status

## ABI and COM contract

The exported entry points use the standard declarations in the Wine SDK's D3D12/DXGI headers, which preserve the Microsoft API signatures and COM ABI. Implemented interfaces expose the correct supported `QueryInterface` identities and method ordering. Unsupported slots return `E_NOTIMPL` or a documented unsupported result; they do not return success as placeholders.

The ABI contracts are documented by Microsoft's [D3D12CreateDevice](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-d3d12createdevice), [CreateDXGIFactory1](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-createdxgifactory1), [IDXGIFactory1::EnumAdapters1](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgifactory1-enumadapters1), and [IDXGIAdapter1::GetDesc1](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgiadapter1-getdesc1) pages.

## Implemented behavior

- `CreateDXGIFactory1` creates the implemented `IDXGIFactory1` COM object.
- `EnumAdapters` and `EnumAdapters1` enumerate PCI DRM render nodes and report `DXGI_ERROR_NOT_FOUND` after the last adapter. Null output pointers return the appropriate invalid-call result.
- Adapter descriptions report PCI vendor/device IDs and a LUID derived from the PCI location. Dedicated VRAM is reported as zero because the common DRM render-node interface does not provide a portable memory-size query.
- `D3D12CreateDevice` accepts only minimum feature level 11.0 and currently creates a device only for an accessible `amdgpu` adapter. It opens the DRM render node and initializes libdrm_amdgpu before returning the implemented base device COM object. A null device output probes whether that bootstrap would succeed and returns `S_FALSE` on success. Other vendors return `DXGI_ERROR_UNSUPPORTED`.
- On AMD's `amdgpu` driver, `CreateCommandQueue` creates an `amdgpu_cs_ctx_create2` kernel context for a normal-priority direct queue. The queue supports standard COM identity, `GetDevice`, and `GetDesc`.
- `CreateCommandAllocator` and `CreateCommandList` support direct lists. Allocator `Reset`, list `GetType`, `GetDevice`, `Close`, and `Reset` implement the empty-list lifecycle. A newly created list is open; allocator reset is rejected while a list using it remains open. `ExecuteCommandLists` accepts a non-null array of closed, untouched empty lists as a no-op.
- Device COM identity, node count, adapter LUID, and the initial removed reason are implemented. Rendering methods are unsupported.

## GPU access model

libdrm is used for discovery and standard DRM device metadata. The runtime opens `/dev/dri/renderD*` directly. No Vulkan loader, Vulkan ICD, OpenGL context, DXVK, VKD3D, or VKD3D-Proton is used.

DRM render nodes do not provide one portable command-submission API shared across vendors. The first native execution context uses libdrm_amdgpu and the AMDGPU kernel UAPI. It does not yet submit command buffers. Intel i915/xe and NVIDIA have separate interfaces and are not implemented. Those command buffers, memory models, synchronization rules, and shader paths are required before rendering.

## Wine and `.exe` launcher

The Qt launcher starts `.exe` files using Wine as a PE/Win32 loader and sets an isolated `WINEPREFIX`. CMake builds Wine builtin `d3d12.dll.so` and `dxgi.dll.so` modules from local `.spec` export declarations. They expose only `D3D12CreateDevice` (ordinal 101) and `CreateDXGIFactory1`. Wine's D3D9/10/11 and D3D12Core modules are disabled. If the custom builtins are absent, all Wine D3D/DXGI modules are disabled so there is no silent fallback to a graphics translation backend.

General installers and non-Direct3D programs can run. Programs importing other D3D12 or DXGI exports fail because those exports and the rendering features they need are not implemented. Loading the two implemented exports through Wine does not make D3D12 games render.

## Not implemented

- Additional Wine builtin exports, including `CreateDXGIFactory2`, and module-level Wine conformance tests.
- Direct command-buffer submission and completion signaling through AMDGPU.
- D3D12 command recording, command-buffer storage, and execution of non-empty command lists.
- Native command queue implementations for Intel i915/xe and NVIDIA.
- Resource allocation, heaps, descriptors, residency, and copy operations.
- Root signatures, pipeline state, and HLSL/DXIL shader execution.
- Fences, queries, synchronization, presentation, outputs, and DXGI swap chains.
- Device removal detection and adapter hot-plug refresh.

## Planned modules

1. AMDGPU command-buffer allocation, submission, and completion tests on hardware.
2. GPU memory/resource model and descriptor heaps.
3. Shader pipeline and DXIL support.
4. Display integration and DXGI swap chain.
5. Additional vendor UAPI backends and compatibility coverage.

Each module needs tests that exercise its API contract and, where required, hardware behavior. The current GPU detection test only checks whether DXGI sees a DRM render node; it does not imply D3D12 rendering compatibility.
