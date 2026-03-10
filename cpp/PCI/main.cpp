#include <iostream>
#include <iomanip>
#include <cstdint>
#include <vector>
#include <string>
#include <sstream>
#include <fstream>
#include <map>
#include <sys/io.h>

// Структура для хранения информации о производителе и его устройствах
struct PciVendor {
    std::string name;
    std::map<uint16_t, std::string> devices;
};

// Загрузка базы pci.ids из файла
std::map<uint16_t, PciVendor> load_pci_ids(const std::string& filename) {
    std::map<uint16_t, PciVendor> vendors;
    std::ifstream file(filename);
    if (!file.is_open()) {
        return vendors;
    }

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

// Функции чтения конфигурационного пространства PCI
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

// Форматирование строки для BAR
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

int main() {
    // Поиск файла pci.ids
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

    std::map<uint16_t, PciVendor> vendors;
    bool have_ids = false;

    if (!ids_path.empty()) {
        vendors = load_pci_ids(ids_path);
        have_ids = !vendors.empty();
        if (have_ids) {
            std::cout << "База pci.ids загружена из '" << ids_path << "' ("
                      << vendors.size() << " производителей)\n";
        } else {
            std::cout << "Файл " << ids_path << " найден, но не содержит данных.\n";
        }
    } else {
        std::cout << "Файл pci.ids не найден ни в текущей директории, ни в /usr/share/misc/\n";
        std::cout << "Используются только числовые идентификаторы.\n";
    }

    // Запрос прав на прямой доступ к портам
    if (iopl(3) < 0) {
        perror("iopl() failed. Are you root?");
        return 1;
    }

    std::cout << "\nПодробная информация об устройствах PCI (шина 0):\n";

    // Заголовки таблицы с изменённой шириной Device Name (+10)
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
                  << std::setw(47) << "Device Name";   // увеличено на 10
    }
    std::cout << std::setw(12) << "BAR0"
              << std::setw(12) << "BAR1"
              << std::setw(12) << "BAR2"
              << std::setw(12) << "BAR3"
              << std::setw(12) << "BAR4"
              << std::setw(12) << "BAR5"
              << std::endl;

    // Увеличиваем длину разделителя до 185 (было 180)
    std::cout << std::string(have_ids ? 185 : 100, '=') << std::endl;

    for (int slot = 0; slot < 32; ++slot) {
        for (int func = 0; func < 8; ++func) {
            uint32_t id = pci_config_read(0, slot, func, 0);
            uint16_t vendor = id & 0xFFFF;
            uint16_t device = id >> 16;

            if (vendor == 0xFFFF || vendor == 0x0000) continue;

            int bus = 0;

            uint8_t base = pci_config_read_byte(0, slot, func, 0x08);
            uint8_t sub = pci_config_read_byte(0, slot, func, 0x09);
            uint8_t iface = pci_config_read_byte(0, slot, func, 0x0A);
            uint32_t class_code = (base << 16) | (sub << 8) | iface;

            uint8_t irq = pci_config_read_byte(0, slot, func, 0x3C);

            std::vector<std::string> bar_str(6, "--");
            for (int bar = 0; bar < 6; ++bar) {
                uint32_t bar_val = pci_config_read(0, slot, func, 0x10 + bar * 4);
                if (bar_val == 0) continue;

                bool is_64bit = false;
                if (!(bar_val & 1)) {
                    int type = (bar_val >> 1) & 0x3;
                    if (type == 2) is_64bit = true;
                }

                if (is_64bit) {
                    bar_str[bar] = format_bar(bar_val, false);
                    if (bar + 1 < 6) {
                        uint32_t high_val = pci_config_read(0, slot, func, 0x10 + (bar + 1) * 4);
                        bar_str[bar + 1] = format_bar(high_val, true);
                        bar++;
                    }
                } else {
                    bar_str[bar] = format_bar(bar_val, false);
                }
            }

            std::string vendor_name, device_name;
            if (have_ids) {
                auto vend_it = vendors.find(vendor);
                if (vend_it != vendors.end()) {
                    vendor_name = vend_it->second.name;
                    auto dev_it = vend_it->second.devices.find(device);
                    if (dev_it != vend_it->second.devices.end()) {
                        device_name = dev_it->second;
                    } else {
                        device_name = "Unknown device";
                    }
                } else {
                    vendor_name = "Unknown vendor";
                    device_name = "Unknown device";
                }
            }

            std::cout << std::left
                      << std::setw(4) << bus
                      << std::setw(5) << slot
                      << std::setw(5) << func
                      << std::hex << std::showbase
                      << std::setw(8) << vendor
                      << std::setw(8) << device
                      << std::setw(8) << class_code
                      << std::dec << std::noshowbase
                      << std::setw(4) << (int)irq;
            if (have_ids) {
                // Обрезаем до ширины колонок: Vendor Name 22, Device Name 46
                std::cout << std::setw(23) << vendor_name.substr(0, 22)
                          << std::setw(47) << device_name.substr(0, 46);
            }
            std::cout << std::setw(12) << bar_str[0]
                      << std::setw(12) << bar_str[1]
                      << std::setw(12) << bar_str[2]
                      << std::setw(12) << bar_str[3]
                      << std::setw(12) << bar_str[4]
                      << std::setw(12) << bar_str[5]
                      << std::endl;
        }
    }

    std::cout << std::string(have_ids ? 185 : 100, '=') << std::endl;

    iopl(0);
    return 0;
}
