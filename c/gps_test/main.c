#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>

struct gps_data {
    int32_t latitude;   // микро-градусы
    int32_t longitude;
    uint8_t quality;
    uint8_t satellites;
    int32_t altitude;   // миллиметры
};

int main() {
    int fd = open("/dev/gps", O_RDONLY);
    if (fd < 0) {
        perror("open /dev/gps");
        return 1;
    }

    struct gps_data data;
    while (1) {
        int n = read(fd, &data, sizeof(data));
        if (n == sizeof(data)) {
            printf("Lat: %d (microdeg), Lon: %d, Qual: %u, Sats: %u, Alt: %d mm\n",
                   data.latitude, data.longitude, data.quality, data.satellites, data.altitude);
            // Для перевода в градусы: lat = data.latitude / 1000000.0
        } else if (n < 0) {
            perror("read");
            break;
        } else {
            // неполные данные - маловероятно
        }
    }
    close(fd);
    return 0;
}
