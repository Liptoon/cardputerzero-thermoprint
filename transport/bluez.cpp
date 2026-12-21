#include "transport/bluez.h"

#include <bluetooth/bluetooth.h>
#include <bluetooth/rfcomm.h>
#include <bluetooth/sdp.h>
#include <bluetooth/sdp_lib.h>
#include <poll.h>
#include <systemd/sd-bus.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <thread>
#include <vector>

#include "platform/log.h"

namespace {

using Clock = std::chrono::steady_clock;

int remainingMs(Clock::time_point deadline) {
    const auto now = Clock::now();
    if (now >= deadline) {
        return 0;
    }
    return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string normalizeUuid(std::string value) {
    value = lower(value);
    if (value.size() == 4) {
        return "0000" + value + "-0000-1000-8000-00805f9b34fb";
    }
    if (value.size() == 8) {
        return value + "-0000-1000-8000-00805f9b34fb";
    }
    return value;
}

bool startsWithAny(const std::string& text, const std::vector<std::string>& prefixes) {
    for (const std::string& prefix : prefixes) {
        if (text.rfind(prefix, 0) == 0) {
            return true;
        }
    }
    return false;
}

protocols::PrinterKind classifyName(const std::string& name, bool* matched) {
    *matched = false;
    const std::string n = lower(name);
    if (n.rfind("fichero", 0) == 0 || n.rfind("fischero", 0) == 0) {
        *matched = true;
        return protocols::PrinterKind::FicheroD11s;
    }
    static const std::vector<std::string> cat_prefixes = {
        "gb01", "gb02", "gb03", "gt01", "yt01", "mx05", "mx06", "mx08", "mx10", "mxtp",
    };
    if (startsWithAny(n, cat_prefixes)) {
        *matched = true;
        return protocols::PrinterKind::Cat;
    }
    return protocols::PrinterKind::None;
}

struct BzObject {
    std::string path;
    std::string iface;
    std::string address;
    std::string name;
    std::string alias;
    std::string uuid;
    std::string device;
    std::string service;
    std::string flags;
    bool paired = false;
    bool connected = false;
    bool services_resolved = false;
    bool has_rssi = false;
    int rssi = 0;
    bool has_battery = false;
    int battery = -1;
};

std::string variantSignature(char type, const char* contents) {
    if (type == SD_BUS_TYPE_ARRAY && contents != nullptr) {
        return std::string("a") + contents;
    }
    if (type == SD_BUS_TYPE_STRUCT && contents != nullptr) {
        return std::string("(") + contents + ")";
    }
    return std::string(1, type);
}

void parseProps(sd_bus_message* message, BzObject& object) {
    while (sd_bus_message_enter_container(message, SD_BUS_TYPE_DICT_ENTRY, "sv") > 0) {
        const char* key = nullptr;
        if (sd_bus_message_read(message, "s", &key) < 0) {
            break;
        }
        if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT, nullptr) < 0) {
            sd_bus_message_exit_container(message);
            continue;
        }
        char type = 0;
        const char* contents = nullptr;
        sd_bus_message_peek_type(message, &type, &contents);
        const std::string prop = key != nullptr ? key : "";
        const bool device = object.iface == "org.bluez.Device1";
        const bool service = object.iface == "org.bluez.GattService1";
        const bool characteristic = object.iface == "org.bluez.GattCharacteristic1";
        const bool battery = object.iface == "org.bluez.Battery1";

        if (type == SD_BUS_TYPE_STRING || type == SD_BUS_TYPE_OBJECT_PATH) {
            const char* value = nullptr;
            if (type == SD_BUS_TYPE_OBJECT_PATH) {
                sd_bus_message_read(message, "o", &value);
            } else {
                sd_bus_message_read(message, "s", &value);
            }
            const std::string text = value != nullptr ? value : "";
            if (device) {
                if (prop == "Address") {
                    object.address = text;
                } else if (prop == "Name") {
                    object.name = text;
                } else if (prop == "Alias") {
                    object.alias = text;
                }
            } else if (service) {
                if (prop == "UUID") {
                    object.uuid = text;
                } else if (prop == "Device") {
                    object.device = text;
                }
            } else if (characteristic) {
                if (prop == "UUID") {
                    object.uuid = text;
                } else if (prop == "Service") {
                    object.service = text;
                }
            }
        } else if (type == SD_BUS_TYPE_BOOLEAN) {
            int value = 0;
            sd_bus_message_read(message, "b", &value);
            if (device && prop == "Paired") {
                object.paired = value != 0;
            } else if (device && prop == "Connected") {
                object.connected = value != 0;
            } else if (device && prop == "ServicesResolved") {
                object.services_resolved = value != 0;
            }
        } else if (type == SD_BUS_TYPE_INT16) {
            int16_t value = 0;
            sd_bus_message_read(message, "n", &value);
            if (device && prop == "RSSI") {
                object.rssi = value;
                object.has_rssi = true;
            }
        } else if (type == SD_BUS_TYPE_BYTE) {
            uint8_t value = 0;
            sd_bus_message_read(message, "y", &value);
            if (battery && prop == "Percentage") {
                object.battery = value;
                object.has_battery = true;
            }
        } else if (type == SD_BUS_TYPE_ARRAY && contents != nullptr && std::strcmp(contents, "s") == 0 &&
                   prop == "Flags" && characteristic) {
            sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY, "s");
            const char* flag = nullptr;
            std::string flags;
            while (sd_bus_message_read(message, "s", &flag) > 0) {
                if (!flags.empty()) {
                    flags += ",";
                }
                flags += flag != nullptr ? flag : "";
            }
            sd_bus_message_exit_container(message);
            object.flags = flags;
        } else {
            sd_bus_message_skip(message, variantSignature(type, contents).c_str());
        }
        sd_bus_message_exit_container(message);
        sd_bus_message_exit_container(message);
    }
}

