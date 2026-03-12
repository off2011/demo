 #!/usr/bin/env python3
# -*- coding: utf-8 -*-

import os
import json
import logging
import asyncio
import time
import cv2
import tempfile
import fcntl
import sys
from dotenv import load_dotenv
from telegram import Update, InlineKeyboardButton, InlineKeyboardMarkup
from telegram.error import TimedOut
from telegram.ext import (
    Application,
    CommandHandler,
    CallbackQueryHandler,
    ConversationHandler,
    MessageHandler,
    filters,
    ContextTypes
)
from telegram.request import HTTPXRequest

# ================== БЛОКИРОВКА ==================
LOCK_FILE = '/tmp/my_telegram_bot.lock'
try:
    lock_file_handle = open(LOCK_FILE, 'w')
    fcntl.flock(lock_file_handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    lock_file_handle.write(str(os.getpid()))
    lock_file_handle.flush()
except IOError:
    print(f"Ошибка: бот уже запущен (файл блокировки {LOCK_FILE} существует). Завершение.")
    sys.exit(1)

# ================== ЗАГРУЗКА ПЕРЕМЕННЫХ ==================
load_dotenv()
BOT_TOKEN = os.getenv("BOT_TOKEN")
ADMIN_IDS = [int(id.strip()) for id in os.getenv("ADMIN_IDS", "").split(",") if id.strip()]
CAMERA_TYPE = os.getenv("CAMERA_TYPE", "local")
IP_CAMERA_URL = os.getenv("IP_CAMERA_URL", "")
LOCAL_CAMERA_INDEX = int(os.getenv("LOCAL_CAMERA_INDEX", 0))

# ================== КОНФИГ ==================
CONFIG_FILE = "config.json"
DEFAULT_CONFIG = {
    "interval": 60,
    "count": 100,
    "video_duration": 10
}

def load_config():
    if os.path.exists(CONFIG_FILE):
        with open(CONFIG_FILE, "r") as f:
            return json.load(f)
    else:
        with open(CONFIG_FILE, "w") as f:
            json.dump(DEFAULT_CONFIG, f, indent=4)
        return DEFAULT_CONFIG.copy()

def save_config(config):
    with open(CONFIG_FILE, "w") as f:
        json.dump(config, f, indent=4)

config = load_config()

# ================== ЛОГИРОВАНИЕ ==================
logging.basicConfig(level=logging.INFO, format='%(asctime)s - %(name)s - %(levelname)s - %(message)s')
logger = logging.getLogger(__name__)

# ================== ВСПОМОГАТЕЛЬНЫЕ ФУНКЦИИ ==================
camera_lock = asyncio.Lock()

def is_admin(user_id):
    return user_id in ADMIN_IDS

# Синхронные функции захвата (выполняются в потоках)
def take_photo_sync():
    camera = cv2.VideoCapture(LOCAL_CAMERA_INDEX if CAMERA_TYPE == 'local' else IP_CAMERA_URL)
    if not camera.isOpened():
        raise Exception("Не удалось открыть камеру")
    # Прогрев
    for _ in range(5):
        ret, frame = camera.read()
        time.sleep(0.1)
    ret, frame = camera.read()
    camera.release()
    if not ret:
        raise Exception("Не удалось захватить кадр")
    fd, path = tempfile.mkstemp(suffix=".jpg")
    os.close(fd)
    cv2.imwrite(path, frame)
    return path

def record_video_sync(duration):
    camera = cv2.VideoCapture(LOCAL_CAMERA_INDEX if CAMERA_TYPE == 'local' else IP_CAMERA_URL)
    if not camera.isOpened():
        raise Exception("Не удалось открыть камеру")

    # Устанавливаем желаемое разрешение
    target_width = 640
    target_height = 480
    camera.set(cv2.CAP_PROP_FRAME_WIDTH, target_width)
    camera.set(cv2.CAP_PROP_FRAME_HEIGHT, target_height)

    width = int(camera.get(cv2.CAP_PROP_FRAME_WIDTH))
    height = int(camera.get(cv2.CAP_PROP_FRAME_HEIGHT))
    fps = camera.get(cv2.CAP_PROP_FPS)
    if fps <= 0:
        fps = 20

    fd, path = tempfile.mkstemp(suffix=".mp4")
    os.close(fd)
    fourcc = cv2.VideoWriter_fourcc(*'mp4v')
    out = cv2.VideoWriter(path, fourcc, fps, (width, height))

    start_time = time.time()
    frame_count = 0
    while time.time() - start_time < duration:
        ret, frame = camera.read()
        if not ret:
            break
        out.write(frame)
        frame_count += 1

    camera.release()
    out.release()

    elapsed = time.time() - start_time
    file_size = os.path.getsize(path)
    logger.info(f"Видео записано за {elapsed:.2f} сек, кадров: {frame_count}, "
                f"реальный FPS: {frame_count/elapsed:.1f}, размер: {file_size} байт")
    return path

async def capture_photo():
    loop = asyncio.get_event_loop()
    return await loop.run_in_executor(None, take_photo_sync)

async def capture_video(duration):
    loop = asyncio.get_event_loop()
    return await loop.run_in_executor(None, record_video_sync, duration)

# Функция отправки видео с повторными попытками
async def send_video_with_retry(bot, chat_id, video_path, caption=None, retries=3):
    for attempt in range(retries):
        try:
            start_send = time.time()
            with open(video_path, 'rb') as f:
                await bot.send_video(chat_id=chat_id, video=f, caption=caption)
            elapsed = time.time() - start_send
            logger.info(f"Видео отправлено за {elapsed:.2f} сек (попытка {attempt+1})")
            return True
        except TimedOut as e:
            logger.warning(f"Таймаут отправки видео (попытка {attempt+1}/{retries})")
            if attempt == retries - 1:
                raise e
            await asyncio.sleep(2)
    return False

# ================== КОМАНДЫ ==================
async def start(update: Update, context: ContextTypes.DEFAULT_TYPE):
    logger.info(f"Команда /start от {update.effective_user.id}")
    await update.message.reply_text(
        "Привет! Я бот для управления камерой.\n"
        "Используй /help, чтобы узнать список команд."
    )

async def help_command(update: Update, context: ContextTypes.DEFAULT_TYPE):
    logger.info(f"Команда /help от {update.effective_user.id}")
    text = (
        "Доступные команды:\n"
        "/help - это сообщение\n"
        "/photo - сделать один снимок\n"
        "/video - записать одно видео\n"
        "/photo_auto - запустить автоматическую съёмку\n"
        "/stop_auto - остановить все автоматические задачи\n"

    )
    if is_admin(update.effective_user.id):
        text += (
            "/video_auto - запустить автоматическую запись видео\n"
            "/admin - открыть панель настроек\n"
        )
    await update.message.reply_text(text)

async def photo(update: Update, context: ContextTypes.DEFAULT_TYPE):
    logger.info(f"Команда /photo от {update.effective_user.id}")
#   if not is_admin(update.effective_user.id):
#        await update.message.reply_text("Доступ запрещён.")
#        return
    chat_id = update.effective_chat.id
    await update.message.reply_text("📸 Делаю снимок...")
    async with camera_lock:
        try:
            photo_path = await capture_photo()
            with open(photo_path, 'rb') as f:
                await context.bot.send_photo(chat_id=chat_id, photo=f)
            os.remove(photo_path)
        except Exception as e:
            logger.error(f"Ошибка фото: {e}")
            await update.message.reply_text(f"❌ Ошибка: {e}")

async def video(update: Update, context: ContextTypes.DEFAULT_TYPE):
    logger.info(f"Команда /video от {update.effective_user.id}")
#    if not is_admin(update.effective_user.id):
#        await update.message.reply_text("Доступ запрещён.")
#        return
    chat_id = update.effective_chat.id
    duration = config["video_duration"]
    await update.message.reply_text(f"🎥 Записываю видео {duration} сек...")
    try:
        async with camera_lock:
            video_path = await capture_video(duration)
        await send_video_with_retry(context.bot, chat_id, video_path, retries=3)
        os.remove(video_path)
    except TimedOut:
        logger.error("Таймаут отправки видео после всех попыток")
        await update.message.reply_text("❌ Ошибка: таймаут при отправке видео, попробуйте позже.")
    except Exception as e:
        logger.error(f"Ошибка видео: {e}")
        await update.message.reply_text(f"❌ Ошибка: {e}")

# ================== АВТОМАТИЧЕСКИЕ ЗАДАЧИ ==================
async def photo_auto_job(context: ContextTypes.DEFAULT_TYPE):
    job = context.job
    current = job.data['current']
    total = job.data['total']
    if current > total:
        job.schedule_removal()
        return
    chat_id = job.chat_id
    async with camera_lock:
        try:
            photo_path = await capture_photo()
            with open(photo_path, 'rb') as f:
                await context.bot.send_photo(chat_id=chat_id, photo=f, caption=f"Автоснимок #{current}")
            os.remove(photo_path)
        except Exception as e:
            logger.error(f"Ошибка автофото: {e}")
            await context.bot.send_message(chat_id=chat_id, text=f"❌ Ошибка автосъёмки: {e}")
    job.data['current'] += 1

async def video_auto_job(context: ContextTypes.DEFAULT_TYPE):
    job = context.job
    current = job.data['current']
    total = job.data['total']
    if current > total:
        job.schedule_removal()
        return
    chat_id = job.chat_id
    duration = config["video_duration"]
    try:
        async with camera_lock:
            video_path = await capture_video(duration)
        await send_video_with_retry(context.bot, chat_id, video_path, caption=f"Автовидео #{current}", retries=3)
        os.remove(video_path)
    except Exception as e:
        logger.error(f"Ошибка автовидео: {e}")
        await context.bot.send_message(chat_id=chat_id, text=f"❌ Ошибка автовидео: {e}")
    job.data['current'] += 1

async def photo_auto(update: Update, context: ContextTypes.DEFAULT_TYPE):
    logger.info(f"Команда /photo_auto от {update.effective_user.id}")
#    if not is_admin(update.effective_user.id):
#        await update.message.reply_text("Доступ запрещён.")
#        return
    chat_id = update.effective_chat.id
    # Удаляем предыдущие задачи photo_auto для этого чата
    current_jobs = context.job_queue.get_jobs_by_name(f"photo_auto_{chat_id}")
    for job in current_jobs:
        job.schedule_removal()
    interval = config["interval"]
    count = config["count"]
    if count <= 0:
        await update.message.reply_text("Количество должно быть положительным.")
        return
    data = {"current": 1, "total": count}
    context.job_queue.run_repeating(
        photo_auto_job,
        interval=interval,
        first=0,
        chat_id=chat_id,
        name=f"photo_auto_{chat_id}",
        data=data
    )
    await update.message.reply_text(f"✅ Запущена автосъёмка: {count} снимков каждые {interval} сек.")

async def video_auto(update: Update, context: ContextTypes.DEFAULT_TYPE):
    logger.info(f"Команда /video_auto от {update.effective_user.id}")
    if not is_admin(update.effective_user.id):
        await update.message.reply_text("Доступ запрещён.")
        return
    chat_id = update.effective_chat.id
    current_jobs = context.job_queue.get_jobs_by_name(f"video_auto_{chat_id}")
    for job in current_jobs:
        job.schedule_removal()
    interval = config["interval"]
    count = config["count"]
    if count <= 0:
        await update.message.reply_text("Количество должно быть положительным.")
        return
    data = {"current": 1, "total": count}
    context.job_queue.run_repeating(
        video_auto_job,
        interval=interval,
        first=0,
        chat_id=chat_id,
        name=f"video_auto_{chat_id}",
        data=data
    )
    await update.message.reply_text(f"✅ Запущена автовидеосъёмка: {count} видео каждые {interval} сек.")

async def stop_auto(update: Update, context: ContextTypes.DEFAULT_TYPE):
    logger.info(f"Команда /stop_auto от {update.effective_user.id}")
#    if not is_admin(update.effective_user.id):
#        await update.message.reply_text("Доступ запрещён.")
#        return
    chat_id = update.effective_chat.id
    jobs = context.job_queue.jobs()
    removed = 0
    for job in jobs:
        if job.chat_id == chat_id and job.name.startswith(("photo_auto_", "video_auto_")):
            job.schedule_removal()
            removed += 1
    await update.message.reply_text(f"Остановлено {removed} автоматических задач.")

# ================== АДМИН-ПАНЕЛЬ (ИНТЕРАКТИВНАЯ) ==================
# Состояния для ConversationHandler
CHOOSING, SET_INTERVAL, SET_COUNT, SET_DURATION = range(4)

async def admin_panel(update: Update, context: ContextTypes.DEFAULT_TYPE):
    """Вход в админ-панель — показывает меню с настройками."""
    logger.info(f"Команда /admin от {update.effective_user.id}")
    if not is_admin(update.effective_user.id):
        await update.message.reply_text("Доступ запрещён.")
        return ConversationHandler.END

    text = (
        f"Текущие настройки:\n"
        f"📸 Интервал: {config['interval']} сек\n"
        f"🔢 Количество: {config['count']}\n"
        f"🎥 Длительность видео: {config['video_duration']} сек\n\n"
        "Выберите параметр для изменения:"
    )
    keyboard = [
        [
            InlineKeyboardButton("Изменить интервал", callback_data="set_interval"),
            InlineKeyboardButton("Изменить количество", callback_data="set_count"),
        ],
        [
            InlineKeyboardButton("Изменить длительность видео", callback_data="set_duration"),
        ],
        [InlineKeyboardButton("Закрыть", callback_data="close_admin")]
    ]
    reply_markup = InlineKeyboardMarkup(keyboard)
    await update.message.reply_text(text, reply_markup=reply_markup)
    return CHOOSING

async def admin_choosing(update: Update, context: ContextTypes.DEFAULT_TYPE):
    """Обрабатывает нажатия кнопок в состоянии CHOOSING."""
    query = update.callback_query
    await query.answer()
    data = query.data

    if data == "set_interval":
        await query.edit_message_text("Введите новый интервал (в секундах):")
        return SET_INTERVAL
    elif data == "set_count":
        await query.edit_message_text("Введите новое количество повторений:")
        return SET_COUNT
    elif data == "set_duration":
        await query.edit_message_text("Введите новую длительность видео (в секундах):")
        return SET_DURATION
    elif data == "close_admin":
        await query.delete_message()
        return ConversationHandler.END
    else:
        await query.edit_message_text("Неизвестная команда.")
        return CHOOSING

async def set_interval(update: Update, context: ContextTypes.DEFAULT_TYPE):
    return await set_value(update, context, "interval", SET_INTERVAL)

async def set_count(update: Update, context: ContextTypes.DEFAULT_TYPE):
    return await set_value(update, context, "count", SET_COUNT)

async def set_duration(update: Update, context: ContextTypes.DEFAULT_TYPE):
    return await set_value(update, context, "video_duration", SET_DURATION)

async def set_value(update: Update, context: ContextTypes.DEFAULT_TYPE, param_name, current_state):
    """Общая функция для обработки ввода числа."""
    try:
        value = int(update.message.text)
        if value <= 0:
            raise ValueError
    except ValueError:
        await update.message.reply_text("Ошибка: введите положительное число.")
        return current_state  # остаёмся в том же состоянии ввода

    config[param_name] = value
    save_config(config)
    await update.message.reply_text(f"✅ Параметр '{param_name}' установлен в {value}.")

    # Возвращаемся в меню (вызываем admin_panel снова)
    await admin_panel(update, context)
    return CHOOSING

async def cancel(update: Update, context: ContextTypes.DEFAULT_TYPE):
    await update.message.reply_text("Изменение отменено.")
    return ConversationHandler.END

admin_conv = ConversationHandler(
    entry_points=[CommandHandler("admin", admin_panel)],
    states={
        CHOOSING: [CallbackQueryHandler(admin_choosing, pattern="^(set_interval|set_count|set_duration|close_admin)$")],
        SET_INTERVAL: [MessageHandler(filters.TEXT & ~filters.COMMAND, set_interval)],
        SET_COUNT: [MessageHandler(filters.TEXT & ~filters.COMMAND, set_count)],
        SET_DURATION: [MessageHandler(filters.TEXT & ~filters.COMMAND, set_duration)],
    },
    fallbacks=[CommandHandler("cancel", cancel)],
    name="admin_conversation"
)

# ================== ЗАПУСК ==================
def main():
    if not BOT_TOKEN:
        logger.error("Не указан BOT_TOKEN")
        sys.exit(1)
    if not ADMIN_IDS:
        logger.warning("Не указаны ADMIN_IDS, админ-функции будут недоступны.")

    request = HTTPXRequest(
        connect_timeout=30.0,
        read_timeout=180.0,
        write_timeout=180.0,
    )

    application = Application.builder()\
        .token(BOT_TOKEN)\
        .request(request)\
        .build()

    application.add_handler(CommandHandler("start", start))
    application.add_handler(CommandHandler("help", help_command))
    application.add_handler(CommandHandler("photo", photo))
    application.add_handler(CommandHandler("video", video))
    application.add_handler(CommandHandler("photo_auto", photo_auto))
    application.add_handler(CommandHandler("video_auto", video_auto))
    application.add_handler(CommandHandler("stop_auto", stop_auto))
    application.add_handler(admin_conv)  # вместо простого /admin

    logger.info("Бот запущен...")
    application.run_polling(allowed_updates=Update.ALL_TYPES)

if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        logger.exception("Критическая ошибка")
        sys.exit(1)