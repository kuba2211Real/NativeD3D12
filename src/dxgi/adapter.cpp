#include "abi/abi.hpp"
#include "dxgi/com_objects.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <new>
#include <string_view>

namespace natived3d12::dxgi {
namespace {

struct AdapterObject {
    IDXGIAdapter1 iface{};
    std::atomic<ULONG> references{1};
    std::shared_ptr<backend::DrmRuntime> context;
    IDXGIFactory1 *parent = nullptr;
    uint32_t index = 0;
};

AdapterObject *owner(IDXGIAdapter1 *iface) noexcept {
    return reinterpret_cast<AdapterObject *>(iface);
}

void append_codepoint(WCHAR *output, size_t capacity, size_t &position,
                      uint32_t codepoint) noexcept {
    if constexpr (sizeof(WCHAR) >= 4) {
        if (position < capacity) {
            output[position++] = static_cast<WCHAR>(codepoint);
        }
    } else {
        if (codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
            codepoint = 0xfffd;
        }
        if (codepoint <= 0xffff) {
            if (position < capacity) {
                output[position++] = static_cast<WCHAR>(codepoint);
            }
        } else if (position + 1 < capacity) {
            codepoint -= 0x10000;
            output[position++] = static_cast<WCHAR>(0xd800 + (codepoint >> 10));
            output[position++] = static_cast<WCHAR>(0xdc00 + (codepoint & 0x3ff));
        }
    }
}

void write_description(WCHAR *output, size_t capacity, const char *utf8) noexcept {
    size_t position = 0;
    const auto *bytes = reinterpret_cast<const unsigned char *>(utf8);
    while (*bytes && position + 1 < capacity) {
        uint32_t codepoint = 0xfffd;
        size_t length = 1;
        if (*bytes < 0x80) {
            codepoint = *bytes;
        } else if ((*bytes & 0xe0) == 0xc0 && bytes[1]) {
            codepoint = ((*bytes & 0x1f) << 6) | (bytes[1] & 0x3f);
            length = 2;
        } else if ((*bytes & 0xf0) == 0xe0 && bytes[1] && bytes[2]) {
            codepoint = ((*bytes & 0x0f) << 12) | ((bytes[1] & 0x3f) << 6) |
                        (bytes[2] & 0x3f);
            length = 3;
        } else if ((*bytes & 0xf8) == 0xf0 && bytes[1] && bytes[2] && bytes[3]) {
            codepoint = ((*bytes & 0x07) << 18) | ((bytes[1] & 0x3f) << 12) |
                        ((bytes[2] & 0x3f) << 6) | (bytes[3] & 0x3f);
            length = 4;
        }
        append_codepoint(output, capacity, position, codepoint);
        bytes += length;
    }
    if (position < capacity) {
        output[position] = 0;
    }
}

HRESULT fill_desc(AdapterObject *adapter, DXGI_ADAPTER_DESC1 *description) noexcept {
    if (!description) {
        return E_INVALIDARG;
    }
    *description = {};
    const auto &info = adapter->context->adapters()[adapter->index];
    write_description(description->Description, std::size(description->Description),
                      info.name.c_str());
    description->VendorId = info.vendor_id;
    description->DeviceId = info.device_id;
    // libdrm render nodes do not provide a portable VRAM-size query.
    description->DedicatedVideoMemory = 0;
    description->AdapterLuid = info.luid;
    description->Flags = DXGI_ADAPTER_FLAG_NONE;
    return S_OK;
}

HRESULT STDMETHODCALLTYPE adapter_query_interface(IDXGIAdapter1 *iface,
                                                     REFIID iid,
                                                     void **object) noexcept {
    if (!object) {
        return E_POINTER;
    }
    *object = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) && !abi::equal_guid(iid, IID_IDXGIObject) &&
        !abi::equal_guid(iid, IID_IDXGIAdapter) && !abi::equal_guid(iid, IID_IDXGIAdapter1)) {
        return E_NOINTERFACE;
    }
    *object = iface;
    iface->lpVtbl->AddRef(iface);
    return S_OK;
}

ULONG STDMETHODCALLTYPE adapter_add_ref(IDXGIAdapter1 *iface) noexcept {
    return owner(iface)->references.fetch_add(1, std::memory_order_relaxed) + 1;
}

