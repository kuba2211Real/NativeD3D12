#pragma once

#include "backend/drm_runtime.hpp"

#include <memory>

namespace natived3d12::dxgi {

IDXGIAdapter1 *make_adapter(std::shared_ptr<backend::DrmRuntime> context,
                            uint32_t adapter_index,
                            IDXGIFactory1 *parent) noexcept;

} // namespace natived3d12::dxgi
