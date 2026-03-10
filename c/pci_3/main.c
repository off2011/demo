 #include <stdio.h>
 #include <string.h>
 #include <pci/pci.h>
 #include <pci/header.h>  // Для PCI_REVISION_ID и других констант

 int main() {
     struct pci_access *pacc;
     struct pci_dev *dev;
     char vendor_name[128];
     char device_name[128];
     char class_name[128];
     char subsystem_name[128];

     pacc = pci_alloc();        // Выделяем структуру для работы с PCI
     pci_init(pacc);            // Инициализируем доступ к PCI
     pci_scan_bus(pacc);        // Сканируем PCI-шину

     // Перебираем все найденные устройства
     for (dev = pacc->devices; dev; dev = dev->next) {
         // Заполняем информацию об устройстве
         // PCI_FILL_BASES - заполняет base_addr для BAR
         // PCI_FILL_IRQ - заполняет номер прерывания
         pci_fill_info(dev, PCI_FILL_IDENT | PCI_FILL_CLASS | PCI_FILL_IRQ | PCI_FILL_BASES);

         // Получаем название вендора
         pci_lookup_name(pacc, vendor_name, sizeof(vendor_name),
                        PCI_LOOKUP_VENDOR, dev->vendor_id);

         // Получаем название устройства
         pci_lookup_name(pacc, device_name, sizeof(device_name),
                        PCI_LOOKUP_DEVICE, dev->vendor_id, dev->device_id);

         // Получаем название класса устройства
         pci_lookup_name(pacc, class_name, sizeof(class_name),
                        PCI_LOOKUP_CLASS, dev->device_class);

         // Получаем Revision ID через чтение регистра
         u8 revision = pci_read_byte(dev, PCI_REVISION_ID);

         // Читаем Subsystem Vendor и Device ID
         u16 subsystem_vendor = pci_read_word(dev, PCI_SUBSYSTEM_VENDOR_ID);
         u16 subsystem_device = pci_read_word(dev, PCI_SUBSYSTEM_ID);

         // Получаем название подсистемы
         pci_lookup_name(pacc, subsystem_name, sizeof(subsystem_name),
                        PCI_LOOKUP_SUBSYSTEM, dev->vendor_id, dev->device_id,
                        subsystem_vendor, subsystem_device);

         // Выводим полную информацию об устройстве
         printf("PCI Device: %04x:%02x:%02x.%d\n",
                dev->domain, dev->bus, dev->dev, dev->func);
         printf("  Vendor: %s [%04x]\n", vendor_name, dev->vendor_id);
         printf("  Device: %s [%04x]\n", device_name, dev->device_id);
         printf("  Class: %s [%06x]\n", class_name, dev->device_class);

         if (dev->irq)
             printf("  IRQ: %d\n", dev->irq);

         printf("  Revision: 0x%02x\n", revision);

         // Выводим информацию о подсистеме
         if (subsystem_vendor || subsystem_device) {
             printf("  Subsystem: %s [%04x:%04x]\n",
                    subsystem_name, subsystem_vendor, subsystem_device);
         }

         // Выводим BAR (Base Address Registers)
         for (int i = 0; i < 6; i++) {
             if (dev->base_addr[i]) {
                 printf("  BAR%d: 0x%lx\n", i, dev->base_addr[i]);
             }
         }

         // Получаем дополнительную информацию о классе
         u8 base_class = dev->device_class >> 16;
         u8 sub_class = (dev->device_class >> 8) & 0xFF;
         u8 prog_if = dev->device_class & 0xFF;

         printf("  Class breakdown: Base=0x%02x, Sub=0x%02x, ProgIF=0x%02x\n",
                base_class, sub_class, prog_if);

         printf("\n");
     }

     pci_cleanup(pacc);    // Освобождаем ресурсы
     return 0;
 }