bool getManagedObjects(sd_bus* bus, std::vector<BzObject>& objects, std::string& error) {
    objects.clear();
    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    int r = sd_bus_call_method(bus, "org.bluez", "/", "org.freedesktop.DBus.ObjectManager",
                               "GetManagedObjects", &err, &reply, "");
    if (r < 0) {
        error = err.message != nullptr ? err.message : std::strerror(-r);
        sd_bus_error_free(&err);
        return false;
    }
    sd_bus_error_free(&err);
    r = sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "{oa{sa{sv}}}");
    if (r <= 0) {
        if (r < 0) {
            error = "D-Bus parse error: GetManagedObjects";
        }
        sd_bus_message_unref(reply);
        return r == 0;
    }
    while (sd_bus_message_enter_container(reply, SD_BUS_TYPE_DICT_ENTRY, "oa{sa{sv}}") > 0) {
        const char* path = nullptr;
        if (sd_bus_message_read(reply, "o", &path) < 0) {
            error = "D-Bus parse error: object path";
            sd_bus_message_unref(reply);
            return false;
        }
        r = sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "{sa{sv}}");
        if (r < 0) {
            error = "D-Bus parse error: interfaces";
            sd_bus_message_unref(reply);
            return false;
        }
        if (r > 0) {
            while (sd_bus_message_enter_container(reply, SD_BUS_TYPE_DICT_ENTRY, "sa{sv}") > 0) {
                const char* iface = nullptr;
                if (sd_bus_message_read(reply, "s", &iface) < 0) {
                    error = "D-Bus parse error: interface";
                    sd_bus_message_unref(reply);
                    return false;
                }
                BzObject object;
                object.path = path != nullptr ? path : "";
                object.iface = iface != nullptr ? iface : "";
                if (sd_bus_message_enter_container(reply, SD_BUS_TYPE_ARRAY, "{sv}") > 0) {
                    parseProps(reply, object);
                    sd_bus_message_exit_container(reply);
                }
                objects.push_back(std::move(object));
                sd_bus_message_exit_container(reply);
            }
            sd_bus_message_exit_container(reply);
        }
        sd_bus_message_exit_container(reply);
    }
    sd_bus_message_unref(reply);
    return true;
}

std::string findDevicePath(sd_bus* bus, const std::string& address) {
    std::vector<BzObject> objects;
    std::string error;
    if (!getManagedObjects(bus, objects, error)) {
        return {};
    }
    const std::string wanted = lower(address);
    for (const BzObject& object : objects) {
        if (object.iface == "org.bluez.Device1" && lower(object.address) == wanted) {
            return object.path;
        }
    }
    for (const BzObject& object : objects) {
        if (object.iface == "org.bluez.Adapter1") {
            std::string suffix = wanted;
            std::replace(suffix.begin(), suffix.end(), ':', '_');
            return object.path + "/dev_" + suffix;
        }
    }
    return {};
}

std::string findAdapterPath(sd_bus* bus, std::string& error) {
    std::vector<BzObject> objects;
    if (!getManagedObjects(bus, objects, error)) {
        return {};
    }
    for (const BzObject& object : objects) {
        if (object.iface == "org.bluez.Adapter1") {
            return object.path;
        }
    }
    return {};
}

bool supportsFlag(const std::string& flags, const std::string& wanted) {
    std::string token;
    for (size_t i = 0; i <= flags.size(); ++i) {
        if (i == flags.size() || flags[i] == ',') {
            if (token == wanted) {
                return true;
            }
            token.clear();
        } else {
            token.push_back(flags[i]);
        }
    }
    return false;
}

struct ServiceDef {
    const char* service;
    const char* write_char;
    const char* notify_char;
};

const ServiceDef kFicheroServices[] = {
    {"000018f0-0000-1000-8000-00805f9b34fb", "00002af1-0000-1000-8000-00805f9b34fb",
     "00002af0-0000-1000-8000-00805f9b34fb"},
    {"0000ff00-0000-1000-8000-00805f9b34fb", "0000ff02-0000-1000-8000-00805f9b34fb",
     "0000ff01-0000-1000-8000-00805f9b34fb"},
    {"e7810a71-73ae-499d-8c15-faa9aef0c3f2", "bef8d6c9-9c25-11e1-9125-0800200c9a66",
     "bef8d6c9-9c25-11e1-9125-0800200c9a66"},
    {"49535343-fe7d-4ae5-8fa9-9fafd205e455", "49535343-8841-43f4-a8d4-ecbe34729bb3",
     "49535343-1e4d-4bd9-ba61-23c647249616"},
    {"0000fee7-0000-1000-8000-00805f9b34fb", "0000fee9-0000-1000-8000-00805f9b34fb",
     "0000fee8-0000-1000-8000-00805f9b34fb"},
};

