#include <iostream>
#include <iomanip>
#include <cstdint>
#include <vector>
#include <string>
#include <sstream>
#include <fstream>
#include <map>
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/io.h>
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>          // <--- добавлено для i2c_msg
#include <cerrno>
#include <cstdio>

// Структура для хранения информации об устройстве PCI
struct PCIDeviceInfo {
    uint8_t bus;
    uint8_t slot;
    uint8_t func;
    uint16_t vendor;
    uint16_t device;
    uint32_t class_code;
    uint8_t irq;
    std::vector<std::string> bars;  // 6 элементов
    std::string vendor_name;
    std::string device_name;
};

// Структура для базы pci.ids
struct PciVendor {
    std::string name;
    std::map<uint16_t, std::string> devices;
};

// ---------- Загрузка pci.ids ----------
std::map<uint16_t, PciVendor> load_pci_ids(const std::string& filename) {
    std::map<uint16_t, PciVendor> vendors;
    std::ifstream file(filename);
    if (!file.is_open()) return vendors;

    std::string line;
    uint16_t current_vendor = 0;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;

        if (line[0] != '\t') {
            std::istringstream iss(line);
            uint16_t vendor_id;
            std::string name;
            iss >> std::hex >> vendor_id;
            std::getline(iss, name);
            size_t pos = name.find_first_not_of(" \t");
            if (pos != std::string::npos) name = name.substr(pos);
            if (!name.empty() && name.front() == '"' && name.back() == '"') {
                name = name.substr(1, name.size() - 2);
            }
            vendors[vendor_id].name = name;
            current_vendor = vendor_id;
        } else if (line[0] == '\t' && line[1] != '\t') {
            std::istringstream iss(line.substr(1));
            uint16_t device_id;
            std::string name;
            iss >> std::hex >> device_id;
            std::getline(iss, name);
            size_t pos = name.find_first_not_of(" \t");
            if (pos != std::string::npos) name = name.substr(pos);
            if (!name.empty() && name.front() == '"' && name.back() == '"') {
                name = name.substr(1, name.size() - 2);
            }
            if (current_vendor != 0) {
                vendors[current_vendor].devices[device_id] = name;
            }
        }
    }
    return vendors;
}

// ---------- Функции чтения PCI через порты ----------
uint32_t pci_config_read(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t address = (1 << 31) | (bus << 16) | ((slot & 0x1F) << 11) | ((func & 0x07) << 8) | (offset & 0xFC);
    outl(address, 0xCF8);
    return inl(0xCFC);
}

uint8_t pci_config_read_byte(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t dword = pci_config_read(bus, slot, func, offset & 0xFC);
    return (dword >> ((offset & 3) * 8)) & 0xFF;
}

uint16_t pci_config_read_word(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t dword = pci_config_read(bus, slot, func, offset & 0xFC);
    return (dword >> ((offset & 3) * 8)) & 0xFFFF;
}

// ---------- Форматирование BAR ----------
std::string format_bar(uint32_t bar_val, bool is_high_part = false) {
    if (bar_val == 0) return "--";
    std::ostringstream oss;
    if (bar_val & 1) { // I/O BAR
        uint16_t io_addr = bar_val & 0xFFFC;
        oss << "I:0x" << std::hex << io_addr << std::dec;
    } else { // Memory BAR
        uint32_t mem_base = bar_val & 0xFFFFFFF0;
        int type = (bar_val >> 1) & 0x3;
        bool prefetch = (bar_val >> 3) & 0x1;
        if (is_high_part)
            oss << "M H:0x" << std::hex << mem_base << std::dec;
        else
            oss << "M" << (type == 2 ? "64" : "") << (prefetch ? "P" : "") << ":0x" << std::hex << mem_base << std::dec;
    }
    return oss.str();
}

// ---------- Функции для работы с I2C ----------
// Проверка адреса на шине (нулевая запись)
static bool i2c_check_addr(int fd, uint8_t addr) {
    struct i2c_msg msg;
    struct i2c_rdwr_ioctl_data packets;
    msg.addr = addr;
    msg.flags = 0;       // запись
    msg.len = 0;
    msg.buf = nullptr;
    packets.msgs = &msg;
    packets.nmsgs = 1;
    return ioctl(fd, I2C_RDWR, &packets) >= 0;
}

