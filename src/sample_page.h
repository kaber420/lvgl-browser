#pragma once

#include <stdint.h>

// Página binaria TLV de muestra, usada cuando no hay red WiFi.
// Muestra un panel gris y texto blanco diciendo "Sin conexión".
static const uint8_t SAMPLE_TLV[] = {
    // 0x15: TYPE_ABS_PANEL
    // Length: 10
    0x15, 0x00, 0x0A, 
    0x00, 0x14, // x: 20
    0x00, 0x14, // y: 20
    0x01, 0x18, // w: 280
    0x00, 0x64, // h: 100
    0x00, 0x00, // bg_color: 0x0000 (negro puro en RGB565)

    // 0x11: TYPE_ABS_TEXT
    // Length: 25 (x,y,w,h,style=8 + 17 bytes str)
    0x11, 0x00, 0x19, 
    0x00, 0x28, // x: 40
    0x00, 0x28, // y: 40
    0x00, 0xF0, // w: 240
    0x00, 0x32, // h: 50
    0x00,       // style: 0
    'S', 'i', 'n', ' ', 'c', 'o', 'n', 'e', 'x', 'i', 'o', 'n', ' ', 'W', 'i', 'F', 'i'
};
