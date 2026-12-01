/* fakepipe.exe - stands in for segatools' chuniio LED pipe, for testing billboard.exe
 * without the game. Creates \\.\pipe\chuni_led with the same parameters as
 * games/chuniio/pipeimpl.c and streams escaped frames for boards 0, 1 and 2 at ~60 fps.
 * The pattern is a scrolling gradient, so every byte value (including 0xE0 / 0xD0,
 * which must be escaped) shows up regularly. Ctrl+C to stop. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

#include "decode.h"

int main(void)
{
    const wchar_t *name = L"\\\\.\\pipe\\chuni_led";
    for (;;) {
        HANDLE h = CreateNamedPipeW(name, PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT,
                                    PIPE_UNLIMITED_INSTANCES, 2 + LED_MAX_BYTES * 2, 0, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            fprintf(stderr, "CreateNamedPipe failed (%lu), is the game running?\n", GetLastError());
            Sleep(1000);
            continue;
        }
        printf("waiting for a client on \\\\.\\pipe\\chuni_led ...\n");
        if (!ConnectNamedPipe(h, NULL) && GetLastError() != ERROR_PIPE_CONNECTED) {
            CloseHandle(h);
            continue;
        }
        printf("client connected\n");
        for (unsigned t = 0;; t++) {
            int ok = 1;
            for (int bd = 0; bd < LED_NBOARDS && ok; bd++) {
                uint8_t rgb[LED_MAX_BYTES], out[2 + LED_MAX_BYTES * 2];
                for (int i = 0; i < led_board_bytes[bd] / 3; i++) {
                    unsigned v = (i * 9 + t * 3) & 0xFF;
                    rgb[i * 3 + 0] = (uint8_t)(bd == 0 ? v : 255 - v);
                    rgb[i * 3 + 1] = (uint8_t)((v + 85) & 0xFF);
                    rgb[i * 3 + 2] = (uint8_t)(bd == 1 ? v : (v + 170) & 0xFF);
                }
                int n = led_encode(bd, rgb, out);
                DWORD w;
                ok = WriteFile(h, out, n, &w, NULL) && w == (DWORD)n;
            }
            if (!ok)
                break;
            Sleep(16);
        }
        printf("client gone\n");
        FlushFileBuffers(h);
        DisconnectNamedPipe(h);
        CloseHandle(h);
    }
}
