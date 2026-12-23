#include "d3d12/command_objects.hpp"

#include <atomic>
#include <mutex>
#include <new>
#include <tuple>

namespace natived3d12::d3d12 {
namespace {

struct AllocatorObject {
    ID3D12CommandAllocator iface{};
    std::atomic<ULONG> references{1};
    std::atomic<UINT> open_lists{0};
    ID3D12Device *device = nullptr;
    D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT;
};

struct CommandListObject {
    ID3D12GraphicsCommandList iface{};
    std::atomic<ULONG> references{1};
    std::mutex mutex;
    ID3D12Device *device = nullptr;
    AllocatorObject *allocator = nullptr;
    D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    bool closed = false;
    bool contains_unsupported_commands = false;
};

AllocatorObject *allocator_owner(ID3D12CommandAllocator *iface) noexcept {
    return reinterpret_cast<AllocatorObject *>(iface);
}

CommandListObject *list_owner(ID3D12GraphicsCommandList *iface) noexcept {
    return reinterpret_cast<CommandListObject *>(iface);
}

HRESULT STDMETHODCALLTYPE allocator_query_interface(ID3D12CommandAllocator *iface,
                                                       REFIID iid,
                                                       void **object) noexcept {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) &&
        !abi::equal_guid(iid, IID_ID3D12Object) &&
        !abi::equal_guid(iid, IID_ID3D12DeviceChild) &&
        !abi::equal_guid(iid, IID_ID3D12Pageable) &&
        !abi::equal_guid(iid, IID_ID3D12CommandAllocator)) {
        return E_NOINTERFACE;
    }
    *object = iface;
    iface->lpVtbl->AddRef(iface);
    return S_OK;
}

ULONG STDMETHODCALLTYPE allocator_add_ref(ID3D12CommandAllocator *iface) noexcept {
    return allocator_owner(iface)->references.fetch_add(1, std::memory_order_relaxed) + 1;
}

ULONG STDMETHODCALLTYPE allocator_release(ID3D12CommandAllocator *iface) noexcept {
    AllocatorObject *allocator = allocator_owner(iface);
    const ULONG remaining = allocator->references.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        allocator->device->lpVtbl->Release(allocator->device);
        delete allocator;
    }
    return remaining;
}

HRESULT STDMETHODCALLTYPE allocator_get_device(ID3D12CommandAllocator *iface,
                                                 REFIID iid,
                                                 void **device) noexcept {
    if (!device) return E_POINTER;
    *device = nullptr;
    ID3D12Device *parent = allocator_owner(iface)->device;
    return parent->lpVtbl->QueryInterface(parent, iid, device);
}

HRESULT STDMETHODCALLTYPE allocator_reset(ID3D12CommandAllocator *iface) noexcept {
    return allocator_owner(iface)->open_lists.load(std::memory_order_acquire) == 0
               ? S_OK : E_FAIL;
}

#define NOTIMPL_ALLOCATOR_SLOT(name) \
    abi::NotImplementedSlot<decltype(ID3D12CommandAllocatorVtbl::name)>::invoke

ID3D12CommandAllocatorVtbl allocator_vtable{
    .QueryInterface = allocator_query_interface,
    .AddRef = allocator_add_ref,
    .Release = allocator_release,
    .GetPrivateData = NOTIMPL_ALLOCATOR_SLOT(GetPrivateData),
    .SetPrivateData = NOTIMPL_ALLOCATOR_SLOT(SetPrivateData),
    .SetPrivateDataInterface = NOTIMPL_ALLOCATOR_SLOT(SetPrivateDataInterface),
    .SetName = NOTIMPL_ALLOCATOR_SLOT(SetName),
    .GetDevice = allocator_get_device,
    .Reset = allocator_reset,
};

#undef NOTIMPL_ALLOCATOR_SLOT

HRESULT STDMETHODCALLTYPE list_query_interface(ID3D12GraphicsCommandList *iface,
                                                 REFIID iid,
                                                 void **object) noexcept {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) &&
        !abi::equal_guid(iid, IID_ID3D12Object) &&
        !abi::equal_guid(iid, IID_ID3D12DeviceChild) &&
        !abi::equal_guid(iid, IID_ID3D12CommandList) &&
        !abi::equal_guid(iid, IID_ID3D12GraphicsCommandList)) {
        return E_NOINTERFACE;
    }
    *object = iface;
    iface->lpVtbl->AddRef(iface);
    return S_OK;
}

ULONG STDMETHODCALLTYPE list_add_ref(ID3D12GraphicsCommandList *iface) noexcept {
    return list_owner(iface)->references.fetch_add(1, std::memory_order_relaxed) + 1;
}

