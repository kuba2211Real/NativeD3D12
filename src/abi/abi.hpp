#pragma once

// The public interface definitions and GUID values come from the platform's
// Direct3D/DXGI headers. CINTERFACE exposes those same COM vtables to this
// implementation without introducing a private C++ ABI for interface calls.
#ifndef CINTERFACE
#define CINTERFACE
#endif
#ifndef COBJMACROS
#define COBJMACROS
#endif

#include <d3d12.h>
#include <dxgi1_6.h>

#include <cstring>
#include <type_traits>
#include <tuple>
#include <utility>

namespace natived3d12::abi {

inline bool equal_guid(REFGUID left, REFGUID right) noexcept {
    return std::memcmp(&left, &right, sizeof(GUID)) == 0;
}

template <typename FunctionPointer>
struct NotImplementedSlot;

template <typename Return, typename... Args>
struct NotImplementedSlot<Return (STDMETHODCALLTYPE *)(Args...)> {
    static Return STDMETHODCALLTYPE invoke(Args... args) noexcept {
        (static_cast<void>(args), ...);
        if constexpr (std::is_same_v<Return, HRESULT>) {
            return E_NOTIMPL;
        } else if constexpr (!std::is_void_v<Return>) {
            return Return{};
        }
    }
};

template <typename FunctionPointer>
struct DeviceNotImplementedSlot;

} // namespace natived3d12::abi

namespace natived3d12::d3d12 {
void mark_device_removed(ID3D12Device *device, HRESULT reason) noexcept;
}

namespace natived3d12::abi {

template <typename Return, typename... Args>
struct DeviceNotImplementedSlot<Return (STDMETHODCALLTYPE *)(Args...)> {
    static Return STDMETHODCALLTYPE invoke(Args... args) noexcept {
        if constexpr (std::is_same_v<Return, HRESULT>) {
            return E_NOTIMPL;
        } else {
            if constexpr (sizeof...(Args) > 0) {
                auto arguments = std::forward_as_tuple(args...);
                auto *self = std::get<0>(arguments);
                auto *device = reinterpret_cast<ID3D12Device *>(self);
                // Device-only unsupported calls have no success path. Value
                // and void methods are kept explicit and fail the device.
                natived3d12::d3d12::mark_device_removed(device, E_NOTIMPL);
            }
            if constexpr (!std::is_void_v<Return>) {
                return Return{};
            }
        }
    }

};

} // namespace natived3d12::abi
