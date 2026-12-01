/* Decoder/encoder for segatools' chuniio LED stream (games/chuniio/ledoutput.c):
 *   0xE0, board, data...   where data bytes 0xE0 / 0xD0 are sent as 0xD0, byte-1.
 * Plain C, no OS dependencies, so it can be tested on any host. */
#pragma once
#include <stdint.h>
#include <string.h>

#define LED_FRAME_SYNC 0xE0
#define LED_FRAME_ESC 0xD0
#define LED_NBOARDS 3
#define LED_MAX_BYTES (63 * 3)

static const int led_board_bytes[LED_NBOARDS] = {53 * 3, 63 * 3, 31 * 3};

typedef void (*led_frame_cb)(int board, const uint8_t *rgb);

struct led_decoder {
    int state; /* 0 idle, 1 expecting board id, 2 data */
    int board, pos, esc;
    uint8_t buf[LED_MAX_BYTES];
    led_frame_cb cb;
};

static inline void led_decode_byte(struct led_decoder *d, uint8_t b)
{
    if (b == LED_FRAME_SYNC) { /* never appears inside data thanks to escaping */
        d->state = 1;
        return;
    }
    if (d->state == 1) {
        if (b < LED_NBOARDS) {
            d->board = b;
            d->pos = 0;
            d->esc = 0;
            d->state = 2;
        } else {
            d->state = 0;
        }
    } else if (d->state == 2) {
        if (!d->esc && b == LED_FRAME_ESC) {
            d->esc = 1;
            return;
        }
        if (d->esc) {
            b++;
            d->esc = 0;
        }
        d->buf[d->pos++] = b;
        if (d->pos == led_board_bytes[d->board]) {
            d->cb(d->board, d->buf);
            d->state = 0;
        }
    }
}

/* Same as segatools' escape_led_data(); returns bytes written to out
 * (needs room for 2 + 2 * led_board_bytes[board]). */
static inline int led_encode(int board, const uint8_t *rgb, uint8_t *out)
{
    int o = 0;
    out[o++] = LED_FRAME_SYNC;
    out[o++] = (uint8_t)board;
    for (int i = 0; i < led_board_bytes[board]; i++) {
        uint8_t b = rgb[i];
        if (b == LED_FRAME_SYNC || b == LED_FRAME_ESC) {
            out[o++] = LED_FRAME_ESC;
            b--;
        }
        out[o++] = b;
    }
    return o;
}