const ServiceDef kCatServices[] = {
    {"0000ae30-0000-1000-8000-00805f9b34fb", "0000ae01-0000-1000-8000-00805f9b34fb",
     "0000ae02-0000-1000-8000-00805f9b34fb"},
    {"0000af30-0000-1000-8000-00805f9b34fb", "0000af01-0000-1000-8000-00805f9b34fb",
     "0000af02-0000-1000-8000-00805f9b34fb"},
};

int agentRequestPinCode(sd_bus_message* message, void* userdata, sd_bus_error* ret_error) {
    (void)userdata;
    (void)ret_error;
    const char* path = nullptr;
    sd_bus_message_read(message, "o", &path);
    logging::info(std::string("BlueZ agent: PIN requested by ") + (path != nullptr ? path : "device"));
    return sd_bus_reply_method_return(message, "s", "0000");
}

int agentRequestPasskey(sd_bus_message* message, void* userdata, sd_bus_error* ret_error) {
    (void)userdata;
    (void)ret_error;
    return sd_bus_reply_method_return(message, "u", 0U);
}

int agentAck(sd_bus_message* message, void* userdata, sd_bus_error* ret_error) {
    (void)message;
    (void)userdata;
    (void)ret_error;
    return 1;
}

const sd_bus_vtable kAgentVtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("RequestPinCode", "o", "s", agentRequestPinCode, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestPasskey", "o", "u", agentRequestPasskey, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestConfirmation", "ou", "", agentAck, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestAuthorization", "o", "", agentAck, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("AuthorizeService", "os", "", agentAck, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Cancel", "", "", agentAck, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Release", "", "", agentAck, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

void pairClassic(const std::string& mac) {
    sd_bus* bus = nullptr;
    if (sd_bus_open_system(&bus) < 0) {
        return;
    }
    sd_bus_set_method_call_timeout(bus, 20ULL * 1000000ULL);
    sd_bus_slot* slot = nullptr;
    sd_bus_add_object_vtable(bus, &slot, "/org/thermoprint/agent", "org.bluez.Agent1", kAgentVtable, nullptr);

    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    int r = sd_bus_call_method(bus, "org.bluez", "/org/bluez", "org.bluez.AgentManager1", "RegisterAgent", &err,
                               &reply, "os", "/org/thermoprint/agent", "KeyboardOnly");
    sd_bus_error_free(&err);
    if (reply != nullptr) {
        sd_bus_message_unref(reply);
        reply = nullptr;
    }
    if (r >= 0) {
        sd_bus_call_method(bus, "org.bluez", "/org/bluez", "org.bluez.AgentManager1", "RequestDefaultAgent", &err,
                           &reply, "o", "/org/thermoprint/agent");
        sd_bus_error_free(&err);
        if (reply != nullptr) {
            sd_bus_message_unref(reply);
            reply = nullptr;
        }
    }

    const std::string device_path = findDevicePath(bus, mac);
    if (!device_path.empty()) {
        r = sd_bus_call_method(bus, "org.bluez", device_path.c_str(), "org.bluez.Device1", "Pair", &err, &reply, "");
        if (r < 0 && err.name != nullptr && std::strcmp(err.name, "org.bluez.Error.AlreadyExists") != 0) {
            logging::warn(std::string("BlueZ Pair: ") + (err.message != nullptr ? err.message : "failed"));
        }
        sd_bus_error_free(&err);
        if (reply != nullptr) {
            sd_bus_message_unref(reply);
            reply = nullptr;
        }
        // Mark trusted so subsequent SPP connects do not need an agent prompt.
        sd_bus_message* set_msg = nullptr;
        if (sd_bus_message_new_method_call(bus, &set_msg, "org.bluez", device_path.c_str(),
                                           "org.freedesktop.DBus.Properties", "Set") >= 0) {
            sd_bus_message_append(set_msg, "ssv", "org.bluez.Device1", "Trusted", "b", 1);
            sd_bus_call(bus, set_msg, 5ULL * 1000000ULL, &err, &reply);
            sd_bus_error_free(&err);
            if (reply != nullptr) {
                sd_bus_message_unref(reply);
            }
            sd_bus_message_unref(set_msg);
        }
    }

    sd_bus_call_method(bus, "org.bluez", "/org/bluez", "org.bluez.AgentManager1", "UnregisterAgent", &err, &reply,
                       "o", "/org/thermoprint/agent");
    sd_bus_error_free(&err);
    if (reply != nullptr) {
        sd_bus_message_unref(reply);
    }
    if (slot != nullptr) {
        sd_bus_slot_unref(slot);
    }
    sd_bus_flush_close_unref(bus);
}

int sdpChannel(const std::string& mac) {
    bdaddr_t target{};
    bdaddr_t any{{0, 0, 0, 0, 0, 0}};
    if (str2ba(mac.c_str(), &target) != 0) {
        return 1;
    }
    sdp_session_t* session = sdp_connect(&any, &target, SDP_RETRY_IF_BUSY);
    if (session == nullptr) {
        return 1;
    }
    uuid_t spp_uuid;
    sdp_uuid16_create(&spp_uuid, SERIAL_PORT_SVCLASS_ID);
    sdp_list_t* search = sdp_list_append(nullptr, &spp_uuid);
    uint32_t range = 0x0000ffff;
    sdp_list_t* attribute = sdp_list_append(nullptr, &range);
    sdp_list_t* response = nullptr;
    int channel = 1;
    if (sdp_service_search_attr_req(session, search, SDP_ATTR_REQ_RANGE, attribute, &response) == 0) {
        for (sdp_list_t* item = response; item != nullptr; item = item->next) {
            sdp_record_t* record = static_cast<sdp_record_t*>(item->data);
            sdp_list_t* protocols = nullptr;
            if (sdp_get_access_protos(record, &protocols) == 0) {
                const int found = sdp_get_proto_port(protocols, RFCOMM_UUID);
                if (found > 0) {
                    channel = found;
                }
                sdp_list_free(protocols, nullptr);
            }
            sdp_record_free(record);
        }
    }
    sdp_list_free(response, nullptr);
    sdp_list_free(search, nullptr);
    sdp_list_free(attribute, nullptr);
    sdp_close(session);
    return channel;
}

bool setAdapterPowered(sd_bus* bus, const std::string& adapter, std::string& error) {
    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    const int r = sd_bus_call_method(bus, "org.bluez", adapter.c_str(), "org.freedesktop.DBus.Properties",
                                     "Set", &err, &reply, "ssv", "org.bluez.Adapter1", "Powered", "b", 1);
    if (r < 0) {
        error = err.message != nullptr ? err.message : "power on failed";
    }
    sd_bus_error_free(&err);
    if (reply != nullptr) {
        sd_bus_message_unref(reply);
    }
    return r >= 0;
}

std::mutex g_discovery_mutex;
sd_bus* g_discovery_bus = nullptr;
std::string g_discovery_adapter;
bool g_discovery_owned = false;

void releaseDiscoveryLocked() {
    if (g_discovery_bus != nullptr) {
        if (g_discovery_owned && !g_discovery_adapter.empty()) {
            sd_bus_error err = SD_BUS_ERROR_NULL;
            sd_bus_message* reply = nullptr;
            sd_bus_call_method(g_discovery_bus, "org.bluez", g_discovery_adapter.c_str(), "org.bluez.Adapter1",
                               "StopDiscovery", &err, &reply, "");
            sd_bus_error_free(&err);
            if (reply != nullptr) {
                sd_bus_message_unref(reply);
            }
        }
        sd_bus_flush_close_unref(g_discovery_bus);
        g_discovery_bus = nullptr;
    }
    g_discovery_adapter.clear();
    g_discovery_owned = false;
}

bool startDiscoveryLocked(sd_bus* bus, const std::string& adapter, bool& owned, std::string& error) {
    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    const int r = sd_bus_call_method(bus, "org.bluez", adapter.c_str(), "org.bluez.Adapter1", "StartDiscovery",
                                     &err, &reply, "");
    const bool in_progress =
        r < 0 && err.name != nullptr && std::strcmp(err.name, "org.bluez.Error.InProgress") == 0;
    if (r < 0 && !in_progress) {
        error = err.name != nullptr ? std::string(err.name) + ": " : "";
        error += err.message != nullptr ? err.message : "discovery failed";
    }
    sd_bus_error_free(&err);
    if (reply != nullptr) {
        sd_bus_message_unref(reply);
    }
    if (r >= 0) {
        owned = true;
        return true;
    }
    return in_progress;
}

bool ensureDiscovery(std::string& error) {
    std::lock_guard<std::mutex> lock(g_discovery_mutex);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (g_discovery_bus != nullptr) {
            bool owned = false;
            std::string retry_error;
            if (startDiscoveryLocked(g_discovery_bus, g_discovery_adapter, owned, retry_error)) {
                g_discovery_owned = owned || g_discovery_owned;
                return true;
            }
            releaseDiscoveryLocked();
        }
        sd_bus* bus = nullptr;
        const int opened = sd_bus_open_system(&bus);
        if (opened < 0) {
            error = std::string("D-Bus unavailable: ") + std::strerror(-opened);
            return false;
        }
        sd_bus_set_method_call_timeout(bus, 10ULL * 1000000ULL);
        std::string adapter_error;
        const std::string adapter = findAdapterPath(bus, adapter_error);
        if (adapter.empty()) {
            sd_bus_flush_close_unref(bus);
            error = adapter_error.empty() ? "no Bluetooth adapter (org.bluez not running?)" : adapter_error;
            return false;
        }
        std::string power_error;
        if (!setAdapterPowered(bus, adapter, power_error)) {
            logging::warn("BlueZ power on: " + power_error);
        }
        bool owned = false;
        if (!startDiscoveryLocked(bus, adapter, owned, error)) {
            if (!power_error.empty()) {
                error += " (" + power_error + ")";
            }
            logging::warn("BlueZ scan: " + error);
            sd_bus_flush_close_unref(bus);
            return false;
        }
        g_discovery_bus = bus;
        g_discovery_adapter = adapter;
        g_discovery_owned = owned;
        return true;
    }
    return false;
}
}  // namespace

