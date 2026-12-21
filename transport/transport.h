#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "printers/protocols.h"

struct DeviceRecord {
    std::string id;
    std::string name;
    std::string address;
    std::string spp_address;
    protocols::PrinterKind kind = protocols::PrinterKind::None;
    int rssi = -60;
    int battery = -1;
    std::string transport;
    bool demo = false;
};

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual bool connect(const DeviceRecord& device, std::string& error) = 0;
    virtual void disconnect() = 0;
    virtual bool isConnected() const = 0;
    virtual bool write(const uint8_t* data, size_t size, int timeout_ms, std::string& error) = 0;
    virtual bool read(std::vector<uint8_t>& out, int timeout_ms, std::string& error) = 0;
    virtual std::string activeTransport() const = 0;
};
