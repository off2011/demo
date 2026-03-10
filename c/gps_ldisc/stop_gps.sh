#!/bin/bash

# stop_gps.sh - остановка GPS-драйвера и ldattach

MODULE="gps_ldisc"
PIDFILE="/tmp/ldattach_gps.pid"

# Проверка прав root
if [ "$EUID" -ne 0 ]; then 
    echo "Пожалуйста, запусти с sudo"
    exit 1
fi

# Остановка ldattach
if [ -f "$PIDFILE" ]; then
    PID=$(cat "$PIDFILE")
    if kill -0 $PID 2>/dev/null; then
        echo "Остановка ldattach (PID $PID)..."
        kill $PID
        sleep 1
        if kill -0 $PID 2>/dev/null; then
            echo "Принудительное завершение..."
            kill -9 $PID 2>/dev/null
        fi
    else
        echo "Процесс ldattach не найден"
    fi
    rm -f "$PIDFILE"
else
    echo "PID-файл не найден, ищем ldattach вручную..."
    PIDS=$(pgrep ldattach)
    if [ -n "$PIDS" ]; then
        echo "Найденные процессы ldattach: $PIDS"
        kill $PIDS 2>/dev/null
        sleep 1
        kill -9 $PIDS 2>/dev/null
    else
        echo "ldattach не запущен"
    fi
fi

# Выгрузка модуля
if lsmod | grep -q "^$MODULE"; then
    echo "Выгрузка модуля $MODULE..."
    rmmod $MODULE
    if [ $? -eq 0 ]; then
        echo "Модуль выгружен"
    else
        echo "Ошибка выгрузки модуля (возможно, используется)"
    fi
else
    echo "Модуль $MODULE не загружен"
fi

# Проверка, что /dev/gps исчез
if [ -e "/dev/gps" ]; then
    echo "Предупреждение: /dev/gps всё ещё существует"
else
    echo "OK: /dev/gps удалён"
fi

exit 0