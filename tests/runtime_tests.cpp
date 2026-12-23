#define CINTERFACE
#define COBJMACROS
#include <d3d12.h>
#include <dxgi1_6.h>

#include "abi/abi.hpp"
#include "d3d12/command_objects.hpp"
#include "d3d12/command_queue.hpp"

#include <atomic>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>

namespace {

constexpr int skip_test = 77;

struct TestDeviceObject {
    ID3D12Device iface{};
    std::atomic<ULONG> references{1};
};

TestDeviceObject *test_device_owner(ID3D12Device *iface) {
    return reinterpret_cast<TestDeviceObject *>(iface);
}

HRESULT STDMETHODCALLTYPE test_device_query_interface(ID3D12Device *iface, REFIID iid,
                                                        void **object) {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (!natived3d12::abi::equal_guid(iid, IID_IUnknown) &&
        !natived3d12::abi::equal_guid(iid, IID_ID3D12Object) &&
        !natived3d12::abi::equal_guid(iid, IID_ID3D12Device)) return E_NOINTERFACE;
    iface->lpVtbl->AddRef(iface);
    *object = iface;
    return S_OK;
}

ULONG STDMETHODCALLTYPE test_device_add_ref(ID3D12Device *iface) {
    return test_device_owner(iface)->references.fetch_add(1) + 1;
}

ULONG STDMETHODCALLTYPE test_device_release(ID3D12Device *iface) {
    return test_device_owner(iface)->references.fetch_sub(1) - 1;
}

ID3D12DeviceVtbl test_device_vtable{
    .QueryInterface = test_device_query_interface,
    .AddRef = test_device_add_ref,
    .Release = test_device_release,
};

bool check(bool condition, const char *message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        return false;
    }
    return true;
}

IDXGIFactory1 *create_factory() {
    IDXGIFactory1 *factory = nullptr;
    HRESULT result = CreateDXGIFactory1(IID_IDXGIFactory1,
                                        reinterpret_cast<void **>(&factory));
    if (FAILED(result)) {
        std::cerr << "CreateDXGIFactory1 failed: 0x" << std::hex
                  << static_cast<uint32_t>(result) << '\n';
        return nullptr;
    }
    return factory;
}

bool test_com_factory() {
    IDXGIFactory1 *factory = create_factory();
    if (!check(factory != nullptr, "factory creation")) {
        return false;
    }
    IUnknown *unknown = nullptr;
    HRESULT result = factory->lpVtbl->QueryInterface(
        factory, IID_IUnknown, reinterpret_cast<void **>(&unknown));
    const bool queried = check(result == S_OK && unknown != nullptr,
                               "factory exposes IUnknown through QueryInterface");
    if (unknown) {
        unknown->lpVtbl->Release(unknown);
    }
    factory->lpVtbl->Release(factory);
    return queried;
}

