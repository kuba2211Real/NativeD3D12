#include "abi/abi.hpp"
#include "backend/drm_runtime.hpp"
#include "d3d12/command_objects.hpp"
#include "d3d12/command_queue.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <unordered_map>

namespace natived3d12::d3d12 {
namespace {

constexpr D3D_FEATURE_LEVEL supported_feature_level = D3D_FEATURE_LEVEL_11_0;

struct DeviceObject {
    ID3D12Device iface{};
    std::atomic<ULONG> references{1};
    std::shared_ptr<backend::DrmDevice> backend_device;
    LUID adapter_luid{};
    std::atomic<HRESULT> removed_reason{S_OK};
};

std::mutex device_mutex;
std::unordered_map<uint64_t, DeviceObject *> devices_by_adapter;

uint64_t luid_key(const LUID &luid) noexcept {
    return (static_cast<uint64_t>(static_cast<uint32_t>(luid.HighPart)) << 32) |
           static_cast<uint64_t>(luid.LowPart);
}

DeviceObject *owner(ID3D12Device *iface) noexcept {
    return reinterpret_cast<DeviceObject *>(iface);
}

HRESULT STDMETHODCALLTYPE device_query_interface(ID3D12Device *iface,
                                                    REFIID iid,
                                                    void **object) noexcept {
    if (!object) {
        return E_POINTER;
    }
    *object = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) && !abi::equal_guid(iid, IID_ID3D12Object) &&
        !abi::equal_guid(iid, IID_ID3D12Device)) {
        return E_NOINTERFACE;
    }
    *object = iface;
    iface->lpVtbl->AddRef(iface);
    return S_OK;
}

ULONG STDMETHODCALLTYPE device_add_ref(ID3D12Device *iface) noexcept {
    std::lock_guard lock(device_mutex);
    return owner(iface)->references.fetch_add(1, std::memory_order_relaxed) + 1;
}

ULONG STDMETHODCALLTYPE device_release(ID3D12Device *iface) noexcept {
    DeviceObject *device = owner(iface);
    ULONG remaining = 0;
    {
        std::lock_guard lock(device_mutex);
        remaining = device->references.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (remaining == 0) {
            const auto key = luid_key(device->adapter_luid);
            auto found = devices_by_adapter.find(key);
            if (found != devices_by_adapter.end() && found->second == device)
                devices_by_adapter.erase(found);
        }
    }
    if (remaining == 0) {
        delete device;
    }
    return remaining;
}

UINT STDMETHODCALLTYPE device_get_node_count(ID3D12Device *) noexcept {
    return 1;
}

HRESULT STDMETHODCALLTYPE device_get_removed_reason(ID3D12Device *iface) noexcept {
    return owner(iface)->removed_reason.load(std::memory_order_acquire);
}

HRESULT STDMETHODCALLTYPE device_create_command_queue(
    ID3D12Device *iface, const D3D12_COMMAND_QUEUE_DESC *description,
    REFIID iid, void **queue) noexcept {
    if (!queue) return E_POINTER;
    *queue = nullptr;
    if (!description) return E_INVALIDARG;
    if (description->Type != D3D12_COMMAND_LIST_TYPE_DIRECT ||
        description->Priority != D3D12_COMMAND_QUEUE_PRIORITY_NORMAL ||
        description->Flags != D3D12_COMMAND_QUEUE_FLAG_NONE ||
        description->NodeMask != 0) {
        return DXGI_ERROR_UNSUPPORTED;
    }

    auto *device = owner(iface);
    std::string error;
    auto backend_context = backend::DrmQueueContext::create(device->backend_device, error);
    if (!backend_context) return DXGI_ERROR_UNSUPPORTED;
    return make_command_queue(iface, std::move(backend_context), *description, iid, queue);
}

