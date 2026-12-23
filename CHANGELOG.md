# Changelog

## 0.1.0 — experimental

- Added D3D12 and DXGI ABI entry points using the platform SDK declarations.
- Added PCI DRM render-node enumeration and an AMDGPU-backed device bootstrap.
- Added AMD direct-queue context creation and the empty command-list lifecycle.
- Added Wine builtin modules for the currently implemented exports and a Qt launcher for `.exe` files.
- Added an Arch/CachyOS `PKGBUILD` for building and installing from source.
- Added COM, adapter enumeration, device, and queue tests.

Rendering, non-empty command submission, resources, synchronization, shaders, and swap chains are not implemented. Hardware-dependent tests require an accessible `/dev/dri/renderD*` node and were skipped in the development container.
