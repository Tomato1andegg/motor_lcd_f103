#ifndef UI_ASSETS_H
#define UI_ASSETS_H

#include <stdint.h>

typedef struct
{
    uint16_t width;
    uint16_t height;
    const uint8_t *data;
} UiBitmap;

extern const UiBitmap UI_TITLE_ZH;
extern const UiBitmap UI_VOLTAGE_ZH;
extern const UiBitmap UI_SPEED_ZH;

#endif
