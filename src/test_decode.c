/* Host test for decode.h: random frames -> segatools-style encode -> decode, byte-split
 * at random points, with garbage and truncated frames mixed in. Build: cc test_decode.c */
#include <stdio.h>
#include <stdlib.h>

#include "decode.h"

static uint8_t got[LED_NBOARDS][LED_MAX_BYTES];
static int got_board = -1, got_count;

static void cb(int board, const uint8_t *rgb)
{
    memcpy(got[board], rgb, led_board_bytes[board]);
    got_board = board;
    got_count++;
}

int main(void)
{
    struct led_decoder d = {.cb = cb};
    uint8_t rgb[LED_MAX_BYTES], enc[2 + LED_MAX_BYTES * 2];
    int fails = 0, escapes = 0;
    srand(1234);
    for (int iter = 0; iter < 20000; iter++) {
        int bd = rand() % LED_NBOARDS;
        for (int i = 0; i < led_board_bytes[bd]; i++)
            rgb[i] = (rand() % 4 == 0) ? (rand() % 2 ? 0xE0 : 0xD0) : (uint8_t)rand();
        int n = led_encode(bd, rgb, enc);
        escapes += n - 2 - led_board_bytes[bd];

        /* sometimes feed a truncated frame or line noise first: the next sync must resync */
        if (rand() % 10 == 0) {
            int cut = 2 + rand() % (n - 2);
            for (int i = 0; i < cut; i++)
                led_decode_byte(&d, enc[i]);
        }
        if (rand() % 10 == 0)
            for (int i = 0; i < 5; i++)
                led_decode_byte(&d, (uint8_t)(rand() % 0xD0));

        int before = got_count;
        for (int i = 0; i < n; i++)
            led_decode_byte(&d, enc[i]);
        if (got_count != before + 1 || got_board != bd || memcmp(got[bd], rgb, led_board_bytes[bd])) {
            if (fails++ < 5)
                printf("FAIL iter %d board %d\n", iter, bd);
        }
    }
    printf("%s: 20000 frames, %d escaped bytes, %d failures\n", fails ? "FAIL" : "OK", escapes, fails);
    return fails != 0;
}
