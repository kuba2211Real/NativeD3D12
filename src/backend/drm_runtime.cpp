#include "backend/drm_runtime.hpp"

#include <xf86drm.h>
#include <amdgpu_drm.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace natived3d12::backend {
namespace {

std::mutex runtime_mutex;
std::weak_ptr<DrmRuntime> shared_runtime;

struct DeviceList {
    std::array<drmDevicePtr, 64> entries{};
    int count = 0;
    ~DeviceList() {
        if (count > 0) drmFreeDevices(entries.data(), count);
    }
};

std::string basename(const char *path) {
    if (!path) return {};
    const char *slash = std::strrchr(path, '/');
    return slash ? slash + 1 : path;
}

LUID make_luid(const drmPciBusInfo &bus, const drmPciDeviceInfo &device) noexcept {
    LUID result{};
    result.LowPart = (static_cast<uint32_t>(bus.domain) << 16) |
                     (static_cast<uint32_t>(bus.bus) << 8) |
                     (static_cast<uint32_t>(bus.dev) << 3) | bus.func;
    result.HighPart = (static_cast<int32_t>(device.vendor_id) << 16) | device.device_id;
    return result;
}

} // namespace

std::shared_ptr<DrmRuntime> DrmRuntime::create(std::string &error) noexcept {
    try {
        auto runtime = std::shared_ptr<DrmRuntime>(new DrmRuntime());
        // libdrm requires a positive maximum even when callers only want the
        // count, so pass a bounded table sized well above a workstation GPU set.
        DeviceList devices;
        const int found = drmGetDevices2(0, devices.entries.data(), devices.entries.size());
        if (found == -ENOENT) return runtime;
        if (found < 0) {
            error = "libdrm could not enumerate DRM devices";
            return {};
        }
        devices.count = found;
        for (int i = 0; i < found; ++i) {
            drmDevicePtr device = devices.entries[static_cast<size_t>(i)];
            if (!device) continue;
            if ((device->available_nodes & (1 << DRM_NODE_RENDER)) == 0 ||
                !device->nodes[DRM_NODE_RENDER] || device->bustype != DRM_BUS_PCI ||
                !device->businfo.pci || !device->deviceinfo.pci) {
                continue;
            }

            AdapterInfo info;
            info.render_node = device->nodes[DRM_NODE_RENDER];
            info.vendor_id = device->deviceinfo.pci->vendor_id;
            info.device_id = device->deviceinfo.pci->device_id;
            info.luid = make_luid(*device->businfo.pci, *device->deviceinfo.pci);
            info.name = "PCI GPU " + basename(info.render_node.c_str()) + " (";
            std::ostringstream ids;
            ids << "vendor 0x" << std::hex << info.vendor_id << ", device 0x"
                << info.device_id << ')';
            info.name += ids.str();

            const int fd = open(info.render_node.c_str(), O_RDWR | O_CLOEXEC);
            if (fd >= 0) {
                drmVersionPtr version = drmGetVersion(fd);
                if (version) {
                    if (version->name && version->name_len > 0) {
                        info.driver.assign(version->name,
                                           static_cast<size_t>(version->name_len));
                    }
                    drmFreeVersion(version);
                }
                close(fd);
            }
            runtime->adapters_.push_back(std::move(info));
        }
        return runtime;
    } catch (const std::bad_alloc &) {
        error = "Out of memory while enumerating DRM render nodes";
    } catch (...) {
        error = "Unexpected error while enumerating DRM render nodes";
    }
    return {};
}

std::shared_ptr<DrmDevice> DrmDevice::open(const AdapterInfo &adapter,
                                           std::string &error) noexcept {
    const int fd = ::open(adapter.render_node.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        error = "Cannot open " + adapter.render_node + ": " + std::strerror(errno);
        return {};
    }
    try {
        auto device = std::shared_ptr<DrmDevice>(new DrmDevice(fd));
        if (adapter.driver == "amdgpu") {
            uint32_t major = 0;
            uint32_t minor = 0;
            const int result = amdgpu_device_initialize(
                fd, &major, &minor, &device->amdgpu_device_);
            if (result != 0) {
                device->amdgpu_device_ = nullptr;
            }
        }
        return device;
    } catch (...) {
        close(fd);
        error = "Out of memory while opening the DRM render node";
        return {};
    }
}

DrmDevice::~DrmDevice() {
    if (amdgpu_device_) amdgpu_device_deinitialize(amdgpu_device_);
    if (fd_ >= 0) close(fd_);
}

std::shared_ptr<DrmQueueContext> DrmQueueContext::create(
    std::shared_ptr<DrmDevice> device, std::string &error) noexcept {
    if (!device || !device->has_amdgpu_backend()) {
        error = "The selected DRM driver has no implemented native queue backend";
        return {};
    }
    amdgpu_context_handle context = nullptr;
    const int result = amdgpu_cs_ctx_create2(device->amdgpu_device(),
                                              AMDGPU_CTX_PRIORITY_NORMAL, &context);
    if (result != 0) {
        error = "amdgpu could not create a native GPU context: " +
                std::string(std::strerror(-result));
        return {};
    }
    try {
        return std::shared_ptr<DrmQueueContext>(
            new DrmQueueContext(std::move(device), context));
    } catch (...) {
        amdgpu_cs_ctx_free(context);
        error = "Out of memory while creating an amdgpu queue context";
        return {};
    }
}

DrmQueueContext::~DrmQueueContext() {
    if (context_) amdgpu_cs_ctx_free(context_);
}

std::shared_ptr<DrmRuntime> get_runtime(std::string &error) noexcept {
    std::lock_guard lock(runtime_mutex);
    if (auto runtime = shared_runtime.lock()) return runtime;
    auto runtime = DrmRuntime::create(error);
    if (runtime) shared_runtime = runtime;
    return runtime;
}

} // namespace natived3d12::backend