namespace bluez {

std::string bleToClassicAddress(const std::string& address) {
    if (address.size() < 2) {
        return address;
    }
    std::string out = address;
    unsigned int first = 0;
    if (std::sscanf(address.c_str(), "%02X", &first) == 1) {
        char buffer[4];
        std::snprintf(buffer, sizeof(buffer), "%02X", first & 0xFE);
        out.replace(0, 2, buffer);
    }
    return out;
}

bool scan(int timeout_ms, bool continuous, std::vector<DeviceRecord>& out, std::string& error) {
    out.clear();
    error.clear();
    if (!ensureDiscovery(error)) {
        return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(std::max(200, timeout_ms)));
    if (!continuous) {
        stopDiscovery();
    }

    sd_bus* bus = nullptr;
    const int opened = sd_bus_open_system(&bus);
    if (opened < 0) {
        error = std::string("D-Bus unavailable: ") + std::strerror(-opened);
        return false;
    }
    sd_bus_set_method_call_timeout(bus, 10ULL * 1000000ULL);

    std::vector<BzObject> objects;
    if (!getManagedObjects(bus, objects, error)) {
        sd_bus_flush_close_unref(bus);
        return false;
    }
    std::vector<std::pair<std::string, int>> batteries;
    for (const BzObject& object : objects) {
        if (object.iface == "org.bluez.Battery1" && object.has_battery) {
            batteries.emplace_back(lower(object.path), object.battery);
        }
    }
    for (const BzObject& object : objects) {
        if (object.iface != "org.bluez.Device1") {
            continue;
        }
        const std::string display = !object.name.empty() ? object.name : object.alias;
        bool matched = false;
        const protocols::PrinterKind kind = classifyName(display, &matched);
        if (!matched || object.address.empty()) {
            continue;
        }
        logging::info("BlueZ device: " + display + " [" + object.address + "]");
        DeviceRecord record;
        record.address = object.address;
        record.id = "bt:" + lower(object.address);
        record.name = display;
        record.kind = kind;
        record.rssi = object.has_rssi ? object.rssi : -60;
        record.transport = kind == protocols::PrinterKind::FicheroD11s ? "SPP / BLE" : "BLE";
        record.spp_address = kind == protocols::PrinterKind::FicheroD11s ? bleToClassicAddress(object.address)
                                                                         : std::string();
        for (const auto& battery : batteries) {
            if (battery.first.rfind(lower(object.path), 0) == 0) {
                record.battery = battery.second;
            }
        }
        out.push_back(record);
    }
    sd_bus_flush_close_unref(bus);
    return true;
}

void stopDiscovery() {
    std::lock_guard<std::mutex> lock(g_discovery_mutex);
    releaseDiscoveryLocked();
}

}  // namespace bluez

