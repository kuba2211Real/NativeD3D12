#include "abi/abi.hpp"
#include "d3d12/command_objects.hpp"
#include "d3d12/command_queue.hpp"

#include <atomic>
#include <memory>
#include <new>

namespace natived3d12::d3d12 {
namespace {

struct CommandQueueObject {
    ID3D12CommandQueue iface{};
    std::atomic<ULONG> references{1};
    ID3D12Device *device = nullptr;
    std::shared_ptr<backend::DrmQueueContext> backend_context;
    D3D12_COMMAND_QUEUE_DESC description{};
};

CommandQueueObject *owner(ID3D12CommandQueue *iface) noexcept {
    return reinterpret_cast<CommandQueueObject *>(iface);
}

HRESULT STDMETHODCALLTYPE queue_query_interface(ID3D12CommandQueue *iface,
                                                   REFIID iid,
                                                   void **object) noexcept {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) &&
        !abi::equal_guid(iid, IID_ID3D12Object) &&
        !abi::equal_guid(iid, IID_ID3D12DeviceChild) &&
        !abi::equal_guid(iid, IID_ID3D12Pageable) &&
        !abi::equal_guid(iid, IID_ID3D12CommandQueue)) {
        return E_NOINTERFACE;
    }
    *object = iface;
    iface->lpVtbl->AddRef(iface);
    return S_OK;
}

ULONG STDMETHODCALLTYPE queue_add_ref(ID3D12CommandQueue *iface) noexcept {
    return owner(iface)->references.fetch_add(1, std::memory_order_relaxed) + 1;
}

ULONG STDMETHODCALLTYPE queue_release(ID3D12CommandQueue *iface) noexcept {
    CommandQueueObject *queue = owner(iface);
    const ULONG remaining = queue->references.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        queue->device->lpVtbl->Release(queue->device);
        delete queue;
    }
    return remaining;
}

HRESULT STDMETHODCALLTYPE queue_get_device(ID3D12CommandQueue *iface,
                                             REFIID iid,
                                             void **device) noexcept {
    if (!device) return E_POINTER;
    *device = nullptr;
    return owner(iface)->device->lpVtbl->QueryInterface(owner(iface)->device, iid, device);
}

void STDMETHODCALLTYPE queue_unsupported_operation(ID3D12CommandQueue *iface) noexcept {
    mark_device_removed(owner(iface)->device, E_NOTIMPL);
}

void STDMETHODCALLTYPE queue_update_tile_mappings(
    ID3D12CommandQueue *iface, ID3D12Resource *, UINT,
    const D3D12_TILED_RESOURCE_COORDINATE *, const D3D12_TILE_REGION_SIZE *,
    ID3D12Heap *, UINT, const D3D12_TILE_RANGE_FLAGS *, const UINT *, const UINT *,
    D3D12_TILE_MAPPING_FLAGS) noexcept {
    queue_unsupported_operation(iface);
}

void STDMETHODCALLTYPE queue_copy_tile_mappings(
    ID3D12CommandQueue *iface, ID3D12Resource *,
    const D3D12_TILED_RESOURCE_COORDINATE *, ID3D12Resource *,
    const D3D12_TILED_RESOURCE_COORDINATE *, const D3D12_TILE_REGION_SIZE *,
    D3D12_TILE_MAPPING_FLAGS) noexcept {
    queue_unsupported_operation(iface);
}

void STDMETHODCALLTYPE queue_execute_command_lists(
    ID3D12CommandQueue *iface, UINT count, ID3D12CommandList *const *lists) noexcept {
    if (count == 0) return;
    if (!lists) {
        queue_unsupported_operation(iface);
        return;
    }
    for (UINT index = 0; index < count; ++index) {
        if (!is_empty_closed_command_list(lists[index])) {
            queue_unsupported_operation(iface);
            return;
        }
    }
}

void STDMETHODCALLTYPE queue_set_marker(ID3D12CommandQueue *, UINT, const void *, UINT) noexcept {}
void STDMETHODCALLTYPE queue_begin_event(ID3D12CommandQueue *, UINT, const void *, UINT) noexcept {}
void STDMETHODCALLTYPE queue_end_event(ID3D12CommandQueue *) noexcept {}

D3D12_COMMAND_QUEUE_DESC *STDMETHODCALLTYPE queue_get_desc(
    ID3D12CommandQueue *iface, D3D12_COMMAND_QUEUE_DESC *result) noexcept {
    if (!result) return nullptr;
    *result = owner(iface)->description;
    return result;
}

#define NOTIMPL_QUEUE_SLOT(name) \
    abi::NotImplementedSlot<decltype(ID3D12CommandQueueVtbl::name)>::invoke

ID3D12CommandQueueVtbl command_queue_vtable{
    .QueryInterface = queue_query_interface,
    .AddRef = queue_add_ref,
    .Release = queue_release,
    .GetPrivateData = NOTIMPL_QUEUE_SLOT(GetPrivateData),
    .SetPrivateData = NOTIMPL_QUEUE_SLOT(SetPrivateData),
    .SetPrivateDataInterface = NOTIMPL_QUEUE_SLOT(SetPrivateDataInterface),
    .SetName = NOTIMPL_QUEUE_SLOT(SetName),
    .GetDevice = queue_get_device,
    .UpdateTileMappings = queue_update_tile_mappings,
    .CopyTileMappings = queue_copy_tile_mappings,
    .ExecuteCommandLists = queue_execute_command_lists,
    .SetMarker = queue_set_marker,
    .BeginEvent = queue_begin_event,
    .EndEvent = queue_end_event,
    .Signal = NOTIMPL_QUEUE_SLOT(Signal),
    .Wait = NOTIMPL_QUEUE_SLOT(Wait),
    .GetTimestampFrequency = NOTIMPL_QUEUE_SLOT(GetTimestampFrequency),
    .GetClockCalibration = NOTIMPL_QUEUE_SLOT(GetClockCalibration),
    .GetDesc = queue_get_desc,
};

#undef NOTIMPL_QUEUE_SLOT

} // namespace

HRESULT make_command_queue(ID3D12Device *device,
                           std::shared_ptr<backend::DrmQueueContext> backend_context,
                           const D3D12_COMMAND_QUEUE_DESC &description,
                           REFIID iid,
                           void **queue) noexcept {
    if (!queue) return E_POINTER;
    *queue = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) &&
        !abi::equal_guid(iid, IID_ID3D12Object) &&
        !abi::equal_guid(iid, IID_ID3D12DeviceChild) &&
        !abi::equal_guid(iid, IID_ID3D12Pageable) &&
        !abi::equal_guid(iid, IID_ID3D12CommandQueue)) {
        return E_NOINTERFACE;
    }
    auto *created = new (std::nothrow) CommandQueueObject();
    if (!created) return E_OUTOFMEMORY;
    created->iface.lpVtbl = &command_queue_vtable;
    created->device = device;
    device->lpVtbl->AddRef(device);
    created->backend_context = std::move(backend_context);
    created->description = description;
    *queue = &created->iface;
    return S_OK;
}

} // namespace natived3d12::d3d12
