#!/bin/bash

# start_gps.sh - запуск GPS-драйвера и привязка к порту

MODULE="gps_ldisc"
DEVICE="/dev/ttyUSB0"
LDISC_NUM=30
PIDFILE="/tmp/ldattach_gps.pid"

# Проверка прав root
if [ "$EUID" -ne 0 ]; then 
    echo "Пожалуйста, запусти с sudo"
    exit 1
fi

# Проверка наличия порта
if [ ! -e "$DEVICE" ]; then
    echo "Ошибка: устройство $DEVICE не найдено"
    exit 1
fi

# Загрузка модуля (если ещё не загружен)
if lsmod | grep -q "^$MODULE"; then
    echo "Модуль $MODULE уже загружен"
else
    echo "Загрузка модуля $MODULE..."
    insmod $MODULE.ko
    if [ $? -ne 0 ]; then
        echo "Ошибка загрузки модуля"
        exit 1
    fi
    echo "Модуль загружен"
fi

# Проверка, не запущен ли уже ldattach
if [ -f "$PIDFILE" ] && kill -0 $(cat "$PIDFILE") 2>/dev/null; then
    echo "ldattach уже запущен (PID $(cat $PIDFILE))"
    exit 1
fi

# Запуск ldattach в фоне
echo "Запуск ldattach на $DEVICE..."
ldattach $LDISC_NUM "$DEVICE" &
PID=$!
echo $PID > "$PIDFILE"
sleep 1

# Проверка, что процесс жив
if kill -0 $PID 2>/dev/null; then
    echo "ldattach запущен с PID $PID"
    echo "Для просмотра лога: sudo dmesg | tail"
    echo "Для теста: sudo ./gps_test"
else
    echo "Ошибка: ldattach не запустился"
    rm -f "$PIDFILE"
    exit 1
fi

exit 0