ULONG STDMETHODCALLTYPE list_release(ID3D12GraphicsCommandList *iface) noexcept {
    CommandListObject *list = list_owner(iface);
    const ULONG remaining = list->references.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        if (!list->closed) {
            list->allocator->open_lists.fetch_sub(1, std::memory_order_acq_rel);
        }
        list->allocator->iface.lpVtbl->Release(&list->allocator->iface);
        list->device->lpVtbl->Release(list->device);
        delete list;
    }
    return remaining;
}

HRESULT STDMETHODCALLTYPE list_get_device(ID3D12GraphicsCommandList *iface,
                                            REFIID iid,
                                            void **device) noexcept {
    if (!device) return E_POINTER;
    *device = nullptr;
    ID3D12Device *parent = list_owner(iface)->device;
    return parent->lpVtbl->QueryInterface(parent, iid, device);
}

D3D12_COMMAND_LIST_TYPE STDMETHODCALLTYPE list_get_type(
    ID3D12GraphicsCommandList *iface) noexcept {
    return list_owner(iface)->type;
}

HRESULT STDMETHODCALLTYPE list_close(ID3D12GraphicsCommandList *iface) noexcept {
    CommandListObject *list = list_owner(iface);
    std::lock_guard lock(list->mutex);
    if (list->closed) return E_FAIL;
    list->closed = true;
    list->allocator->open_lists.fetch_sub(1, std::memory_order_acq_rel);
    return list->contains_unsupported_commands ? E_NOTIMPL : S_OK;
}

HRESULT STDMETHODCALLTYPE list_reset(ID3D12GraphicsCommandList *iface,
                                      ID3D12CommandAllocator *allocator_iface,
                                      ID3D12PipelineState *initial_state) noexcept {
    if (!allocator_iface) return E_INVALIDARG;
    if (initial_state) return E_NOTIMPL;
    CommandListObject *list = list_owner(iface);
    std::lock_guard lock(list->mutex);
    if (!list->closed) return E_FAIL;
    auto *allocator = allocator_owner(allocator_iface);
    if (allocator_iface->lpVtbl != &allocator_vtable || allocator->type != list->type)
        return DXGI_ERROR_UNSUPPORTED;

    allocator_iface->lpVtbl->AddRef(allocator_iface);
    allocator->open_lists.fetch_add(1, std::memory_order_acq_rel);
    list->allocator->iface.lpVtbl->Release(&list->allocator->iface);
    list->allocator = allocator;
    list->contains_unsupported_commands = false;
    list->closed = false;
    return S_OK;
}

void list_mark_unsupported(ID3D12GraphicsCommandList *iface) noexcept {
    CommandListObject *list = list_owner(iface);
    std::lock_guard lock(list->mutex);
    list->contains_unsupported_commands = true;
}

template <typename FunctionPointer>
struct UnsupportedCommandListSlot;

template <typename Return, typename... Args>
struct UnsupportedCommandListSlot<Return (STDMETHODCALLTYPE *)(Args...)> {
    static Return STDMETHODCALLTYPE invoke(Args... args) noexcept {
        if constexpr (sizeof...(Args) > 0) {
            auto arguments = std::forward_as_tuple(args...);
            list_mark_unsupported(std::get<0>(arguments));
        }
        if constexpr (std::is_same_v<Return, HRESULT>) {
            return E_NOTIMPL;
        } else if constexpr (!std::is_void_v<Return>) {
            return Return{};
        }
    }
};

#define UNSUPPORTED_LIST_SLOT(name) \
    UnsupportedCommandListSlot<decltype(ID3D12GraphicsCommandListVtbl::name)>::invoke