namespace {

int bleMessageFilter(sd_bus_message* message, void* userdata, sd_bus_error* ret_error) {
    (void)ret_error;
    auto* self = static_cast<BlueZTransport*>(userdata);
    return static_cast<int>(self->handleBusMessage(message));
}

}  // namespace

long BlueZTransport::handleBusMessage(void* raw_message) {
    auto* message = static_cast<sd_bus_message*>(raw_message);
    if (sd_bus_message_is_signal(message, "org.freedesktop.DBus.Properties", "PropertiesChanged") <= 0) {
        return 0;
    }
    const char* path = sd_bus_message_get_path(message);
    std::string expected_notify;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        expected_notify = notify_path_;
    }
    if (path == nullptr || expected_notify.empty() || expected_notify != path) {
        return 0;
    }
    const char* iface = nullptr;
    if (sd_bus_message_read(message, "s", &iface) < 0) {
        return 0;
    }
    if (iface == nullptr || std::strcmp(iface, "org.bluez.GattCharacteristic1") != 0) {
        return 0;
    }
    if (sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY, "{sv}") <= 0) {
        return 0;
    }
    while (sd_bus_message_enter_container(message, SD_BUS_TYPE_DICT_ENTRY, "sv") > 0) {
        const char* key = nullptr;
        if (sd_bus_message_read(message, "s", &key) < 0) {
            break;
        }
        if (sd_bus_message_enter_container(message, SD_BUS_TYPE_VARIANT, nullptr) > 0) {
            const std::string prop = key != nullptr ? key : "";
            char type = 0;
            const char* contents = nullptr;
            sd_bus_message_peek_type(message, &type, &contents);
            if (prop == "Value" && type == SD_BUS_TYPE_ARRAY) {
                if (sd_bus_message_enter_container(message, SD_BUS_TYPE_ARRAY, "y") > 0) {
                    const void* ptr = nullptr;
                    size_t length = 0;
                    const int got = sd_bus_message_read_array(message, 'y', &ptr, &length);
                    sd_bus_message_exit_container(message);
                    if (got > 0 && ptr != nullptr && length > 0) {
                        std::lock_guard<std::mutex> lock(mutex_);
                        const uint8_t* bytes = static_cast<const uint8_t*>(ptr);
                        notify_buffer_.insert(notify_buffer_.end(), bytes, bytes + length);
                    }
                }
            } else {
                sd_bus_message_skip(message, variantSignature(type, contents).c_str());
            }
            sd_bus_message_exit_container(message);
        }
        sd_bus_message_exit_container(message);
    }
    sd_bus_message_exit_container(message);
    return 0;
}

BlueZTransport::BlueZTransport() = default;

BlueZTransport::~BlueZTransport() { disconnect(); }

std::string BlueZTransport::activeTransport() const {
    return active_transport_;
}

bool BlueZTransport::isConnected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connected_;
}

