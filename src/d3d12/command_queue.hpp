#pragma once

#include "abi/abi.hpp"

#include <memory>

namespace natived3d12::backend {
class DrmQueueContext;
}

namespace natived3d12::d3d12 {

HRESULT make_command_queue(ID3D12Device *device,
                           std::shared_ptr<backend::DrmQueueContext> backend_context,
                           const D3D12_COMMAND_QUEUE_DESC &description,
                           REFIID iid,
                           void **queue) noexcept;

} // namespace natived3d12::d3d12