HRESULT STDMETHODCALLTYPE device_create_command_allocator(
    ID3D12Device *iface, D3D12_COMMAND_LIST_TYPE type, REFIID iid,
    void **allocator) noexcept {
    if (!owner(iface)->backend_device->has_amdgpu_backend()) return DXGI_ERROR_UNSUPPORTED;
    return make_command_allocator(iface, type, iid, allocator);
}

HRESULT STDMETHODCALLTYPE device_create_command_list(
    ID3D12Device *iface, UINT node_mask, D3D12_COMMAND_LIST_TYPE type,
    ID3D12CommandAllocator *allocator, ID3D12PipelineState *initial_state,
    REFIID iid, void **command_list) noexcept {
    if (!owner(iface)->backend_device->has_amdgpu_backend()) return DXGI_ERROR_UNSUPPORTED;
    return make_command_list(iface, node_mask, type, allocator, initial_state,
                             iid, command_list);
}

#ifdef NATIVED3D12_WINE_HEADERS
LUID *STDMETHODCALLTYPE device_get_adapter_luid(ID3D12Device *iface, LUID *result) noexcept {
    if (!result) {
        return nullptr;
    }
    DeviceObject *device = owner(iface);
    *result = device->adapter_luid;
    return result;
}

D3D12_RESOURCE_ALLOCATION_INFO *STDMETHODCALLTYPE device_get_resource_allocation_info(
    ID3D12Device *iface, D3D12_RESOURCE_ALLOCATION_INFO *result, UINT, UINT,
    const D3D12_RESOURCE_DESC *) noexcept {
    if (result) {
        *result = {};
    }
    mark_device_removed(iface, E_NOTIMPL);
    return result;
}

D3D12_HEAP_PROPERTIES *STDMETHODCALLTYPE device_get_custom_heap_properties(
    ID3D12Device *iface, D3D12_HEAP_PROPERTIES *result, UINT, D3D12_HEAP_TYPE) noexcept {
    if (result) {
        *result = {};
    }
    mark_device_removed(iface, E_NOTIMPL);
    return result;
}
#else
LUID STDMETHODCALLTYPE device_get_adapter_luid(ID3D12Device *iface) noexcept {
    DeviceObject *device = owner(iface);
    return device->adapter_luid;
}

D3D12_RESOURCE_ALLOCATION_INFO STDMETHODCALLTYPE device_get_resource_allocation_info(
    ID3D12Device *iface, UINT, UINT, const D3D12_RESOURCE_DESC *) noexcept {
    mark_device_removed(iface, E_NOTIMPL);
    return {};
}

D3D12_HEAP_PROPERTIES STDMETHODCALLTYPE device_get_custom_heap_properties(
    ID3D12Device *iface, UINT, D3D12_HEAP_TYPE) noexcept {
    mark_device_removed(iface, E_NOTIMPL);
    return {};
}
#endif

#define NOTIMPL_DEVICE_SLOT(name) \
    abi::DeviceNotImplementedSlot<decltype(ID3D12DeviceVtbl::name)>::invoke

