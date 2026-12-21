#include "transport/manager.h"

#include <cstdlib>

#include "platform/log.h"
#include "platform/paths.h"
#include "transport/bluez.h"
#include "transport/fake_transport.h"

namespace {

FakeFaults faultsFromEnv() {
    FakeFaults faults;
    const std::string mode = platform::env("THERMOPRINT_FAKE_FAULT");
    if (mode == "timeout") {
        faults.silent = true;
    } else if (mode == "disconnect") {
        faults.fail_after_bytes = 1024;
        faults.disconnect_on_fail = true;
    } else if (mode == "error") {
        faults.fail_after_bytes = 1024;
    }
    const std::string after = platform::env("THERMOPRINT_FAKE_FAIL_AFTER");
    if (!after.empty()) {
        faults.fail_after_bytes = static_cast<size_t>(std::strtoull(after.c_str(), nullptr, 10));
    }
    const std::string delay = platform::env("THERMOPRINT_FAKE_DELAY_MS");
    if (!delay.empty()) {
        faults.delay_ms = std::atoi(delay.c_str());
    }
    return faults;
}

}  // namespace

PrinterManager::PrinterManager() {
    std::lock_guard<std::mutex> lock(mutex_);
    devices_ = demoDevices();
}

PrinterManager::~PrinterManager() {
    bluez::stopDiscovery();
    if (scan_thread_.joinable()) {
        scan_thread_.join();
    }
    if (connect_thread_.joinable()) {
        connect_thread_.join();
    }
    if (transport_) {
        transport_->disconnect();
    }
}

std::vector<PrinterDevice> PrinterManager::demoDevices() {
    std::vector<PrinterDevice> result;
    {
        PrinterDevice device;
        device.record.id = "demo-d11s";
        device.record.name = "Fichero D11S";
        device.record.address = "demo:00:00:00:00:01";
        device.record.kind = protocols::PrinterKind::FicheroD11s;
        device.record.rssi = -48;
        device.record.battery = 82;
        device.record.transport = "Demo";
        device.record.demo = true;
        device.battery = 82;
        result.push_back(device);
    }
    {
        PrinterDevice device;
        device.record.id = "demo-cat";
        device.record.name = "Cat GT01";
        device.record.address = "demo:00:00:00:00:02";
        device.record.kind = protocols::PrinterKind::Cat;
        device.record.rssi = -61;
        device.record.battery = -1;
        device.record.transport = "Demo";
        device.record.demo = true;
        device.battery = -1;
        result.push_back(device);
    }
    return result;
}

void PrinterManager::startScan(bool continuous) {
    if (scanning_.exchange(true)) {
        return;
    }
    if (scan_thread_.joinable()) {
        scan_thread_.join();
    }
    logging::info("Scanning for printers");
    scan_thread_ = std::thread(&PrinterManager::scanThread, this, continuous);
}

void PrinterManager::stopDiscovery() { bluez::stopDiscovery(); }

void PrinterManager::scanThread(bool continuous) {
    std::vector<PrinterDevice> found = demoDevices();
    std::vector<DeviceRecord> real;
    std::string error;
    int timeout_ms = 1500;
    const std::string override_ms = platform::env("THERMOPRINT_BT_SCAN_MS");
    if (!override_ms.empty()) {
        timeout_ms = std::atoi(override_ms.c_str());
    }
    const bool scanned = bluez::scan(timeout_ms, continuous, real, error);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        last_scan_error_ = scanned ? std::string() : error;
    }
    if (scanned) {
        for (const DeviceRecord& record : real) {
            PrinterDevice device;
            device.record = record;
            device.battery = record.battery;
            found.push_back(device);
        }
        logging::info("Bluetooth scan found " + std::to_string(real.size()) + " device(s)");
    } else {
        logging::warn("Bluetooth scan skipped: " + error);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        devices_ = std::move(found);
    }
    scanning_.store(false);
    scan_generation_.fetch_add(1);
}

std::vector<PrinterDevice> PrinterManager::devices() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<PrinterDevice> copy = devices_;
    for (PrinterDevice& device : copy) {
        if (connected_.load() && device.record.id == connected_id_) {
            device.battery = connected_battery_;
        }
    }
    return copy;
}

bool PrinterManager::connectAsync(const std::string& id) {
    if (connecting_.load() || connected_.load()) {
        return false;
    }
    if (connect_thread_.joinable()) {
        connect_thread_.join();
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        connecting_id_ = id;
        last_error_.clear();
    }
    connecting_.store(true);
    connect_thread_ = std::thread(&PrinterManager::connectThread, this, id);
    return true;
}

void PrinterManager::connectThread(std::string id) {
    bluez::stopDiscovery();
    PrinterDevice selected;
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const PrinterDevice& device : devices_) {
            if (device.record.id == id) {
                selected = device;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_ = "printer not found";
        connecting_.store(false);
        return;
    }
    std::unique_ptr<ITransport> transport;
    if (selected.record.demo) {
        transport = std::make_unique<FakeTransport>(faultsFromEnv());
    } else {
        transport = std::make_unique<BlueZTransport>();
    }
    logging::info("Connecting to " + selected.record.name + " (" + selected.record.id + ")");
    std::string error;
    if (!transport->connect(selected.record, error)) {
        logging::warn("Connection failed: " + error);
        std::lock_guard<std::mutex> lock(mutex_);
        last_error_ = error.empty() ? "connection failed" : error;
        connecting_.store(false);
        return;
    }
    int battery = selected.record.battery;
    if (selected.record.kind == protocols::PrinterKind::FicheroD11s) {
        const uint8_t query[] = {0x10, 0xFF, 0x50, 0xF1};
        std::string query_error;
        if (transport->write(query, sizeof(query), 1500, query_error)) {
            std::vector<uint8_t> response;
            std::string read_error;
            if (transport->read(response, 1500, read_error) && response.size() >= 2) {
                battery = response[1];
            }
        }
    } else {
        battery = -1;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        transport_ = std::move(transport);
        connected_id_ = selected.record.id;
        connected_name_ = selected.record.name;
        connected_transport_ = transport_->activeTransport();
        connected_battery_ = battery;
        connecting_id_.clear();
        last_error_.clear();
    }
    connected_.store(true);
    connecting_.store(false);
    logging::info("Connected to " + selected.record.name + " via " + connected_transport_);
}

void PrinterManager::disconnect() {
    if (connecting_.load()) {
        return;
    }
    if (connect_thread_.joinable()) {
        connect_thread_.join();
    }
    std::unique_ptr<ITransport> old;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        old = std::move(transport_);
        connected_id_.clear();
        connected_name_.clear();
        connected_transport_.clear();
        connected_battery_ = -1;
    }
    if (old) {
        old->disconnect();
    }
    connected_.store(false);
    logging::info("Disconnected");
}

std::string PrinterManager::connectedId() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_id_;
}

std::string PrinterManager::connectedName() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_name_;
}

std::string PrinterManager::connectedTransport() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_transport_;
}

int PrinterManager::connectedBattery() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_battery_;
}

std::string PrinterManager::connectingId() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connecting_id_;
}

std::string PrinterManager::lastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

std::string PrinterManager::lastScanError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_scan_error_;
}

ITransport* PrinterManager::transport() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return transport_.get();
}
