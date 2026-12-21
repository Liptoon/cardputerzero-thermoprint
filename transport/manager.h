#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "transport/transport.h"

struct PrinterDevice {
    DeviceRecord record;
    int battery = -1;
};

class PrinterManager {
public:
    PrinterManager();
    ~PrinterManager();

    void startScan(bool continuous = true);
    void stopDiscovery();
    bool isScanning() const { return scanning_.load(); }
    unsigned scanGeneration() const { return scan_generation_.load(); }
    std::vector<PrinterDevice> devices() const;

    bool connectAsync(const std::string& id);
    void disconnect();
    bool isConnecting() const { return connecting_.load(); }
    bool isConnected() const { return connected_.load(); }
    std::string connectedId() const;
    std::string connectedName() const;
    std::string connectedTransport() const;
    int connectedBattery() const;
    std::string connectingId() const;
    std::string lastError() const;
    std::string lastScanError() const;
    ITransport* transport() const;

private:
    void scanThread(bool continuous);
    void connectThread(std::string id);
    static std::vector<PrinterDevice> demoDevices();

    mutable std::mutex mutex_;
    std::vector<PrinterDevice> devices_;
    std::unique_ptr<ITransport> transport_;
    std::thread scan_thread_;
    std::thread connect_thread_;
    std::atomic<bool> scanning_{false};
    std::atomic<unsigned> scan_generation_{0};
    std::atomic<bool> connecting_{false};
    std::atomic<bool> connected_{false};
    std::string connected_id_;
    std::string connected_name_;
    std::string connected_transport_;
    std::string connecting_id_;
    std::string last_error_;
    std::string last_scan_error_;
    int connected_battery_ = -1;
};