ID3D12DeviceVtbl device_vtable{
    .QueryInterface = device_query_interface,
    .AddRef = device_add_ref,
    .Release = device_release,
    .GetPrivateData = NOTIMPL_DEVICE_SLOT(GetPrivateData),
    .SetPrivateData = NOTIMPL_DEVICE_SLOT(SetPrivateData),
    .SetPrivateDataInterface = NOTIMPL_DEVICE_SLOT(SetPrivateDataInterface),
    .SetName = NOTIMPL_DEVICE_SLOT(SetName),
    .GetNodeCount = device_get_node_count,
    .CreateCommandQueue = device_create_command_queue,
    .CreateCommandAllocator = device_create_command_allocator,
    .CreateGraphicsPipelineState = NOTIMPL_DEVICE_SLOT(CreateGraphicsPipelineState),
    .CreateComputePipelineState = NOTIMPL_DEVICE_SLOT(CreateComputePipelineState),
    .CreateCommandList = device_create_command_list,
    .CheckFeatureSupport = NOTIMPL_DEVICE_SLOT(CheckFeatureSupport),
    .CreateDescriptorHeap = NOTIMPL_DEVICE_SLOT(CreateDescriptorHeap),
    .GetDescriptorHandleIncrementSize = NOTIMPL_DEVICE_SLOT(GetDescriptorHandleIncrementSize),
    .CreateRootSignature = NOTIMPL_DEVICE_SLOT(CreateRootSignature),
    .CreateConstantBufferView = NOTIMPL_DEVICE_SLOT(CreateConstantBufferView),
    .CreateShaderResourceView = NOTIMPL_DEVICE_SLOT(CreateShaderResourceView),
    .CreateUnorderedAccessView = NOTIMPL_DEVICE_SLOT(CreateUnorderedAccessView),
    .CreateRenderTargetView = NOTIMPL_DEVICE_SLOT(CreateRenderTargetView),
    .CreateDepthStencilView = NOTIMPL_DEVICE_SLOT(CreateDepthStencilView),
    .CreateSampler = NOTIMPL_DEVICE_SLOT(CreateSampler),
    .CopyDescriptors = NOTIMPL_DEVICE_SLOT(CopyDescriptors),
    .CopyDescriptorsSimple = NOTIMPL_DEVICE_SLOT(CopyDescriptorsSimple),
    .GetResourceAllocationInfo = device_get_resource_allocation_info,
    .GetCustomHeapProperties = device_get_custom_heap_properties,
    .CreateCommittedResource = NOTIMPL_DEVICE_SLOT(CreateCommittedResource),
    .CreateHeap = NOTIMPL_DEVICE_SLOT(CreateHeap),
    .CreatePlacedResource = NOTIMPL_DEVICE_SLOT(CreatePlacedResource),
    .CreateReservedResource = NOTIMPL_DEVICE_SLOT(CreateReservedResource),
    .CreateSharedHandle = NOTIMPL_DEVICE_SLOT(CreateSharedHandle),
    .OpenSharedHandle = NOTIMPL_DEVICE_SLOT(OpenSharedHandle),
    .OpenSharedHandleByName = NOTIMPL_DEVICE_SLOT(OpenSharedHandleByName),
    .MakeResident = NOTIMPL_DEVICE_SLOT(MakeResident),
    .Evict = NOTIMPL_DEVICE_SLOT(Evict),
    .CreateFence = NOTIMPL_DEVICE_SLOT(CreateFence),
    .GetDeviceRemovedReason = device_get_removed_reason,
    .GetCopyableFootprints = NOTIMPL_DEVICE_SLOT(GetCopyableFootprints),
    .CreateQueryHeap = NOTIMPL_DEVICE_SLOT(CreateQueryHeap),
    .SetStablePowerState = NOTIMPL_DEVICE_SLOT(SetStablePowerState),
    .CreateCommandSignature = NOTIMPL_DEVICE_SLOT(CreateCommandSignature),
    .GetResourceTiling = NOTIMPL_DEVICE_SLOT(GetResourceTiling),
    .GetAdapterLuid = device_get_adapter_luid,
};

#undef NOTIMPL_DEVICE_SLOT

bool valid_feature_level(D3D_FEATURE_LEVEL level) noexcept {
    return level == D3D_FEATURE_LEVEL_11_0;
}

