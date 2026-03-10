#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <errno.h>

#define BUF_SIZE 256
#define PORT "/dev/ttyUSB0"
#define BAUD B9600

// Структура для хранения распарсенных данных GGA
typedef struct {
    double latitude;      // в десятичных градусах
    double longitude;
    char ns, ew;          // полушария
    int quality;          // 0 = invalid, 1 = GPS fix, 2 = DGPS fix
    int satellites;       // количество используемых спутников
    double altitude;      // высота над уровнем моря в метрах
} gga_t;

// Функция преобразования координат из формата NMEA (ddmm.mmmm) в десятичные градусы
double nmea_to_decdegrees(const char *nmea_str, char quadrant) {
    if (!nmea_str || strlen(nmea_str) < 4) return 0.0;

    int degrees = 0;
    double minutes = 0.0;
    char *dot = strchr(nmea_str, '.');
    if (!dot) return 0.0;

    if (quadrant == 'N' || quadrant == 'S') {
        // широта: 2 цифры градусов
        char deg_str[3];
        strncpy(deg_str, nmea_str, 2);
        deg_str[2] = '\0';
        degrees = atoi(deg_str);
        minutes = atof(nmea_str + 2);
    } else {
        // долгота: 3 цифры градусов
        char deg_str[4];
        strncpy(deg_str, nmea_str, 3);
        deg_str[3] = '\0';
        degrees = atoi(deg_str);
        minutes = atof(nmea_str + 3);
    }

    double dec = degrees + minutes / 60.0;
    if (quadrant == 'S' || quadrant == 'W')
        dec = -dec;
    return dec;
}

// Функция парсинга строки GGA
int parse_gga(const char *line, gga_t *gga) {
    // Пример: $GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47
    char copy[strlen(line)+1];
    strcpy(copy, line);

    char *token;
    int field = 0;

    token = strtok(copy, ",");
    while (token != NULL) {
        switch (field) {
            case 1: // Время (UTC) - игнорируем
                break;
            case 2: // Широта
                if (strlen(token) > 0) {
                    char lat[12];
                    strcpy(lat, token);
                    // ждём следующее поле для полушария
                    token = strtok(NULL, ",");
                    field++;
                    if (token) {
                        gga->ns = token[0];
                        gga->latitude = nmea_to_decdegrees(lat, gga->ns);
                    }
                }
                break;
            case 4: // Долгота
                if (strlen(token) > 0) {
                    char lon[12];
                    strcpy(lon, token);
                    token = strtok(NULL, ",");
                    field++;
                    if (token) {
                        gga->ew = token[0];
                        gga->longitude = nmea_to_decdegrees(lon, gga->ew);
                    }
                }
                break;
            case 6: // Quality
                gga->quality = atoi(token);
                break;
            case 7: // Satellites
                gga->satellites = atoi(token);
                break;
            case 9: // Altitude
                gga->altitude = atof(token);
                break;
            default:
                break;
        }
        token = strtok(NULL, ",");
        field++;
    }
    return 0;
}

int main() {
    int fd;
    struct termios tty;

    // Открываем порт
    fd = open(PORT, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    // Получаем текущие параметры
    if (tcgetattr(fd, &tty) != 0) {
        perror("tcgetattr");
        close(fd);
        return 1;
    }

    // Устанавливаем скорость
    cfsetospeed(&tty, BAUD);
    cfsetispeed(&tty, BAUD);

    // Настройка 8N1
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;     // 8 бит
    tty.c_cflag &= ~PARENB; // без четности
    tty.c_cflag &= ~CSTOPB; // 1 стоп-бит
    tty.c_cflag |= CREAD | CLOCAL; // включить прием, игнорировать линии управления

    // Отключаем аппаратное управление потоком
    tty.c_cflag &= ~CRTSCTS;

    // Отключаем канонический режим и эхо
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);

    // Отключаем программное управление потоком
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_iflag &= ~(INLCR | ICRNL | IGNCR); // не преобразовывать переводы строк

    // Отключаем пост-обработку вывода
    tty.c_oflag &= ~OPOST;

    // Устанавливаем таймаут чтения (100 мс)
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 1; // децисекунды, т.е. 0.1 сек

    // Применяем настройки
    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        perror("tcsetattr");
        close(fd);
        return 1;
    }

    printf("Чтение GPS с %s...\n", PORT);

    char buf[BUF_SIZE];
    int pos = 0;
    gga_t gga;

    while (1) {
        int n = read(fd, buf + pos, sizeof(buf) - pos - 1);
        if (n < 0) {
            perror("read");
            break;
        }
        if (n == 0) continue; // таймаут

        pos += n;
        buf[pos] = '\0';

        // Ищем полные строки (заканчиваются на \n)
        char *line_start = buf;
        char *line_end;
        while ((line_end = strchr(line_start, '\n')) != NULL) {
            *line_end = '\0'; // заменяем \n на конец строки
            char *line = line_start;

            // Проверяем, начинается ли строка с $GPGGA или $GNGGA
            if (strncmp(line, "$GPGGA", 6) == 0 || strncmp(line, "$GNGGA", 6) == 0) {
                memset(&gga, 0, sizeof(gga));
                if (parse_gga(line, &gga) == 0) {
                    printf("Lat: %.6f, Lon: %.6f, Qual: %d, Sats: %d, Alt: %.2f m\n",
                           gga.latitude, gga.longitude, gga.quality, gga.satellites, gga.altitude);
                }
            }
            // Переходим к следующей строке
            line_start = line_end + 1;
        }

        // Сдвигаем необработанные данные в начало буфера
        if (line_start > buf) {
            pos = strlen(line_start);
            memmove(buf, line_start, pos + 1);
        }
    }

    close(fd);
    return 0;
}x
