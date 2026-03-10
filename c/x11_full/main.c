#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xcb/xcb.h>

void print_event(xcb_generic_event_t *ev);

int main()
{
    // Подключаемся к X-серверу
    xcb_connection_t *conn = xcb_connect(NULL, NULL);
    if (xcb_connection_has_error(conn))
    {
        fprintf(stderr, "Ошибка подключения к X-серверу\\n");
        exit(EXIT_FAILURE);
    }

    // Получаем экран (обычно первый доступен)
    const int screen_num = 0;
    xcb_screen_t *screen = xcb_setup_roots_iterator(xcb_get_setup(conn)).data;

    // Параметры окна
    uint32_t values[] = { XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_KEY_PRESS };
    uint32_t value_mask = XCB_CW_EVENT_MASK;

    // Создаем окно
    xcb_window_t win = xcb_generate_id(conn);
    xcb_create_window(
        conn,
        XCB_COPY_FROM_PARENT,  // глубина цвета
        win,                   // идентификатор окна
        screen->root,          // родитель (корень экрана)
        100, 100,             // положение (X,Y)
        400, 300,             // ширина и высота
        1,                     // толщина рамки
        XCB_WINDOW_CLASS_INPUT_OUTPUT,
        screen->root_visual,
        value_mask,
        values
    );

    // Показываем окно
    xcb_map_window(conn, win);
    xcb_flush(conn); // Добавить эту строку

    // Обрабатываем события
    while (1)
    {
        xcb_generic_event_t *ev = xcb_wait_for_event(conn);
        if (!ev) break;
        printf("Получили событие: ");
        print_event(ev); // выводим дамп события
        free(ev);
    }

    // Освобождаем ресурсы
    xcb_disconnect(conn);
    return EXIT_SUCCESS;
}

// Функция для печати содержимого события
void print_event(xcb_generic_event_t *ev)
{
    switch (ev->response_type & ~0x80)
    {
    case XCB_EXPOSE:
        printf("Expose Event\\n");
        break;
    case XCB_KEY_PRESS:
        printf("Key Press Event\\n");
        break;
    default:
        printf("Unknown Event (%d)\\n", ev->response_type);
    }
}
