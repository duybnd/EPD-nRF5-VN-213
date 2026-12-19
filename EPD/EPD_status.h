#ifndef EPD_STATUS_H
#define EPD_STATUS_H

#include <stdint.h>

typedef enum {
    EPD_STATUS_SCENE_ADVERTISING = 0,
    EPD_STATUS_SCENE_CONNECTED,
    EPD_STATUS_SCENE_TRANSFER,
    EPD_STATUS_SCENE_REFRESH,
    EPD_STATUS_SCENE_ERROR,
    EPD_STATUS_SCENE_SUCCESS,
} epd_status_scene_t;

void epd_status_trigger(epd_status_scene_t scene);

#endif
