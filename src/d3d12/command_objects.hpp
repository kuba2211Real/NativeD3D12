#pragma once

#include "abi/abi.hpp"

namespace natived3d12::d3d12 {

HRESULT make_command_allocator(ID3D12Device *device,
                               D3D12_COMMAND_LIST_TYPE type,
                               REFIID iid,
                               void **allocator) noexcept;

HRESULT make_command_list(ID3D12Device *device,
                          UINT node_mask,
                          D3D12_COMMAND_LIST_TYPE type,
                          ID3D12CommandAllocator *allocator,
                          ID3D12PipelineState *initial_state,
                          REFIID iid,
                          void **command_list) noexcept;

bool is_empty_closed_command_list(ID3D12CommandList *command_list) noexcept;

} // namespace natived3d12::d3d12