void BlueZTransport::disconnect() {
    int fd = -1;
    void* bus = nullptr;
    void* slot = nullptr;
    std::string device_path;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fd = spp_fd_;
        spp_fd_ = -1;
        bus = bus_;
        bus_ = nullptr;
        slot = filter_slot_;
        filter_slot_ = nullptr;
        device_path = device_path_;
        device_path_.clear();
        notify_path_.clear();
        write_path_.clear();
        connected_ = false;
        notify_buffer_.clear();
        active_transport_.clear();
    }
    if (fd >= 0) {
        ::close(fd);
    }
    if (bus != nullptr) {
        if (!device_path.empty()) {
            sd_bus_error err = SD_BUS_ERROR_NULL;
            sd_bus_message* reply = nullptr;
            sd_bus_call_method(static_cast<sd_bus*>(bus), "org.bluez", device_path.c_str(), "org.bluez.Device1",
                               "Disconnect", &err, &reply, "");
            sd_bus_error_free(&err);
            if (reply != nullptr) {
                sd_bus_message_unref(reply);
            }
        }
        if (slot != nullptr) {
            sd_bus_slot_unref(static_cast<sd_bus_slot*>(slot));
        }
        sd_bus_flush_close_unref(static_cast<sd_bus*>(bus));
    }
}

bool BlueZTransport::connectSpp(const std::string& mac, std::string& error) {
    bdaddr_t target{};
    if (str2ba(mac.c_str(), &target) != 0) {
        error = "invalid Bluetooth address";
        return false;
    }
    pairClassic(mac);
    const int channel = sdpChannel(mac);
    const int fd = socket(AF_BLUETOOTH, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, BTPROTO_RFCOMM);
    if (fd < 0) {
        error = std::string("RFCOMM socket: ") + std::strerror(errno);
        return false;
    }
    struct sockaddr_rc address {};
    address.rc_family = AF_BLUETOOTH;
    address.rc_bdaddr = target;
    address.rc_channel = static_cast<uint8_t>(channel);
    if (::connect(fd, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) < 0 &&
        errno != EINPROGRESS) {
        error = std::string("RFCOMM connect: ") + std::strerror(errno);
        ::close(fd);
        return false;
    }
    pollfd pfd{fd, POLLOUT, 0};
    const int ready = ::poll(&pfd, 1, 12000);
    if (ready <= 0) {
        error = "RFCOMM connect timeout";
        ::close(fd);
        return false;
    }
    int so_error = 0;
    socklen_t len = sizeof(so_error);
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_error, &len);
    if (so_error != 0) {
        error = std::string("RFCOMM connect: ") + std::strerror(so_error);
        ::close(fd);
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    spp_fd_ = fd;
    active_transport_ = "SPP";
    connected_ = true;
    logging::info("SPP connected to " + mac + " channel " + std::to_string(channel));
    return true;
}