// Сканирование конкретной I2C шины по её номеру
static void scan_i2c_bus(int bus_num, const std::string& pci_info) {
    std::string dev_path = "/dev/i2c-" + std::to_string(bus_num);
    int fd = open(dev_path.c_str(), O_RDWR);
    if (fd < 0) {
        std::cout << "  Не удалось открыть " << dev_path << ": " << strerror(errno) << "\n";
        return;
    }

    std::cout << "  Шина I2C-" << bus_num << " (связана с " << pci_info << "):\n";
    std::cout << "      0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f\n";

    for (int row = 0; row < 8; ++row) {
        std::cout << "  " << std::hex << std::setfill('0') << std::setw(2) << (row * 16) << ": ";
        for (int col = 0; col < 16; ++col) {
            int addr = row * 16 + col;
            if (addr < 0x03 || addr > 0x77) {
                std::cout << "   ";
                continue;
            }
            if (i2c_check_addr(fd, static_cast<uint8_t>(addr))) {
                std::cout << std::hex << std::setw(2) << addr << " ";
            } else {
                std::cout << "-- ";
            }
        }
        std::cout << std::dec << "\n";
    }
    close(fd);
}

// ---------- main ----------
int main() {
    // 1. Загрузка pci.ids
    std::string ids_path;
    std::vector<std::string> search_paths = { "pci.ids", "/usr/share/misc/pci.ids" };
    for (const auto& path : search_paths) {
        std::ifstream test(path);
        if (test.good()) {
            ids_path = path;
            test.close();
            break;
        }
    }
    auto vendors = load_pci_ids(ids_path);
    bool have_ids = !vendors.empty();

    // 2. Получение прав на порты
    if (iopl(3) < 0) {
        perror("iopl() failed. Are you root?");
        return 1;
    }

    // 3. Сканирование PCI и заполнение вектора
    std::vector<PCIDeviceInfo> pci_devices;
    for (int slot = 0; slot < 32; ++slot) {
        for (int func = 0; func < 8; ++func) {
            uint32_t id = pci_config_read(0, slot, func, 0);
            uint16_t vendor = id & 0xFFFF;
            uint16_t device = id >> 16;
            if (vendor == 0xFFFF || vendor == 0x0000) continue; // нет устройства

            PCIDeviceInfo info;
            info.bus = 0;
            info.slot = slot;
            info.func = func;
            info.vendor = vendor;
            info.device = device;

            // Class
            uint8_t base = pci_config_read_byte(0, slot, func, 0x08);
            uint8_t sub = pci_config_read_byte(0, slot, func, 0x09);
            uint8_t iface = pci_config_read_byte(0, slot, func, 0x0A);
            info.class_code = (base << 16) | (sub << 8) | iface;

            // IRQ
            info.irq = pci_config_read_byte(0, slot, func, 0x3C);

            // BARs (0..5)
            info.bars.assign(6, "--");
            for (int bar = 0; bar < 6; ++bar) {
                uint32_t bar_val = pci_config_read(0, slot, func, 0x10 + bar * 4);
                if (bar_val == 0) continue;

                bool is_64bit = false;
                if (!(bar_val & 1)) {
                    int type = (bar_val >> 1) & 0x3;
                    if (type == 2) is_64bit = true;
                }

                if (is_64bit) {
                    info.bars[bar] = format_bar(bar_val, false);
                    if (bar + 1 < 6) {
                        uint32_t high_val = pci_config_read(0, slot, func, 0x10 + (bar + 1) * 4);
                        info.bars[bar + 1] = format_bar(high_val, true);
                        bar++;
                    }
                } else {
                    info.bars[bar] = format_bar(bar_val, false);
                }
            }

            // Vendor/Device names
            if (have_ids) {
                auto vend_it = vendors.find(vendor);
                if (vend_it != vendors.end()) {
                    info.vendor_name = vend_it->second.name;
                    auto dev_it = vend_it->second.devices.find(device);
                    if (dev_it != vend_it->second.devices.end()) {
                        info.device_name = dev_it->second;
                    } else {
                        info.device_name = "Unknown device";
                    }
                } else {
                    info.vendor_name = "Unknown vendor";
                    info.device_name = "Unknown device";
                }
            } else {
                info.vendor_name = "";
                info.device_name = "";
            }

            pci_devices.push_back(info);
        }
    }

    // 4. Вывод таблицы PCI (как раньше)
    std::cout << "\nПодробная информация об устройствах PCI (шина 0):\n";
    std::cout << std::left
              << std::setw(4) << "Bus"
              << std::setw(5) << "Slot"
              << std::setw(5) << "Func"
              << std::setw(8) << "Vendor"
              << std::setw(8) << "Device"
              << std::setw(8) << "Class"
              << std::setw(4) << "IRQ";
    if (have_ids) {
        std::cout << std::setw(23) << "Vendor Name"
                  << std::setw(47) << "Device Name";
    }
    std::cout << std::setw(12) << "BAR0"
              << std::setw(12) << "BAR1"
              << std::setw(12) << "BAR2"
              << std::setw(12) << "BAR3"
              << std::setw(12) << "BAR4"
              << std::setw(12) << "BAR5"
              << std::endl;
    std::cout << std::string(have_ids ? 185 : 100, '=') << std::endl;

    for (const auto& info : pci_devices) {
        std::cout << std::left
                  << std::setw(4) << (int)info.bus
                  << std::setw(5) << (int)info.slot
                  << std::setw(5) << (int)info.func
                  << std::hex << std::showbase
                  << std::setw(8) << info.vendor
                  << std::setw(8) << info.device
                  << std::setw(8) << info.class_code
                  << std::dec << std::noshowbase
                  << std::setw(4) << (int)info.irq;
        if (have_ids) {
            std::cout << std::setw(23) << info.vendor_name.substr(0, 22)
                      << std::setw(47) << info.device_name.substr(0, 46);
        }
        std::cout << std::setw(12) << info.bars[0]
                  << std::setw(12) << info.bars[1]
                  << std::setw(12) << info.bars[2]
                  << std::setw(12) << info.bars[3]
                  << std::setw(12) << info.bars[4]
                  << std::setw(12) << info.bars[5]
                  << std::endl;
    }
    std::cout << std::string(have_ids ? 185 : 100, '=') << std::endl;

    // 5. Список известных I2C-контроллеров (vendor:device)
    std::vector<std::pair<uint16_t, uint16_t>> i2c_controllers = {
        {0x8086, 0x51f1}, // Raptor Lake PCH CNVi WiFi (I2C)
        {0x8086, 0x51e8}, // Alder Lake PCH Serial IO I2C Controller #0
        {0x8086, 0x51e0}, // Alder Lake PCH HECI Controller
        {0x8086, 0x51b0}, // Alder Lake PCI Express Root Port #9
        {0x8086, 0x51b2}, // Alder Lake PCI Express x1 Root Port #11
        // добавьте другие при необходимости
    };

    std::cout << "\nПоиск I2C-контроллеров среди PCI-устройств:\n";
    std::vector<const PCIDeviceInfo*> found_i2c;
    for (const auto& info : pci_devices) {
        for (const auto& id : i2c_controllers) {
            if (info.vendor == id.first && info.device == id.second) {
                found_i2c.push_back(&info);
                break;
            }
        }
    }

    if (found_i2c.empty()) {
        std::cout << "Не найдено известных I2C-контроллеров.\n";
    } else {
        std::cout << "Найдено " << found_i2c.size() << " потенциальных I2C-контроллеров:\n";
        for (const auto* info : found_i2c) {
            std::cout << "  " << std::hex << std::showbase
                      << "PCI " << static_cast<int>(info->bus) << ":"
                      << static_cast<int>(info->slot) << "." << static_cast<int>(info->func)
                      << " Vendor: " << info->vendor << " Device: " << info->device
                      << std::dec << std::noshowbase;
            if (have_ids) std::cout << " (" << info->vendor_name << " - " << info->device_name << ")";
            std::cout << "\n";

            // ---------- ИСПРАВЛЕННЫЙ УЧАСТОК ----------
            char sysfs_path[256];
            snprintf(sysfs_path, sizeof(sysfs_path),
                     "/sys/bus/pci/devices/0000:%02x:%02x.%x/",
                     static_cast<unsigned int>(info->bus),
                     static_cast<unsigned int>(info->slot),
                     static_cast<unsigned int>(info->func));
            std::string pci_sysfs = sysfs_path;
            // -----------------------------------------

            DIR* dir = opendir(pci_sysfs.c_str());
            if (!dir) {
                std::cout << "    Не удалось открыть " << pci_sysfs << "\n";
                continue;
            }
            struct dirent* entry;
            int i2c_bus = -1;
            while ((entry = readdir(dir)) != nullptr) {
                if (strncmp(entry->d_name, "i2c-", 4) == 0) {
                    i2c_bus = atoi(entry->d_name + 4);
                    break;
                }
            }
            closedir(dir);

            if (i2c_bus >= 0) {
                std::cout << "    Соответствует I2C шине: " << i2c_bus << "\n";
                scan_i2c_bus(i2c_bus, "PCI " + std::to_string(info->bus) + ":" + std::to_string(info->slot) + "." + std::to_string(info->func));
            } else {
                std::cout << "    Не найдена соответствующая I2C шина (возможно, не активирована).\n";
            }
        }
    }

    iopl(0);
    return 0;
}