bool test_command_objects() {
    TestDeviceObject test_device;
    test_device.iface.lpVtbl = &test_device_vtable;
    ID3D12Device *device = &test_device.iface;

    ID3D12CommandAllocator *allocator = nullptr;
    HRESULT result = natived3d12::d3d12::make_command_allocator(
        device, D3D12_COMMAND_LIST_TYPE_DIRECT, IID_ID3D12CommandAllocator,
        reinterpret_cast<void **>(&allocator));
    if (!check(result == S_OK && allocator != nullptr,
               "direct command allocator creates without a GPU backend")) return false;

    bool passed = check(allocator->lpVtbl->Reset(allocator) == S_OK,
                        "unused allocator resets");
    ID3D12GraphicsCommandList *list = nullptr;
    result = natived3d12::d3d12::make_command_list(
        device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
        IID_ID3D12GraphicsCommandList, reinterpret_cast<void **>(&list));
    passed = check(result == S_OK && list != nullptr,
                   "graphics command list creates without a GPU backend") && passed;
    if (list) {
        passed = check(allocator->lpVtbl->Reset(allocator) == E_FAIL,
                       "allocator reset rejects an actively recording list") && passed;
        passed = check(list->lpVtbl->GetType(list) == D3D12_COMMAND_LIST_TYPE_DIRECT,
                       "command list reports its type") && passed;
        ID3D12Device *parent = nullptr;
        result = list->lpVtbl->GetDevice(
            list, IID_ID3D12Device, reinterpret_cast<void **>(&parent));
        passed = check(result == S_OK && parent == device,
                       "command list GetDevice returns its parent") && passed;
        if (parent) parent->lpVtbl->Release(parent);
        passed = check(list->lpVtbl->Close(list) == S_OK,
                       "empty command list closes") && passed;
        passed = check(list->lpVtbl->Close(list) == E_FAIL,
                       "already closed command list reports E_FAIL") && passed;
        passed = check(allocator->lpVtbl->Reset(allocator) == S_OK,
                       "allocator resets after list close") && passed;

        D3D12_COMMAND_QUEUE_DESC description{};
        description.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        description.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        ID3D12CommandQueue *queue = nullptr;
        result = natived3d12::d3d12::make_command_queue(
            device, {}, description, IID_ID3D12CommandQueue,
            reinterpret_cast<void **>(&queue));
        passed = check(result == S_OK && queue != nullptr,
                       "queue COM object creates without a GPU backend") && passed;
        if (queue) {
            ID3D12CommandList *lists[] = {reinterpret_cast<ID3D12CommandList *>(list)};
            queue->lpVtbl->ExecuteCommandLists(queue, 1, lists);
            passed = check(test_device.references.load() == 4,
                           "queue accepts a closed empty command list") && passed;
            queue->lpVtbl->Release(queue);
        }

        passed = check(list->lpVtbl->Reset(list, allocator, nullptr) == S_OK,
                       "closed command list resets") && passed;
        passed = check(list->lpVtbl->Close(list) == S_OK,
                       "reset empty command list closes") && passed;
        list->lpVtbl->Release(list);
    }
    allocator->lpVtbl->Release(allocator);
    passed = check(test_device.references.load() == 1,
                   "command objects release their device references") && passed;
    return passed;
}

