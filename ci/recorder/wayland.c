// wayland.c, проверочный выход с заданным расписанием сбоев
// Copyright (c) 2021-2026 Елчинян Арен Артурович
// Архитектура amd64, Linux, Wayland wlr-screencopy v1
// Подсистема проверки записи экрана, общедоступный
#include "test-server.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wayland-server.h>

static int requests;
static const char *scenario;

// Клиент освобождает объект согласно протоколу
static void destroy(struct wl_client *c, struct wl_resource *res) {
    (void)c;
    wl_resource_destroy(res);
}

// Меняем цвет кадра и при необходимости имитируем задержку или отказ
static void copy(struct wl_client *c, struct wl_resource *res, struct wl_resource *dst) {
    (void)c;
    if (requests == 4 && !strcmp(scenario,"slow")) {
        sleep(6);
    }

    if (requests == 4 && !strcmp(scenario,"stall")) {
        sleep(18);
    }

    if ((requests == 5 && !strcmp(scenario,"fault")) || !strcmp(scenario,"never")) {
        zwlr_screencopy_frame_v1_send_failed(res);
        return;
    }

    struct wl_shm_buffer *buffer = wl_shm_buffer_get(dst);
    assert(buffer != NULL);
    wl_shm_buffer_begin_access(buffer);
    uint8_t *base = wl_shm_buffer_get_data(buffer);
    int w = wl_shm_buffer_get_width(buffer);
    int h = wl_shm_buffer_get_height(buffer);
    int stride = wl_shm_buffer_get_stride(buffer);
    for (int y = 0; y < h; ++y) {
        uint8_t *line = base + y * stride;
        for (int x = 0; x < w; ++x) {
            line[x*4+0] = (uint8_t)x;
            line[x*4+1] = (uint8_t)(requests * 17);
            line[x*4+2] = (uint8_t)y;
            line[x*4+3] = 255;
        }
    }

    wl_shm_buffer_end_access(buffer);
    zwlr_screencopy_frame_v1_send_flags(res,0);
    zwlr_screencopy_frame_v1_send_ready(res,0,requests,0);
}

// В сценарии resize меняются разрешение и пропорции выхода
static void capture(struct wl_client *c, struct wl_resource *r, uint32_t id,
                    int32_t cursor, struct wl_resource *output) {
    (void)r;
    (void)cursor;
    (void)output;
    static const struct zwlr_screencopy_frame_v1_interface frame = {.copy=copy,.destroy=destroy};
    struct wl_resource *res = wl_resource_create(c,&zwlr_screencopy_frame_v1_interface,1,id);
    assert(res != NULL);
    wl_resource_set_implementation(res,&frame,NULL,NULL);
    ++requests;
    int resize = !strcmp(scenario,"resize") && requests > 7 && requests < 17;
    int w = resize ? 640 : 320;
    int h = resize ? 480 : 200;
    if (!strcmp(scenario,"full")) {
        w = 1920;
        h = 1080;
    }

    zwlr_screencopy_frame_v1_send_buffer(res,WL_SHM_FORMAT_XRGB8888,w,h,w*4);
}

// Открыть протокол захвата для одного тестового клиента
static void manager(struct wl_client *c, void *data, uint32_t version, uint32_t id) {
    (void)data;
    static const struct zwlr_screencopy_manager_v1_interface impl = {.capture_output=capture,.destroy=destroy};
    struct wl_resource *res = wl_resource_create(c,&zwlr_screencopy_manager_v1_interface,version,id);
    assert(res != NULL);
    wl_resource_set_implementation(res,&impl,NULL,NULL);
}

// Зарегистрировать выход внутри изолированного сеанса
static void monitor(struct wl_client *c, void *data, uint32_t version, uint32_t id) {
    (void)data;
    struct wl_resource *res = wl_resource_create(c,&wl_output_interface,version,id);
    assert(res != NULL);
    wl_output_send_mode(res,WL_OUTPUT_MODE_CURRENT,320,200,60000);
}

// Запуск допускается только с явным именем локального сокета
int main(int argc, char **argv) {
    assert(argc == 3);
    scenario = argv[1];
    struct wl_display *d = wl_display_create();
    assert(d != NULL);
    assert(wl_display_init_shm(d) == 0);
    assert(wl_global_create(d,&wl_output_interface,1,NULL,monitor));
    assert(wl_global_create(d,&zwlr_screencopy_manager_v1_interface,1,NULL,manager));
    assert(wl_display_add_socket(d,argv[2]) == 0);
    puts("READY");
    fflush(stdout);
    wl_display_run(d);
    return 0;
}
