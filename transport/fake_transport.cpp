#include "transport/fake_transport.h"

#include <chrono>
#include <cstring>
#include <thread>

#include "platform/log.h"

namespace {

const uint8_t kCatReady[] = {0x51, 0x78, 0xAE, 0x01, 0x01, 0x00, 0x00, 0x00, 0xFF};

bool containsSequence(const std::vector<uint8_t>& haystack, const std::vector<uint8_t>& needle) {
    if (needle.empty() || haystack.size() < needle.size()) {
        return false;
    }
    for (size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        if (std::memcmp(haystack.data() + i, needle.data(), needle.size()) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

FakeTransport::FakeTransport(FakeFaults faults) : faults_(faults) {}

bool FakeTransport::connect(const DeviceRecord& device, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (device.id.rfind("demo-", 0) != 0) {
        error = "demo transport supports demo devices only";
        return false;
    }
    connected_ = true;
    address_ = device.address;
    kind_ = device.kind == protocols::PrinterKind::FicheroD11s ? "fichero" : "cat";
    sent_.clear();
    responses_.clear();
    logging::info("FakeTransport connected to " + device.name);
    return true;
}

void FakeTransport::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (connected_) {
        logging::info("FakeTransport disconnected");
    }
    connected_ = false;
    responses_.clear();
}

bool FakeTransport::isConnected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

std::string FakeTransport::activeTransport() const {
    return "Demo";
}

bool FakeTransport::simulateDisconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) {
        return false;
    }
    connected_ = false;
    responses_.clear();
    return true;
}

void FakeTransport::queueResponse(const std::vector<uint8_t>& response) {
    responses_.push_back(response);
}

bool FakeTransport::write(const uint8_t* data, size_t size, int timeout_ms, std::string& error) {
    (void)timeout_ms;
    const int delay_ms = faults_.delay_ms;
    if (delay_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) {
        error = "printer disconnected";
        return false;
    }
    if (size == 0) {
        return true;
    }
    if (faults_.fail_after_bytes != static_cast<size_t>(-1) && sent_.size() + size > faults_.fail_after_bytes) {
        error = "simulated write failure";
        if (faults_.disconnect_on_fail) {
            connected_ = false;
        }
        return false;
    }
    sent_.insert(sent_.end(), data, data + size);

    if (!faults_.silent) {
        const std::vector<uint8_t> chunk(data, data + size);
        if (kind_ == "fichero") {
            const std::vector<uint8_t> battery = {0x10, 0xFF, 0x50, 0xF1};
            const std::vector<uint8_t> stop = {0x10, 0xFF, 0xFE, 0x45};
            const std::vector<uint8_t> form = {0x1D, 0x0C};
            if (containsSequence(chunk, battery)) {
                queueResponse({0x01, 82});
            }
            if (containsSequence(chunk, stop) || containsSequence(chunk, form)) {
                queueResponse({0x10, 0xFF, 0xFE, 0x00});
            }
        } else if (kind_ == "cat") {
            const std::vector<uint8_t> dev_state = {0x51, 0x78, 0xA3};
            if (containsSequence(chunk, dev_state)) {
                queueResponse(std::vector<uint8_t>(std::begin(kCatReady), std::end(kCatReady)));
            }
        }
    }
    return true;
}

bool FakeTransport::read(std::vector<uint8_t>& out, int timeout_ms, std::string& error) {
    (void)timeout_ms;
    std::lock_guard<std::mutex> lock(mutex_);
    out.clear();
    if (!connected_) {
        error = "printer disconnected";
        return false;
    }
    if (faults_.silent || responses_.empty()) {
        error.clear();
        return false;
    }
    out = std::move(responses_.front());
    responses_.pop_front();
    return true;
}
