#include "abi/abi.hpp"
#include "backend/drm_runtime.hpp"
#include "dxgi/com_objects.hpp"

#include <atomic>
#include <memory>
#include <new>
#include <string>

namespace natived3d12::dxgi {
namespace {

struct FactoryObject {
    IDXGIFactory1 iface{};
    std::atomic<ULONG> references{1};
    std::shared_ptr<backend::DrmRuntime> context;
};

FactoryObject *owner(IDXGIFactory1 *iface) noexcept {
    return reinterpret_cast<FactoryObject *>(iface);
}

HRESULT STDMETHODCALLTYPE factory_query_interface(IDXGIFactory1 *iface,
                                                     REFIID iid,
                                                     void **object) noexcept {
    if (!object) {
        return E_POINTER;
    }
    *object = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) && !abi::equal_guid(iid, IID_IDXGIObject) &&
        !abi::equal_guid(iid, IID_IDXGIFactory) && !abi::equal_guid(iid, IID_IDXGIFactory1)) {
        return E_NOINTERFACE;
    }
    *object = iface;
    iface->lpVtbl->AddRef(iface);
    return S_OK;
}

ULONG STDMETHODCALLTYPE factory_add_ref(IDXGIFactory1 *iface) noexcept {
    return owner(iface)->references.fetch_add(1, std::memory_order_relaxed) + 1;
}

ULONG STDMETHODCALLTYPE factory_release(IDXGIFactory1 *iface) noexcept {
    FactoryObject *factory = owner(iface);
    const ULONG remaining = factory->references.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0) {
        delete factory;
    }
    return remaining;
}

HRESULT STDMETHODCALLTYPE factory_enum_adapters(IDXGIFactory1 *iface,
                                                  UINT index,
                                                  IDXGIAdapter **adapter) noexcept {
    if (!adapter) {
        return DXGI_ERROR_INVALID_CALL;
    }
    *adapter = nullptr;
    FactoryObject *factory = owner(iface);
    if (index >= factory->context->adapters().size()) {
        return DXGI_ERROR_NOT_FOUND;
    }
    IDXGIAdapter1 *created = make_adapter(factory->context, index, iface);
    if (!created) {
        return E_OUTOFMEMORY;
    }
    *adapter = reinterpret_cast<IDXGIAdapter *>(created);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE factory_enum_adapters1(IDXGIFactory1 *iface,
                                                   UINT index,
                                                   IDXGIAdapter1 **adapter) noexcept {
    if (!adapter) {
        return DXGI_ERROR_INVALID_CALL;
    }
    *adapter = nullptr;
    FactoryObject *factory = owner(iface);
    if (index >= factory->context->adapters().size()) {
        return DXGI_ERROR_NOT_FOUND;
    }
    *adapter = make_adapter(factory->context, index, iface);
    return *adapter ? S_OK : E_OUTOFMEMORY;
}

BOOL STDMETHODCALLTYPE factory_is_current(IDXGIFactory1 *) noexcept {
    return TRUE;
}

HRESULT STDMETHODCALLTYPE factory_get_parent(IDXGIFactory1 *, REFIID,
                                               void **parent) noexcept {
    if (!parent) {
        return E_POINTER;
    }
    *parent = nullptr;
    return E_NOINTERFACE;
}

#define NOTIMPL_FACTORY_SLOT(name) \
    abi::NotImplementedSlot<decltype(IDXGIFactory1Vtbl::name)>::invoke

IDXGIFactory1Vtbl factory_vtable{
    .QueryInterface = factory_query_interface,
    .AddRef = factory_add_ref,
    .Release = factory_release,
    .SetPrivateData = NOTIMPL_FACTORY_SLOT(SetPrivateData),
    .SetPrivateDataInterface = NOTIMPL_FACTORY_SLOT(SetPrivateDataInterface),
    .GetPrivateData = NOTIMPL_FACTORY_SLOT(GetPrivateData),
    .GetParent = factory_get_parent,
    .EnumAdapters = factory_enum_adapters,
    .MakeWindowAssociation = NOTIMPL_FACTORY_SLOT(MakeWindowAssociation),
    .GetWindowAssociation = NOTIMPL_FACTORY_SLOT(GetWindowAssociation),
    .CreateSwapChain = NOTIMPL_FACTORY_SLOT(CreateSwapChain),
    .CreateSoftwareAdapter = NOTIMPL_FACTORY_SLOT(CreateSoftwareAdapter),
    .EnumAdapters1 = factory_enum_adapters1,
    .IsCurrent = factory_is_current,
};

#undef NOTIMPL_FACTORY_SLOT

} // namespace
} // namespace natived3d12::dxgi

extern "C" HRESULT STDMETHODCALLTYPE CreateDXGIFactory1(REFIID iid,
                                                           void **factory) {
    using namespace natived3d12;
    if (!factory) {
        return E_POINTER;
    }
    *factory = nullptr;
    if (!abi::equal_guid(iid, IID_IUnknown) && !abi::equal_guid(iid, IID_IDXGIObject) &&
        !abi::equal_guid(iid, IID_IDXGIFactory) && !abi::equal_guid(iid, IID_IDXGIFactory1)) {
        return E_NOINTERFACE;
    }

    std::string error;
    auto context = backend::get_runtime(error);
    if (!context) {
        return DXGI_ERROR_UNSUPPORTED;
    }

    auto *created = new (std::nothrow) dxgi::FactoryObject();
    if (!created) {
        return E_OUTOFMEMORY;
    }
    created->iface.lpVtbl = &dxgi::factory_vtable;
    created->context = std::move(context);
    *factory = &created->iface;
    return S_OK;
}
