#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "transport/transport.h"

namespace bluez {

bool scan(int timeout_ms, bool continuous, std::vector<DeviceRecord>& out, std::string& error);
void stopDiscovery();
std::string bleToClassicAddress(const std::string& address);

}  // namespace bluez

class BlueZTransport : public ITransport {
public:
    BlueZTransport();
    ~BlueZTransport() override;

    bool connect(const DeviceRecord& device, std::string& error) override;
    void disconnect() override;
    bool isConnected() const override;
    bool write(const uint8_t* data, size_t size, int timeout_ms, std::string& error) override;
    bool read(std::vector<uint8_t>& out, int timeout_ms, std::string& error) override;
    std::string activeTransport() const override;
    long handleBusMessage(void* message);

private:
    bool connectSpp(const std::string& mac, std::string& error);
    bool connectBle(const DeviceRecord& device, std::string& error);
    bool writeSpp(const uint8_t* data, size_t size, int timeout_ms, std::string& error);
    bool writeBle(const uint8_t* data, size_t size, int timeout_ms, std::string& error);
    bool readSpp(int fd, std::vector<uint8_t>& out, int timeout_ms, std::string& error);
    bool readBle(std::vector<uint8_t>& out, int timeout_ms, std::string& error);

    mutable std::mutex mutex_;
    int spp_fd_ = -1;
    void* bus_ = nullptr;
    void* filter_slot_ = nullptr;
    std::string device_path_;
    std::string notify_path_;
    std::string write_path_;
    bool write_with_response_ = false;
    bool connected_ = false;
    std::string active_transport_;
    std::vector<uint8_t> notify_buffer_;
};