bool find_adapter_index(const std::shared_ptr<backend::DrmRuntime> &context,
                        IUnknown *adapter,
                        uint32_t &index) noexcept {
    if (!adapter) {
        for (uint32_t candidate = 0; candidate < context->adapters().size(); ++candidate) {
            if (context->adapters()[candidate].driver == "amdgpu") {
                index = candidate;
                return true;
            }
        }
        return false;
    }

    IDXGIAdapter1 *adapter1 = nullptr;
    HRESULT result = adapter->lpVtbl->QueryInterface(adapter, IID_IDXGIAdapter1,
                                                      reinterpret_cast<void **>(&adapter1));
    if (FAILED(result) || !adapter1) {
        return false;
    }
    DXGI_ADAPTER_DESC1 desc{};
    result = adapter1->lpVtbl->GetDesc1(adapter1, &desc);
    adapter1->lpVtbl->Release(adapter1);
    if (FAILED(result)) {
        return false;
    }
    for (uint32_t candidate = 0; candidate < context->adapters().size(); ++candidate) {
        const LUID &luid = context->adapters()[candidate].luid;
        if (luid.LowPart == desc.AdapterLuid.LowPart &&
            luid.HighPart == desc.AdapterLuid.HighPart) {
            index = candidate;
            return true;
        }
    }
    return false;
}

} // namespace

void mark_device_removed(ID3D12Device *iface, HRESULT reason) noexcept {
    if (iface) {
        DeviceObject *device = owner(iface);
        HRESULT expected = S_OK;
        device->removed_reason.compare_exchange_strong(expected, reason,
                                                       std::memory_order_acq_rel);
    }
}

} // namespace natived3d12::d3d12

extern "C" HRESULT STDMETHODCALLTYPE D3D12CreateDevice(IUnknown *adapter,
                                                          D3D_FEATURE_LEVEL minimum_feature_level,
                                                          REFIID iid,
                                                          void **device) {
    using namespace natived3d12;
    if (device) {
        *device = nullptr;
    }
    if (!abi::equal_guid(iid, IID_ID3D12Device)) {
        return E_NOINTERFACE;
    }
    if (!d3d12::valid_feature_level(minimum_feature_level) ||
        minimum_feature_level > d3d12::supported_feature_level) {
        return DXGI_ERROR_UNSUPPORTED;
    }

    std::string error;
    auto context = backend::get_runtime(error);
    if (!context) {
        return DXGI_ERROR_UNSUPPORTED;
    }
    uint32_t adapter_index = 0;
    if (!d3d12::find_adapter_index(context, adapter, adapter_index)) {
        return DXGI_ERROR_UNSUPPORTED;
    }
    auto backend_device = backend::DrmDevice::open(context->adapters()[adapter_index], error);
    if (!backend_device || !backend_device->has_amdgpu_backend()) {
        return DXGI_ERROR_UNSUPPORTED;
    }
    const LUID adapter_luid = context->adapters()[adapter_index].luid;
    if (!device) {
        std::lock_guard lock(d3d12::device_mutex);
        const auto existing = d3d12::devices_by_adapter.find(d3d12::luid_key(adapter_luid));
        if (existing != d3d12::devices_by_adapter.end()) {
            const HRESULT removed = existing->second->removed_reason.load(std::memory_order_acquire);
            if (FAILED(removed)) return removed;
        }
        return S_FALSE;
    }

    auto *created = new (std::nothrow) d3d12::DeviceObject();
    if (!created) {
        return E_OUTOFMEMORY;
    }
    created->iface.lpVtbl = &d3d12::device_vtable;
    created->backend_device = std::move(backend_device);
    created->adapter_luid = adapter_luid;
    try {
        std::lock_guard lock(d3d12::device_mutex);
        const uint64_t key = d3d12::luid_key(created->adapter_luid);
        const auto found = d3d12::devices_by_adapter.find(key);
        if (found != d3d12::devices_by_adapter.end()) {
            auto *existing = found->second;
            const HRESULT removed = existing->removed_reason.load(std::memory_order_acquire);
            if (FAILED(removed)) {
                delete created;
                return removed;
            }
            existing->references.fetch_add(1, std::memory_order_relaxed);
            delete created;
            *device = &existing->iface;
            return S_OK;
        }
        d3d12::devices_by_adapter.emplace(key, created);
    } catch (const std::bad_alloc &) {
        delete created;
        return E_OUTOFMEMORY;
    }
    *device = &created->iface;
    return S_OK;
}