bool test_adapter_enumeration(bool require_gpu, bool &no_gpu) {
    no_gpu = false;
    IDXGIFactory1 *factory = create_factory();
    if (!factory) {
        return false;
    }

    if (!check(factory->lpVtbl->EnumAdapters1(factory, 0, nullptr) ==
                   DXGI_ERROR_INVALID_CALL,
               "null EnumAdapters1 output reports DXGI_ERROR_INVALID_CALL")) {
        factory->lpVtbl->Release(factory);
        return false;
    }

    UINT count = 0;
    for (;; ++count) {
        IDXGIAdapter1 *adapter = nullptr;
        HRESULT result = factory->lpVtbl->EnumAdapters1(factory, count, &adapter);
        if (result == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        if (!check(result == S_OK && adapter != nullptr, "adapter enumeration result")) {
            factory->lpVtbl->Release(factory);
            return false;
        }
        DXGI_ADAPTER_DESC1 desc{};
        const HRESULT desc_result = adapter->lpVtbl->GetDesc1(adapter, &desc);
        if (!check(desc_result == S_OK && desc.VendorId != 0,
                   "adapter description contains a DRM PCI vendor ID")) {
            adapter->lpVtbl->Release(adapter);
            factory->lpVtbl->Release(factory);
            return false;
        }
        IUnknown *adapter_unknown = nullptr;
        const HRESULT query_result = adapter->lpVtbl->QueryInterface(
            adapter, IID_IUnknown, reinterpret_cast<void **>(&adapter_unknown));
        const bool com_ok = check(query_result == S_OK && adapter_unknown != nullptr,
                                  "adapter exposes IUnknown through QueryInterface");
        if (adapter_unknown) {
            adapter_unknown->lpVtbl->Release(adapter_unknown);
        }
        if (!com_ok) {
            adapter->lpVtbl->Release(adapter);
            factory->lpVtbl->Release(factory);
            return false;
        }
        if (count == 0) {
            std::string name;
            for (WCHAR character : desc.Description) {
                if (character == 0) {
                    break;
                }
                name.push_back(character >= 0x20 && character <= 0x7e
                                   ? static_cast<char>(character)
                                   : '?');
            }
            std::cout << "Detected adapter: " << name << " (vendor 0x" << std::hex
                      << desc.VendorId << ", device 0x" << desc.DeviceId << std::dec
                      << ")\n";
        }
        adapter->lpVtbl->Release(adapter);
    }
    factory->lpVtbl->Release(factory);

    if (require_gpu && count == 0) {
        std::cout << "No DRM render-node GPU is available; skipping GPU detection.\n";
        no_gpu = true;
        return false;
    }
    return check(count > 0 || !require_gpu, "adapter count matches test expectation");
}

int test_adapter_enumeration_entry(bool require_gpu) {
    bool no_gpu = false;
    const bool passed = test_adapter_enumeration(require_gpu, no_gpu);
    if (no_gpu) {
        return skip_test;
    }
    return passed ? 0 : 1;
}

int test_d3d12_device() {
    IDXGIFactory1 *factory = create_factory();
    if (!factory) {
        return 1;
    }
    IDXGIAdapter1 *adapter = nullptr;
    HRESULT result = S_OK;
    for (UINT index = 0;; ++index) {
        IDXGIAdapter1 *candidate = nullptr;
        result = factory->lpVtbl->EnumAdapters1(factory, index, &candidate);
        if (result == DXGI_ERROR_NOT_FOUND) break;
        if (!check(result == S_OK && candidate != nullptr, "adapter enumeration result")) {
            factory->lpVtbl->Release(factory);
            return 1;
        }
        result = D3D12CreateDevice(reinterpret_cast<IUnknown *>(candidate),
                                   D3D_FEATURE_LEVEL_11_0, IID_ID3D12Device, nullptr);
        if (result == S_FALSE) {
            adapter = candidate;
            break;
        }
        candidate->lpVtbl->Release(candidate);
        if (result != DXGI_ERROR_UNSUPPORTED) {
            check(false, "device capability probe result");
            factory->lpVtbl->Release(factory);
            return 1;
        }
    }
    factory->lpVtbl->Release(factory);
    if (!adapter) {
        std::cout << "No accessible AMDGPU adapter; skipping device creation.\n";
        return skip_test;
    }

    result = D3D12CreateDevice(reinterpret_cast<IUnknown *>(adapter), D3D_FEATURE_LEVEL_11_0,
                               IID_ID3D12Device, nullptr);
    if (!check(result == S_FALSE, "null device output probes an accessible DRM device")) {
        adapter->lpVtbl->Release(adapter);
        return 1;
    }

    ID3D12Device *device = nullptr;
    result = D3D12CreateDevice(reinterpret_cast<IUnknown *>(adapter), D3D_FEATURE_LEVEL_11_0,
                               IID_ID3D12Device, reinterpret_cast<void **>(&device));
    if (!check(result == S_OK && device != nullptr, "D3D12CreateDevice creates a device")) {
        adapter->lpVtbl->Release(adapter);
        return 1;
    }

    ID3D12Device *same_device = nullptr;
    result = D3D12CreateDevice(reinterpret_cast<IUnknown *>(adapter),
                               D3D_FEATURE_LEVEL_11_0, IID_ID3D12Device,
                               reinterpret_cast<void **>(&same_device));
    const bool singleton_ok = check(result == S_OK && same_device == device,
                                    "device creation returns the adapter singleton");
    if (same_device) same_device->lpVtbl->Release(same_device);

    bool passed = singleton_ok && check(device->lpVtbl->GetNodeCount(device) == 1,
                        "single-node DRM adapter reports one D3D12 node") &&
                  check(device->lpVtbl->GetDeviceRemovedReason(device) == S_OK,
                        "new device is not removed") &&
#ifdef NATIVED3D12_WINE_HEADERS
                  check([&] {
                      LUID luid{};
                      return device->lpVtbl->GetAdapterLuid(device, &luid) == &luid &&
                             (luid.LowPart != 0 || luid.HighPart != 0);
                  }(),
#else
                  check([&] {
                      const LUID luid = device->lpVtbl->GetAdapterLuid(device);
                      return luid.LowPart != 0 || luid.HighPart != 0;
                  }(),
#endif
                        "device reports adapter LUID");

    ID3D12Object *device_object = nullptr;
    result = device->lpVtbl->QueryInterface(device, IID_ID3D12Object,
                                            reinterpret_cast<void **>(&device_object));
    passed = check(result == S_OK && device_object != nullptr,
                   "device exposes its ID3D12Object base interface") && passed;
    if (device_object) {
        device_object->lpVtbl->Release(device_object);
    }

    void *unsupported = nullptr;
    result = D3D12CreateDevice(reinterpret_cast<IUnknown *>(adapter), D3D_FEATURE_LEVEL_12_0,
                               IID_ID3D12Device, &unsupported);
    passed = check(result == DXGI_ERROR_UNSUPPORTED && unsupported == nullptr,
                   "unsupported feature level fails without returning an object") && passed;

    D3D12_COMMAND_QUEUE_DESC copy_queue{};
    copy_queue.Type = D3D12_COMMAND_LIST_TYPE_COPY;
    result = device->lpVtbl->CreateCommandQueue(
        device, &copy_queue, IID_ID3D12CommandQueue, &unsupported);
    passed = check(result == DXGI_ERROR_UNSUPPORTED && unsupported == nullptr,
                   "unsupported queue type fails without returning an object") && passed;
    adapter->lpVtbl->Release(adapter);
    device->lpVtbl->Release(device);
    return passed ? 0 : 1;
}

int test_command_queue() {
    IDXGIFactory1 *factory = create_factory();
    if (!factory) return 1;

    IDXGIAdapter1 *adapter = nullptr;
    for (UINT index = 0;; ++index) {
        IDXGIAdapter1 *candidate = nullptr;
        HRESULT result = factory->lpVtbl->EnumAdapters1(factory, index, &candidate);
        if (result == DXGI_ERROR_NOT_FOUND) break;
        if (!check(result == S_OK && candidate != nullptr, "adapter enumeration result")) {
            factory->lpVtbl->Release(factory);
            return 1;
        }
        DXGI_ADAPTER_DESC1 desc{};
        result = candidate->lpVtbl->GetDesc1(candidate, &desc);
        if (result == S_OK && desc.VendorId == 0x1002) {
            adapter = candidate;
            break;
        }
        candidate->lpVtbl->Release(candidate);
    }
    factory->lpVtbl->Release(factory);
    if (!adapter) {
        std::cout << "No AMD adapter is available; skipping native queue test.\n";
        return skip_test;
    }

    ID3D12Device *device = nullptr;
    HRESULT result = D3D12CreateDevice(reinterpret_cast<IUnknown *>(adapter),
                                       D3D_FEATURE_LEVEL_11_0, IID_ID3D12Device,
                                       reinterpret_cast<void **>(&device));
    adapter->lpVtbl->Release(adapter);
    if (result == DXGI_ERROR_UNSUPPORTED) {
        std::cout << "AMD DRM device is not accessible; skipping native queue test.\n";
        return skip_test;
    }
    if (!check(result == S_OK && device != nullptr, "AMD D3D12 device creation")) return 1;

    D3D12_COMMAND_QUEUE_DESC description{};
    description.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    description.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
    description.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    ID3D12CommandQueue *queue = nullptr;
    result = device->lpVtbl->CreateCommandQueue(
        device, &description, IID_ID3D12CommandQueue,
        reinterpret_cast<void **>(&queue));
    if (result == DXGI_ERROR_UNSUPPORTED) {
        std::cerr << "FAIL: AMD direct queue creation returned unsupported.\n";
        device->lpVtbl->Release(device);
        return 1;
    }
    bool passed = check(result == S_OK && queue != nullptr,
                        "direct queue creates an amdgpu context");
    if (queue) {
        D3D12_COMMAND_QUEUE_DESC observed{};
        passed = check(queue->lpVtbl->GetDesc(queue, &observed) == &observed &&
                           observed.Type == D3D12_COMMAND_LIST_TYPE_DIRECT &&
                           observed.Priority == D3D12_COMMAND_QUEUE_PRIORITY_NORMAL,
                       "queue returns its descriptor") && passed;
        ID3D12DeviceChild *child = nullptr;
        result = queue->lpVtbl->QueryInterface(
            queue, IID_ID3D12DeviceChild, reinterpret_cast<void **>(&child));
        passed = check(result == S_OK && child != nullptr,
                       "queue exposes ID3D12DeviceChild") && passed;
        if (child) child->lpVtbl->Release(child);
        queue->lpVtbl->ExecuteCommandLists(queue, 0, nullptr);
        passed = check(device->lpVtbl->GetDeviceRemovedReason(device) == S_OK,
                       "empty ExecuteCommandLists leaves the queue ready") && passed;

        ID3D12CommandAllocator *allocator = nullptr;
        result = device->lpVtbl->CreateCommandAllocator(
            device, D3D12_COMMAND_LIST_TYPE_DIRECT, IID_ID3D12CommandAllocator,
            reinterpret_cast<void **>(&allocator));
        passed = check(result == S_OK && allocator != nullptr,
                       "direct command allocator creates") && passed;
        if (allocator) {
            passed = check(allocator->lpVtbl->Reset(allocator) == S_OK,
                           "unused command allocator can reset") && passed;
            ID3D12GraphicsCommandList *list = nullptr;
            result = device->lpVtbl->CreateCommandList(
                device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                IID_ID3D12GraphicsCommandList, reinterpret_cast<void **>(&list));
            passed = check(result == S_OK && list != nullptr,
                           "empty direct graphics command list creates") && passed;
            if (list) {
                passed = check(allocator->lpVtbl->Reset(allocator) == E_FAIL,
                               "open command list prevents allocator reset") && passed;
                passed = check(list->lpVtbl->Close(list) == S_OK,
                               "empty command list closes") && passed;
                passed = check(allocator->lpVtbl->Reset(allocator) == S_OK,
                               "allocator resets after its list closes") && passed;
                ID3D12CommandList *lists[] = {
                    reinterpret_cast<ID3D12CommandList *>(list)};
                queue->lpVtbl->ExecuteCommandLists(queue, 1, lists);
                passed = check(device->lpVtbl->GetDeviceRemovedReason(device) == S_OK,
                               "closed empty command list is accepted by the queue") && passed;
                passed = check(list->lpVtbl->Reset(list, allocator, nullptr) == S_OK,
                               "closed command list can reset") && passed;
                passed = check(list->lpVtbl->Close(list) == S_OK,
                               "reset empty command list closes") && passed;
                list->lpVtbl->Release(list);
            }
            allocator->lpVtbl->Release(allocator);
        }
        queue->lpVtbl->Release(queue);
    }
    device->lpVtbl->Release(device);
    return passed ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::cerr << "usage: natived3d12_tests <com_factory|adapter_enumeration|command_objects|d3d12_device|gpu_detection|command_queue>\n";
        return 2;
    }
    const std::string test = argv[1];
    if (test == "com_factory") {
        return test_com_factory() ? 0 : 1;
    }
    if (test == "adapter_enumeration") {
        return test_adapter_enumeration_entry(false);
    }
    if (test == "command_objects") {
        return test_command_objects() ? 0 : 1;
    }
    if (test == "d3d12_device") {
        return test_d3d12_device();
    }
    if (test == "gpu_detection") {
        return test_adapter_enumeration_entry(true);
    }
    if (test == "command_queue") {
        return test_command_queue();
    }
    std::cerr << "unknown test: " << test << '\n';
    return 2;
}