ID3D12GraphicsCommandListVtbl command_list_vtable{
    .QueryInterface = list_query_interface,
    .AddRef = list_add_ref,
    .Release = list_release,
    .GetPrivateData = UNSUPPORTED_LIST_SLOT(GetPrivateData),
    .SetPrivateData = UNSUPPORTED_LIST_SLOT(SetPrivateData),
    .SetPrivateDataInterface = UNSUPPORTED_LIST_SLOT(SetPrivateDataInterface),
    .SetName = UNSUPPORTED_LIST_SLOT(SetName),
    .GetDevice = list_get_device,
    .GetType = list_get_type,
    .Close = list_close,
    .Reset = list_reset,
    .ClearState = UNSUPPORTED_LIST_SLOT(ClearState),
    .DrawInstanced = UNSUPPORTED_LIST_SLOT(DrawInstanced),
    .DrawIndexedInstanced = UNSUPPORTED_LIST_SLOT(DrawIndexedInstanced),
    .Dispatch = UNSUPPORTED_LIST_SLOT(Dispatch),
    .CopyBufferRegion = UNSUPPORTED_LIST_SLOT(CopyBufferRegion),
    .CopyTextureRegion = UNSUPPORTED_LIST_SLOT(CopyTextureRegion),
    .CopyResource = UNSUPPORTED_LIST_SLOT(CopyResource),
    .CopyTiles = UNSUPPORTED_LIST_SLOT(CopyTiles),
    .ResolveSubresource = UNSUPPORTED_LIST_SLOT(ResolveSubresource),
    .IASetPrimitiveTopology = UNSUPPORTED_LIST_SLOT(IASetPrimitiveTopology),
    .RSSetViewports = UNSUPPORTED_LIST_SLOT(RSSetViewports),
    .RSSetScissorRects = UNSUPPORTED_LIST_SLOT(RSSetScissorRects),
    .OMSetBlendFactor = UNSUPPORTED_LIST_SLOT(OMSetBlendFactor),
    .OMSetStencilRef = UNSUPPORTED_LIST_SLOT(OMSetStencilRef),
    .SetPipelineState = UNSUPPORTED_LIST_SLOT(SetPipelineState),
    .ResourceBarrier = UNSUPPORTED_LIST_SLOT(ResourceBarrier),
    .ExecuteBundle = UNSUPPORTED_LIST_SLOT(ExecuteBundle),
    .SetDescriptorHeaps = UNSUPPORTED_LIST_SLOT(SetDescriptorHeaps),
    .SetComputeRootSignature = UNSUPPORTED_LIST_SLOT(SetComputeRootSignature),
    .SetGraphicsRootSignature = UNSUPPORTED_LIST_SLOT(SetGraphicsRootSignature),
    .SetComputeRootDescriptorTable = UNSUPPORTED_LIST_SLOT(SetComputeRootDescriptorTable),
    .SetGraphicsRootDescriptorTable = UNSUPPORTED_LIST_SLOT(SetGraphicsRootDescriptorTable),
    .SetComputeRoot32BitConstant = UNSUPPORTED_LIST_SLOT(SetComputeRoot32BitConstant),
    .SetGraphicsRoot32BitConstant = UNSUPPORTED_LIST_SLOT(SetGraphicsRoot32BitConstant),
    .SetComputeRoot32BitConstants = UNSUPPORTED_LIST_SLOT(SetComputeRoot32BitConstants),
    .SetGraphicsRoot32BitConstants = UNSUPPORTED_LIST_SLOT(SetGraphicsRoot32BitConstants),
    .SetComputeRootConstantBufferView = UNSUPPORTED_LIST_SLOT(SetComputeRootConstantBufferView),
    .SetGraphicsRootConstantBufferView = UNSUPPORTED_LIST_SLOT(SetGraphicsRootConstantBufferView),
    .SetComputeRootShaderResourceView = UNSUPPORTED_LIST_SLOT(SetComputeRootShaderResourceView),
    .SetGraphicsRootShaderResourceView = UNSUPPORTED_LIST_SLOT(SetGraphicsRootShaderResourceView),
    .SetComputeRootUnorderedAccessView = UNSUPPORTED_LIST_SLOT(SetComputeRootUnorderedAccessView),
    .SetGraphicsRootUnorderedAccessView = UNSUPPORTED_LIST_SLOT(SetGraphicsRootUnorderedAccessView),
    .IASetIndexBuffer = UNSUPPORTED_LIST_SLOT(IASetIndexBuffer),
    .IASetVertexBuffers = UNSUPPORTED_LIST_SLOT(IASetVertexBuffers),
    .SOSetTargets = UNSUPPORTED_LIST_SLOT(SOSetTargets),
    .OMSetRenderTargets = UNSUPPORTED_LIST_SLOT(OMSetRenderTargets),
    .ClearDepthStencilView = UNSUPPORTED_LIST_SLOT(ClearDepthStencilView),
    .ClearRenderTargetView = UNSUPPORTED_LIST_SLOT(ClearRenderTargetView),
    .ClearUnorderedAccessViewUint = UNSUPPORTED_LIST_SLOT(ClearUnorderedAccessViewUint),
    .ClearUnorderedAccessViewFloat = UNSUPPORTED_LIST_SLOT(ClearUnorderedAccessViewFloat),
    .DiscardResource = UNSUPPORTED_LIST_SLOT(DiscardResource),
    .BeginQuery = UNSUPPORTED_LIST_SLOT(BeginQuery),
    .EndQuery = UNSUPPORTED_LIST_SLOT(EndQuery),
    .ResolveQueryData = UNSUPPORTED_LIST_SLOT(ResolveQueryData),
    .SetPredication = UNSUPPORTED_LIST_SLOT(SetPredication),
    .SetMarker = UNSUPPORTED_LIST_SLOT(SetMarker),
    .BeginEvent = UNSUPPORTED_LIST_SLOT(BeginEvent),
    .EndEvent = UNSUPPORTED_LIST_SLOT(EndEvent),
    .ExecuteIndirect = UNSUPPORTED_LIST_SLOT(ExecuteIndirect),
};