bool BlueZTransport::connectBle(const DeviceRecord& device, std::string& error) {
    sd_bus* bus = nullptr;
    const int opened = sd_bus_open_system(&bus);
    if (opened < 0) {
        error = std::string("D-Bus unavailable: ") + std::strerror(-opened);
        return false;
    }
    sd_bus_set_method_call_timeout(bus, 15ULL * 1000000ULL);
    sd_bus_add_filter(bus, reinterpret_cast<sd_bus_slot**>(&filter_slot_), bleMessageFilter, this);

    const std::string path = findDevicePath(bus, device.address);
    if (path.empty()) {
        sd_bus_flush_close_unref(bus);
        error = "device not found in BlueZ";
        return false;
    }

    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    int r = -1;
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (attempt > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(800));
        }
        r = sd_bus_call_method(bus, "org.bluez", path.c_str(), "org.bluez.Device1", "Connect", &err, &reply, "");
        if (r >= 0 || (err.name != nullptr && std::strcmp(err.name, "org.bluez.Error.AlreadyConnected") == 0)) {
            break;
        }
        const std::string message = err.message != nullptr ? err.message : "BLE connect failed";
        const bool transient = message.find("abort-by-local") != std::string::npos ||
                               message.find("connection-attempt") != std::string::npos ||
                               message.find("timeout") != std::string::npos ||
                               message.find("in-progress") != std::string::npos ||
                               message.find("busy") != std::string::npos;
        logging::warn("BLE connect attempt " + std::to_string(attempt + 1) + ": " + message);
        sd_bus_error_free(&err);
        err = SD_BUS_ERROR_NULL;
        if (reply != nullptr) {
            sd_bus_message_unref(reply);
            reply = nullptr;
        }
        if (!transient) {
            break;
        }
    }
    if (r < 0 && (err.name == nullptr || std::strcmp(err.name, "org.bluez.Error.AlreadyConnected") != 0)) {
        error = err.message != nullptr ? err.message : "BLE connect failed";
        logging::warn("BLE connect: " + error);
        sd_bus_error_free(&err);
        if (reply != nullptr) {
            sd_bus_message_unref(reply);
        }
        sd_bus_flush_close_unref(bus);
        return false;
    }
    sd_bus_error_free(&err);
    if (reply != nullptr) {
        sd_bus_message_unref(reply);
        reply = nullptr;
    }

    const ServiceDef* defs = device.kind == protocols::PrinterKind::Cat ? kCatServices : kFicheroServices;
    const size_t def_count = device.kind == protocols::PrinterKind::Cat ? std::size(kCatServices)
                                                                        : std::size(kFicheroServices);
    std::string notify_uuid;
    std::string write_uuid;
    std::string service_path;
    std::string write_char_path;
    std::string notify_char_path;
    std::string matched_flags;

    // BlueZ returns from Connect before GATT discovery finishes. Poll the
    // object tree until the required service and characteristics appear.
    const auto discovery_deadline = Clock::now() + std::chrono::seconds(8);
    bool resolved = false;
    for (;;) {
        std::vector<BzObject> objects;
        if (!getManagedObjects(bus, objects, error)) {
            sd_bus_flush_close_unref(bus);
            return false;
        }
        bool device_found = false;
        bool device_connected = false;
        bool device_resolved = false;
        for (const BzObject& object : objects) {
            if (object.iface == "org.bluez.Device1" && object.path == path) {
                device_found = true;
                device_connected = object.connected;
                device_resolved = object.services_resolved;
                break;
            }
        }
        if (!device_found || !device_connected) {
            error = "device disconnected during GATT discovery";
            break;
        }
        for (size_t i = 0; i < def_count; ++i) {
            const std::string svc_uuid = normalizeUuid(defs[i].service);
            const std::string tx_uuid = normalizeUuid(defs[i].write_char);
            const std::string rx_uuid = normalizeUuid(defs[i].notify_char);
            std::string candidate_service;
            std::string candidate_write;
            std::string candidate_notify;
            std::string candidate_flags;
            for (const BzObject& service : objects) {
                if (service.iface == "org.bluez.GattService1" && normalizeUuid(service.uuid) == svc_uuid &&
                    service.device == path) {
                    candidate_service = service.path;
                    break;
                }
            }
            if (candidate_service.empty()) {
                continue;
            }
            for (const BzObject& characteristic : objects) {
                if (characteristic.iface != "org.bluez.GattCharacteristic1" ||
                    characteristic.service != candidate_service) {
                    continue;
                }
                const std::string uuid = normalizeUuid(characteristic.uuid);
                if (uuid == tx_uuid) {
                    candidate_write = characteristic.path;
                    candidate_flags = characteristic.flags;
                }
                if (uuid == rx_uuid) {
                    candidate_notify = characteristic.path;
                }
            }
            if (!candidate_write.empty() && !candidate_notify.empty()) {
                write_char_path = candidate_write;
                notify_char_path = candidate_notify;
                matched_flags = candidate_flags;
                service_path = candidate_service;
                notify_uuid = rx_uuid;
                write_uuid = tx_uuid;
                resolved = true;
                break;
            }
        }
        if (resolved) {
            break;
        }
        if (device_resolved) {
            error = "BLE service not found";
            break;
        }
        if (Clock::now() >= discovery_deadline) {
            error = "BLE service discovery timeout";
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
    if (!resolved) {
        logging::warn("BLE service discovery failed: " + error);
        sd_bus_call_method(bus, "org.bluez", path.c_str(), "org.bluez.Device1", "Disconnect", &err, &reply, "");
        sd_bus_error_free(&err);
        if (reply != nullptr) {
            sd_bus_message_unref(reply);
        }
        if (filter_slot_ != nullptr) {
            sd_bus_slot_unref(static_cast<sd_bus_slot*>(filter_slot_));
            filter_slot_ = nullptr;
        }
        sd_bus_flush_close_unref(bus);
        return false;
    }
    write_path_ = write_char_path;
    notify_path_ = notify_char_path;
    write_with_response_ = supportsFlag(matched_flags, "write") &&
                           !supportsFlag(matched_flags, "write-without-response");

    r = sd_bus_call_method(bus, "org.bluez", notify_path_.c_str(), "org.bluez.GattCharacteristic1", "StartNotify",
                           &err, &reply, "");
    if (r < 0) {
        error = err.message != nullptr ? err.message : "StartNotify failed";
        sd_bus_error_free(&err);
        if (reply != nullptr) {
            sd_bus_message_unref(reply);
        }
        if (filter_slot_ != nullptr) {
            sd_bus_slot_unref(static_cast<sd_bus_slot*>(filter_slot_));
            filter_slot_ = nullptr;
        }
        sd_bus_flush_close_unref(bus);
        return false;
    }
    sd_bus_error_free(&err);
    if (reply != nullptr) {
        sd_bus_message_unref(reply);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    bus_ = bus;
    device_path_ = path;
    active_transport_ = "BLE";
    connected_ = true;
    logging::info("BLE connected to " + device.name + " service " + service_path + " tx " + write_uuid + " rx " +
                  notify_uuid);
    return true;
}

bool BlueZTransport::connect(const DeviceRecord& device, std::string& error) {
    disconnect();
    if (device.kind == protocols::PrinterKind::FicheroD11s) {
        const std::string spp = !device.spp_address.empty() ? device.spp_address
                                                            : bluez::bleToClassicAddress(device.address);
        std::string spp_error;
        if (!spp.empty() && connectSpp(spp, spp_error)) {
            return true;
        }
        logging::warn("SPP connection failed: " + spp_error);
        std::string ble_error;
        if (connectBle(device, ble_error)) {
            return true;
        }
        error = "SPP: " + spp_error + "; BLE: " + ble_error;
        return false;
    }
    if (connectBle(device, error)) {
        return true;
    }
    return false;
}

bool BlueZTransport::writeSpp(const uint8_t* data, size_t size, int timeout_ms, std::string& error) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(std::max(100, timeout_ms));
    size_t offset = 0;
    while (offset < size) {
        const ssize_t sent = ::send(spp_fd_, data + offset, size - offset, MSG_NOSIGNAL);
        if (sent > 0) {
            offset += static_cast<size_t>(sent);
            continue;
        }
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            const int wait = remainingMs(deadline);
            if (wait <= 0) {
                error = "write timeout";
                return false;
            }
            pollfd pfd{spp_fd_, POLLOUT, 0};
            ::poll(&pfd, 1, wait);
            continue;
        }
        const int saved = errno;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            connected_ = false;
        }
        error = std::string("write failed: ") + std::strerror(saved);
        return false;
    }
    return true;
}

