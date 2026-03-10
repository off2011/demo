/*
 * GPS line discipline for Linux kernel (версия для ядра 6.17+)
 * Reads NMEA from tty, parses GGA, provides coordinates via /dev/gps
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/tty.h>
#include <linux/tty_ldisc.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/poll.h>

#define N_GPS 30                // Номер нашего ldisc
#define DEVICE_NAME "gps"
#define CLASS_NAME "gps"

// Структура для хранения распарсенных координат (в микро-градусах)
struct gps_data {
    int32_t latitude;   // широта * 10^6
    int32_t longitude;  // долгота * 10^6
    uint8_t quality;    // качество фиксации
    uint8_t satellites; // количество спутников
    int32_t altitude;   // высота в мм
};

// Структура состояния ldisc
struct gps_ldisc_data {
    struct tty_struct *tty;
    char *buf;          // буфер для накопления данных
    size_t buf_size;
    size_t buf_used;
    struct mutex lock;
    struct gps_data last_fix;
    bool fix_valid;

    // Для символьного устройства
    wait_queue_head_t read_wait;
};

// Глобальные переменные для символьного устройства
static int major_num;
static struct class *gps_class = NULL;
static struct device *gps_device = NULL;
static struct gps_ldisc_data *global_ldisc_data = NULL; // Упрощение: один экземпляр
static DEFINE_MUTEX(global_lock);

// Прототипы функций ldisc
static int gps_ldisc_open(struct tty_struct *tty);
static void gps_ldisc_close(struct tty_struct *tty);
static void gps_ldisc_receive_buf(struct tty_struct *tty,
                                  const u8 *cp, const u8 *fp, size_t count);

// Операции ldisc
static struct tty_ldisc_ops gps_ldisc_ops = {
    .owner          = THIS_MODULE,
    .num            = N_GPS,
    .name           = "gps_ldisc",
    .open           = gps_ldisc_open,
    .close          = gps_ldisc_close,
    .receive_buf    = gps_ldisc_receive_buf,
};

// Функции символьного устройства
static int gps_dev_open(struct inode *inode, struct file *file);
static int gps_dev_release(struct inode *inode, struct file *file);
static ssize_t gps_dev_read(struct file *file, char __user *buf,
                            size_t count, loff_t *ppos);
static unsigned int gps_dev_poll(struct file *file, poll_table *wait);

static struct file_operations gps_fops = {
    .owner = THIS_MODULE,
    .open = gps_dev_open,
    .release = gps_dev_release,
    .read = gps_dev_read,
    .poll = gps_dev_poll,
};

// Вспомогательная функция парсинга GGA (без плавающей точки)
static void parse_gga(const char *line, struct gps_data *data) {
    // Формат: $GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47
    // Поля: 0-вся строка, 1-время, 2-широта, 3-полушарие, 4-долгота, 5-полушарие,
    //       6-quality, 7-спутники, 8-HDOP, 9-высота, 10-единицы высоты, ...
    char copy[256];
    strncpy(copy, line, sizeof(copy) - 1);
    copy[sizeof(copy)-1] = '\0';

    char *p = copy;
    char *token;
    int field = 0;
    char lat_str[16] = {0};
    char lon_str[16] = {0};
    char lat_hem = 0;
    char lon_hem = 0;
    int quality = 0;
    int sats = 0;
    int alt = 0; // высота в сантиметрах (позже переведём в мм)

    while ((token = strsep(&p, ",")) != NULL && field < 12) {
        switch (field) {
            case 2: strcpy(lat_str, token); break;
            case 3: if (token[0]) lat_hem = token[0]; break;
            case 4: strcpy(lon_str, token); break;
            case 5: if (token[0]) lon_hem = token[0]; break;
            case 6: if (token[0]) quality = simple_strtoul(token, NULL, 10); break;
            case 7: if (token[0]) sats = simple_strtoul(token, NULL, 10); break;
            case 9: if (token[0]) {
                // Высота может быть с десятичной точкой; берём целую часть и умножаем
                int int_part, frac_part = 0;
                char *dot = strchr(token, '.');
                if (dot) {
                    *dot = '\0';
                    int_part = simple_strtoul(token, NULL, 10);
                    frac_part = simple_strtoul(dot+1, NULL, 10);
                    // Подгоняем дробную часть (предполагаем не более 3 цифр)
                    int frac_len = strlen(dot+1);
                    while (frac_len < 3) { frac_part *= 10; frac_len++; }
                    while (frac_len > 3) { frac_part /= 10; frac_len--; }
                } else {
                    int_part = simple_strtoul(token, NULL, 10);
                }
                alt = int_part * 1000 + frac_part; // в мм
            } break;
        }
        field++;
    }

    // Пропускаем, если нет полушарий или качество 0
    if (quality == 0 || !lat_hem || !lon_hem) {
        data->quality = 0;
        return;
    }

    // Конвертируем координаты из ddmm.mmmmm в микро-градусы
    // Широта: первые 2 символа - градусы, остальное - минуты
    if (strlen(lat_str) >= 5) {
        int lat_deg = (lat_str[0]-'0')*10 + (lat_str[1]-'0');
        char min_str[16];
        strcpy(min_str, lat_str+2);
        int lat_min = simple_strtoul(min_str, NULL, 10);
        int lat_micro = lat_deg * 1000000 + (lat_min * 10000 / 60);
        if (lat_hem == 'S')
            lat_micro = -lat_micro;
        data->latitude = lat_micro;
    }

    // Долгота: первые 3 символа - градусы
    if (strlen(lon_str) >= 6) {
        int lon_deg = (lon_str[0]-'0')*100 + (lon_str[1]-'0')*10 + (lon_str[2]-'0');
        char min_str[16];
        strcpy(min_str, lon_str+3);
        int lon_min = simple_strtoul(min_str, NULL, 10);
        int lon_micro = lon_deg * 1000000 + (lon_min * 10000 / 60);
        if (lon_hem == 'W')
            lon_micro = -lon_micro;
        data->longitude = lon_micro;
    }

    data->quality = quality;
    data->satellites = sats;
    data->altitude = alt;
}

// Реализация ldisc
static int gps_ldisc_open(struct tty_struct *tty)
{
    struct gps_ldisc_data *ld;

    if (!tty)
        return -EINVAL;

    ld = kmalloc(sizeof(*ld), GFP_KERNEL);
    if (!ld)
        return -ENOMEM;

    ld->buf = kmalloc(1024, GFP_KERNEL);
    if (!ld->buf) {
        kfree(ld);
        return -ENOMEM;
    }

    ld->tty = tty;
    ld->buf_size = 1024;
    ld->buf_used = 0;
    ld->fix_valid = false;
    memset(&ld->last_fix, 0, sizeof(ld->last_fix));
    mutex_init(&ld->lock);
    init_waitqueue_head(&ld->read_wait);

    tty->disc_data = ld;
    tty->receive_room = 65536; // разрешить принимать много
    // Сохраняем глобальную ссылку (для упрощения, но лучше сделать список устройств)
    mutex_lock(&global_lock);
    global_ldisc_data = ld;
    mutex_unlock(&global_lock);

    return 0;
}

static void gps_ldisc_close(struct tty_struct *tty)
{
    struct gps_ldisc_data *ld = tty->disc_data;

    mutex_lock(&global_lock);
    global_ldisc_data = NULL;
    mutex_unlock(&global_lock);

    if (ld) {
        if (ld->buf)
            kfree(ld->buf);
        kfree(ld);
    }
    tty->disc_data = NULL;
}

static void gps_ldisc_receive_buf(struct tty_struct *tty,
                                  const u8 *cp, const u8 *fp, size_t count)
{
    struct gps_ldisc_data *ld = tty->disc_data;
    size_t i;

    if (!ld || !ld->buf || !cp)
        return;

    mutex_lock(&ld->lock);

    for (i = 0; i < count; i++) {
        char c = cp[i];
        // Пропускаем управляющие символы, кроме \n
        if (c == '\r')
            continue;

        // Добавляем в буфер, если есть место
        if (ld->buf_used < ld->buf_size - 1) {
            ld->buf[ld->buf_used++] = c;
        } else {
            // Буфер переполнен — сдвигаем или сбрасываем (упрощённо: сброс)
            ld->buf_used = 0;
        }

        // При получении \n обрабатываем строку
        if (c == '\n') {
            ld->buf[ld->buf_used] = '\0'; // завершаем строку
            char *line = ld->buf;

            // Проверяем начало строки
            if (strncmp(line, "$GPGGA", 6) == 0 || strncmp(line, "$GNGGA", 6) == 0) {
                struct gps_data new_fix;
                parse_gga(line, &new_fix);
                if (new_fix.quality > 0) {
                    // Сохраняем
                    memcpy(&ld->last_fix, &new_fix, sizeof(new_fix));
                    ld->fix_valid = true;
                    wake_up_interruptible(&ld->read_wait);
                }
            }
            // Сбрасываем буфер для следующей строки
            ld->buf_used = 0;
        }
    }

    mutex_unlock(&ld->lock);
}

// Функции символьного устройства
static int gps_dev_open(struct inode *inode, struct file *file)
{
    // Убедимся, что ldisc уже открыт (есть данные)
    mutex_lock(&global_lock);
    if (!global_ldisc_data) {
        mutex_unlock(&global_lock);
        return -ENODEV;
    }
    file->private_data = global_ldisc_data; // в реальности нужно аккуратно
    mutex_unlock(&global_lock);
    return 0;
}

static int gps_dev_release(struct inode *inode, struct file *file)
{
    return 0;
}

static ssize_t gps_dev_read(struct file *file, char __user *buf,
                            size_t count, loff_t *ppos)
{
    struct gps_ldisc_data *ld = file->private_data;
    struct gps_data data;
    int ret;

    if (!ld)
        return -ENODEV;

    // Ждём, пока появятся валидные данные
    ret = wait_event_interruptible(ld->read_wait,
                                   ld->fix_valid);
    if (ret)
        return ret;

    mutex_lock(&ld->lock);
    if (!ld->fix_valid) {
        mutex_unlock(&ld->lock);
        return 0;
    }
    memcpy(&data, &ld->last_fix, sizeof(data));
    mutex_unlock(&ld->lock);

    // Копируем пользователю
    if (count < sizeof(data))
        return -EINVAL;

    if (copy_to_user(buf, &data, sizeof(data)))
        return -EFAULT;

    return sizeof(data);
}

static unsigned int gps_dev_poll(struct file *file, poll_table *wait)
{
    struct gps_ldisc_data *ld = file->private_data;
    unsigned int mask = 0;

    if (!ld)
        return POLLERR;

    poll_wait(file, &ld->read_wait, wait);

    if (ld->fix_valid)
        mask |= POLLIN | POLLRDNORM;

    return mask;
}

// Инициализация модуля
static int __init gps_ldisc_init(void)
{
    int ret;

    pr_info("GPS ldisc init\n");

    // Регистрируем ldisc
    ret = tty_register_ldisc(&gps_ldisc_ops);
    if (ret) {
        pr_err("Failed to register ldisc: %d\n", ret);
        return ret;
    }

    // Регистрируем символьное устройство
    major_num = register_chrdev(0, DEVICE_NAME, &gps_fops);
    if (major_num < 0) {
        pr_err("Failed to register char device\n");
        tty_unregister_ldisc(&gps_ldisc_ops);
        return major_num;
    }

    // Создаём класс устройства (новый синтаксис: только имя)
    gps_class = class_create(CLASS_NAME);
    if (IS_ERR(gps_class)) {
        unregister_chrdev(major_num, DEVICE_NAME);
        tty_unregister_ldisc(&gps_ldisc_ops);
        return PTR_ERR(gps_class);
    }

    // Создаём устройство
    gps_device = device_create(gps_class, NULL, MKDEV(major_num, 0),
                               NULL, DEVICE_NAME);
    if (IS_ERR(gps_device)) {
        class_destroy(gps_class);
        unregister_chrdev(major_num, DEVICE_NAME);
        tty_unregister_ldisc(&gps_ldisc_ops);
        return PTR_ERR(gps_device);
    }

    pr_info("GPS ldisc loaded: /dev/%s\n", DEVICE_NAME);
    return 0;
}

static void __exit gps_ldisc_exit(void)
{
    device_destroy(gps_class, MKDEV(major_num, 0));
    class_destroy(gps_class);
    unregister_chrdev(major_num, DEVICE_NAME);
    tty_unregister_ldisc(&gps_ldisc_ops);
    pr_info("GPS ldisc unloaded\n");
}

module_init(gps_ldisc_init);
module_exit(gps_ldisc_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Dale & Chip");
MODULE_DESCRIPTION("GPS line discipline with /dev/gps");