#undef UNSUPPORTED_LIST_SLOT

bool valid_command_list_iid(REFIID iid) noexcept {
    return abi::equal_guid(iid, IID_IUnknown) ||
           abi::equal_guid(iid, IID_ID3D12Object) ||
           abi::equal_guid(iid, IID_ID3D12DeviceChild) ||
           abi::equal_guid(iid, IID_ID3D12CommandList) ||
           abi::equal_guid(iid, IID_ID3D12GraphicsCommandList);
}

} // namespace

HRESULT make_command_allocator(ID3D12Device *device,
                               D3D12_COMMAND_LIST_TYPE type,
                               REFIID iid,
                               void **allocator) noexcept {
    if (!allocator) return E_POINTER;
    *allocator = nullptr;
    if (type != D3D12_COMMAND_LIST_TYPE_DIRECT) return DXGI_ERROR_UNSUPPORTED;
    if (!abi::equal_guid(iid, IID_IUnknown) &&
        !abi::equal_guid(iid, IID_ID3D12Object) &&
        !abi::equal_guid(iid, IID_ID3D12DeviceChild) &&
        !abi::equal_guid(iid, IID_ID3D12Pageable) &&
        !abi::equal_guid(iid, IID_ID3D12CommandAllocator)) return E_NOINTERFACE;
    auto *created = new (std::nothrow) AllocatorObject();
    if (!created) return E_OUTOFMEMORY;
    created->iface.lpVtbl = &allocator_vtable;
    created->device = device;
    created->type = type;
    device->lpVtbl->AddRef(device);
    *allocator = &created->iface;
    return S_OK;
}

HRESULT make_command_list(ID3D12Device *device,
                          UINT node_mask,
                          D3D12_COMMAND_LIST_TYPE type,
                          ID3D12CommandAllocator *allocator_iface,
                          ID3D12PipelineState *initial_state,
                          REFIID iid,
                          void **command_list) noexcept {
    if (!command_list) return E_POINTER;
    *command_list = nullptr;
    if (!allocator_iface) return E_INVALIDARG;
    if (node_mask != 0 || type != D3D12_COMMAND_LIST_TYPE_DIRECT)
        return DXGI_ERROR_UNSUPPORTED;
    if (initial_state) return E_NOTIMPL;
    if (!valid_command_list_iid(iid)) return E_NOINTERFACE;
    auto *allocator = allocator_owner(allocator_iface);
    if (allocator_iface->lpVtbl != &allocator_vtable || allocator->type != type)
        return DXGI_ERROR_UNSUPPORTED;

    auto *created = new (std::nothrow) CommandListObject();
    if (!created) return E_OUTOFMEMORY;
    created->iface.lpVtbl = &command_list_vtable;
    created->device = device;
    created->allocator = allocator;
    created->type = type;
    allocator_iface->lpVtbl->AddRef(allocator_iface);
    allocator->open_lists.fetch_add(1, std::memory_order_acq_rel);
    device->lpVtbl->AddRef(device);
    *command_list = &created->iface;
    return S_OK;
}

bool is_empty_closed_command_list(ID3D12CommandList *iface) noexcept {
    if (!iface) return false;
    ID3D12GraphicsCommandList *graphics = nullptr;
    HRESULT result = iface->lpVtbl->QueryInterface(
        iface, IID_ID3D12GraphicsCommandList, reinterpret_cast<void **>(&graphics));
    if (FAILED(result) || !graphics) return false;
    if (graphics->lpVtbl != &command_list_vtable) {
        graphics->lpVtbl->Release(graphics);
        return false;
    }
    CommandListObject *list = list_owner(graphics);
    std::lock_guard lock(list->mutex);
    const bool ready = list->closed && !list->contains_unsupported_commands &&
                       list->type == D3D12_COMMAND_LIST_TYPE_DIRECT;
    graphics->lpVtbl->Release(graphics);
    return ready;
}

} // namespace natived3d12::d3d12
