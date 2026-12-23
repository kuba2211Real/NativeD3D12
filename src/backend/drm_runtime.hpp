#pragma once

#include <windows.h>
#include <amdgpu.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace natived3d12::backend {

struct AdapterInfo {
    std::string name;
    std::string driver;
    std::string render_node;
    uint16_t vendor_id = 0;
    uint16_t device_id = 0;
    LUID luid{};
};

class DrmRuntime final {
public:
    static std::shared_ptr<DrmRuntime> create(std::string &error) noexcept;
    const std::vector<AdapterInfo> &adapters() const noexcept { return adapters_; }

private:
    std::vector<AdapterInfo> adapters_;
};

class DrmDevice final {
public:
    static std::shared_ptr<DrmDevice> open(const AdapterInfo &adapter,
                                           std::string &error) noexcept;
    ~DrmDevice();
    bool has_amdgpu_backend() const noexcept { return amdgpu_device_ != nullptr; }
    amdgpu_device_handle amdgpu_device() const noexcept { return amdgpu_device_; }
    DrmDevice(const DrmDevice &) = delete;
    DrmDevice &operator=(const DrmDevice &) = delete;

private:
    explicit DrmDevice(int fd) noexcept : fd_(fd) {}
    int fd_ = -1;
    amdgpu_device_handle amdgpu_device_ = nullptr;
};

class DrmQueueContext final {
public:
    static std::shared_ptr<DrmQueueContext> create(
        std::shared_ptr<DrmDevice> device, std::string &error) noexcept;
    ~DrmQueueContext();
    DrmQueueContext(const DrmQueueContext &) = delete;
    DrmQueueContext &operator=(const DrmQueueContext &) = delete;

private:
    DrmQueueContext(std::shared_ptr<DrmDevice> device,
                    amdgpu_context_handle context) noexcept
        : device_(std::move(device)), context_(context) {}
    std::shared_ptr<DrmDevice> device_;
    amdgpu_context_handle context_ = nullptr;
};

std::shared_ptr<DrmRuntime> get_runtime(std::string &error) noexcept;

} // namespace natived3d12::backend
