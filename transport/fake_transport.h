#pragma once

#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "transport/transport.h"

struct FakeFaults {
    size_t fail_after_bytes = static_cast<size_t>(-1);
    bool disconnect_on_fail = false;
    bool silent = false;
    int delay_ms = 0;
};

class FakeTransport : public ITransport {
public:
    explicit FakeTransport(FakeFaults faults = FakeFaults());

    bool connect(const DeviceRecord& device, std::string& error) override;
    void disconnect() override;
    bool isConnected() const override;
    bool write(const uint8_t* data, size_t size, int timeout_ms, std::string& error) override;
    bool read(std::vector<uint8_t>& out, int timeout_ms, std::string& error) override;
    std::string activeTransport() const override;

    const std::vector<uint8_t>& sentBytes() const { return sent_; }
    void clearSent() { sent_.clear(); }
    bool simulateDisconnect();
    size_t bytesWritten() const { return sent_.size(); }

private:
    void queueResponse(const std::vector<uint8_t>& response);

    mutable std::mutex mutex_;
    bool connected_ = false;
    std::string address_;
    std::string kind_;
    FakeFaults faults_;
    std::vector<uint8_t> sent_;
    std::deque<std::vector<uint8_t>> responses_;
};