ULONG STDMETHODCALLTYPE adapter_release(IDXGIAdapter1 *iface) noexcept {
    AdapterObject *adapter = owner(iface);
    const ULONG remaining = adapter->references.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        if (adapter->parent) {
            adapter->parent->lpVtbl->Release(adapter->parent);
        }
        delete adapter;
    }
    return remaining;
}

HRESULT STDMETHODCALLTYPE adapter_get_parent(IDXGIAdapter1 *iface,
                                               REFIID iid,
                                               void **parent) noexcept {
    if (!parent) {
        return E_POINTER;
    }
    *parent = nullptr;
    AdapterObject *adapter = owner(iface);
    return adapter->parent->lpVtbl->QueryInterface(adapter->parent, iid, parent);
}

HRESULT STDMETHODCALLTYPE adapter_enum_outputs(IDXGIAdapter1 *, UINT,
                                                 IDXGIOutput **output) noexcept {
    if (!output) {
        return DXGI_ERROR_INVALID_CALL;
    }
    *output = nullptr;
    return DXGI_ERROR_NOT_FOUND;
}

HRESULT STDMETHODCALLTYPE adapter_get_desc(IDXGIAdapter1 *iface,
                                             DXGI_ADAPTER_DESC *description) noexcept {
    if (!description) {
        return E_INVALIDARG;
    }
    *description = {};
    DXGI_ADAPTER_DESC1 extended{};
    HRESULT result = fill_desc(owner(iface), &extended);
    if (FAILED(result)) {
        return result;
    }
    for (size_t i = 0; i < std::size(description->Description); ++i) {
        description->Description[i] = extended.Description[i];
    }
    description->VendorId = extended.VendorId;
    description->DeviceId = extended.DeviceId;
    description->SubSysId = extended.SubSysId;
    description->Revision = extended.Revision;
    description->DedicatedVideoMemory = extended.DedicatedVideoMemory;
    description->DedicatedSystemMemory = extended.DedicatedSystemMemory;
    description->SharedSystemMemory = extended.SharedSystemMemory;
    description->AdapterLuid = extended.AdapterLuid;
    return S_OK;
}

HRESULT STDMETHODCALLTYPE adapter_check_interface_support(IDXGIAdapter1 *, REFGUID,
                                                             LARGE_INTEGER *version) noexcept {
    if (version) {
        version->QuadPart = 0;
    }
    return DXGI_ERROR_UNSUPPORTED;
}

HRESULT STDMETHODCALLTYPE adapter_get_desc1(IDXGIAdapter1 *iface,
                                              DXGI_ADAPTER_DESC1 *description) noexcept {
    return fill_desc(owner(iface), description);
}

#define NOTIMPL_ADAPTER_SLOT(name) \
    abi::NotImplementedSlot<decltype(IDXGIAdapter1Vtbl::name)>::invoke

IDXGIAdapter1Vtbl adapter_vtable{
    .QueryInterface = adapter_query_interface,
    .AddRef = adapter_add_ref,
    .Release = adapter_release,
    .SetPrivateData = NOTIMPL_ADAPTER_SLOT(SetPrivateData),
    .SetPrivateDataInterface = NOTIMPL_ADAPTER_SLOT(SetPrivateDataInterface),
    .GetPrivateData = NOTIMPL_ADAPTER_SLOT(GetPrivateData),
    .GetParent = adapter_get_parent,
    .EnumOutputs = adapter_enum_outputs,
    .GetDesc = adapter_get_desc,
    .CheckInterfaceSupport = adapter_check_interface_support,
    .GetDesc1 = adapter_get_desc1,
};

#undef NOTIMPL_ADAPTER_SLOT

} // namespace

IDXGIAdapter1 *make_adapter(std::shared_ptr<backend::DrmRuntime> context,
                            uint32_t adapter_index,
                            IDXGIFactory1 *parent) noexcept {
    auto *adapter = new (std::nothrow) AdapterObject();
    if (!adapter) {
        return nullptr;
    }
    adapter->iface.lpVtbl = &adapter_vtable;
    adapter->context = std::move(context);
    adapter->parent = parent;
    adapter->index = adapter_index;
    parent->lpVtbl->AddRef(parent);
    return &adapter->iface;
}

} // namespace natived3d12::dxgi