bool BlueZTransport::writeBle(const uint8_t* data, size_t size, int timeout_ms, std::string& error) {
    sd_bus* bus = nullptr;
    std::string write_path;
    bool with_response = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!connected_ || bus_ == nullptr) {
            error = "BLE not connected";
            return false;
        }
        bus = sd_bus_ref(static_cast<sd_bus*>(bus_));
        write_path = write_path_;
        with_response = write_with_response_;
    }
    const size_t chunk_size = 20;
    const auto deadline = Clock::now() + std::chrono::milliseconds(std::max(100, timeout_ms));
    for (size_t offset = 0; offset < size; offset += chunk_size) {
        const size_t chunk = std::min(chunk_size, size - offset);
        sd_bus_error err = SD_BUS_ERROR_NULL;
        sd_bus_message* call = nullptr;
        if (sd_bus_message_new_method_call(bus, &call, "org.bluez", write_path.c_str(),
                                           "org.bluez.GattCharacteristic1", "WriteValue") < 0) {
            error = "cannot build WriteValue";
            sd_bus_unref(bus);
            return false;
        }
        sd_bus_message_append_array(call, 'y', data + offset, chunk);
        sd_bus_message_append(call, "a{sv}", 1, "type", "s", with_response ? "request" : "command");
        const int wait = std::max(100, remainingMs(deadline));
        sd_bus_message* reply = nullptr;
        const int r = sd_bus_call(bus, call, static_cast<uint64_t>(wait) * 1000ULL, &err, &reply);
        sd_bus_message_unref(call);
        if (r < 0) {
            error = err.message != nullptr ? err.message : "BLE write failed";
            const bool not_connected = err.name != nullptr &&
                                       std::strcmp(err.name, "org.bluez.Error.NotConnected") == 0;
            sd_bus_error_free(&err);
            if (reply != nullptr) {
                sd_bus_message_unref(reply);
            }
            sd_bus_unref(bus);
            if (not_connected) {
                std::lock_guard<std::mutex> lock(mutex_);
                connected_ = false;
            }
            return false;
        }
        sd_bus_error_free(&err);
        if (reply != nullptr) {
            sd_bus_message_unref(reply);
        }
    }
    sd_bus_unref(bus);
    return true;
}

bool BlueZTransport::write(const uint8_t* data, size_t size, int timeout_ms, std::string& error) {
    int fd = -1;
    bool ble = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!connected_) {
            error = "printer disconnected";
            return false;
        }
        fd = spp_fd_;
        ble = fd < 0;
    }
    if (!ble) {
        return writeSpp(data, size, timeout_ms, error);
    }
    return writeBle(data, size, timeout_ms, error);
}

bool BlueZTransport::readSpp(int fd, std::vector<uint8_t>& out, int timeout_ms, std::string& error) {
    const int wait = std::max(1, timeout_ms);
    pollfd pfd{fd, POLLIN, 0};
    const int ready = ::poll(&pfd, 1, wait);
    if (ready <= 0) {
        error.clear();
        return false;
    }
    uint8_t buffer[256];
    const ssize_t got = ::recv(fd, buffer, sizeof(buffer), 0);
    if (got > 0) {
        out.assign(buffer, buffer + got);
        return true;
    }
    if (got < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
        error.clear();
        return false;
    }
    const int saved = errno;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        connected_ = false;
    }
    error = got == 0 ? "printer disconnected" : std::string("read failed: ") + std::strerror(saved);
    return false;
}

bool BlueZTransport::readBle(std::vector<uint8_t>& out, int timeout_ms, std::string& error) {
    out.clear();
    sd_bus* bus = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!connected_ || bus_ == nullptr) {
            error = "printer disconnected";
            return false;
        }
        bus = sd_bus_ref(static_cast<sd_bus*>(bus_));
    }
    const auto deadline = Clock::now() + std::chrono::milliseconds(std::max(1, timeout_ms));
    for (;;) {
        while (sd_bus_process(bus, nullptr) > 0) {
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!notify_buffer_.empty()) {
                out.swap(notify_buffer_);
                sd_bus_unref(bus);
                return true;
            }
            if (!connected_) {
                error = "printer disconnected";
                sd_bus_unref(bus);
                return false;
            }
        }
        const int wait = remainingMs(deadline);
        if (wait <= 0) {
            error.clear();
            sd_bus_unref(bus);
            return false;
        }
        pollfd pfd{sd_bus_get_fd(bus), POLLIN, 0};
        ::poll(&pfd, 1, std::min(wait, 20));
    }
}

bool BlueZTransport::read(std::vector<uint8_t>& out, int timeout_ms, std::string& error) {
    out.clear();
    int fd = -1;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!connected_) {
            error = "printer disconnected";
            return false;
        }
        fd = spp_fd_;
    }
    if (fd >= 0) {
        return readSpp(fd, out, timeout_ms, error);
    }
    return readBle(out, timeout_ms, error);
}
