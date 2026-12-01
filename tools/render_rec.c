/* Host tool: replays a udprec.py recording through src/render.h and writes a PNG
 * contact sheet, for tuning the look without Windows.
 *   render_rec REC OUT.png W H [look options, see src/render.h] [-cols N] T1 [T2 ...]
 * T = seconds since the first packet in the recording. Build: see build.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "../src/render.h"

static void put32(FILE *f, uint32_t v)
{
    uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    fwrite(b, 1, 4, f);
}

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
    put32(f, len);
    fwrite(type, 1, 4, f);
    fwrite(data, 1, len, f);
    uLong crc = crc32(0, (const Bytef *)type, 4);
    crc = crc32(crc, data, len);
    put32(f, (uint32_t)crc);
}

static int write_png(const char *path, const uint32_t *px, int w, int h)
{
    size_t rawlen = (size_t)h * (1 + (size_t)w * 3);
    uint8_t *raw = malloc(rawlen), *z;
    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * (1 + w * 3);
        row[0] = 0;
        for (int x = 0; x < w; x++) {
            uint32_t p = px[(size_t)y * w + x];
            row[1 + x * 3] = (uint8_t)(p >> 16);
            row[2 + x * 3] = (uint8_t)(p >> 8);
            row[3 + x * 3] = (uint8_t)p;
        }
    }
    uLongf zlen = compressBound(rawlen);
    z = malloc(zlen);
    compress2(z, &zlen, raw, rawlen, 6);
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ihdr[13] = {0};
    for (int i = 0; i < 4; i++) {
        ihdr[i] = (uint8_t)(w >> (24 - 8 * i));
        ihdr[4 + i] = (uint8_t)(h >> (24 - 8 * i));
    }
    ihdr[8] = 8;
    ihdr[9] = 2;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)zlen);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: render_rec REC OUT.png W H [opts] T1 [T2 ...]\n");
        return 2;
    }
    struct render_cfg cfg = render_defaults;
    int fw = atoi(argv[3]), fh = atoi(argv[4]), sheet_cols = 4;
    double times[64];
    int nt = 0;
    for (int i = 5; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        int used = render_parse_opt(&cfg, a, v);
        if (used < 0) { fprintf(stderr, "bad value for %s\n", a); return 2; }
        if (used > 0) { i += used - 1; continue; }
        if (!strcmp(a, "-cols") && v) { sheet_cols = atoi(v); i++; }
        else if (nt < 64) times[nt++] = atof(a);
    }

    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    struct renderer r;
    render_init(&r, &cfg);
    render_resize(&r, fw, fh);
    int sc = nt < sheet_cols ? nt : sheet_cols, sr = (nt + sheet_cols - 1) / sheet_cols, gap = 8;
    int W = sc * fw + (sc - 1) * gap, H = sr * fh + (sr - 1) * gap;
    uint32_t *sheet = calloc((size_t)W * H, 4), *frame = malloc((size_t)fw * fh * 4);
    for (size_t i = 0; i < (size_t)W * H; i++)
        sheet[i] = 0x202020;

    uint8_t b[2][63 * 3] = {{0}};
    double t0 = -1, t;
    uint16_t len;
    uint8_t pkt[1024];
    int ti = 0;
    while (ti < nt && fread(&t, 8, 1, f) == 1 && fread(&len, 2, 1, f) == 1 &&
           fread(pkt, 1, len, f) == len) {
        if (t0 < 0)
            t0 = t;
        while (ti < nt && t - t0 >= times[ti]) {
            render_frame(&r, b[0], b[1], frame);
            int ox = (ti % sheet_cols) * (fw + gap), oy = (ti / sheet_cols) * (fh + gap);
            for (int y = 0; y < fh; y++)
                memcpy(&sheet[(size_t)(oy + y) * W + ox], &frame[(size_t)y * fw], (size_t)fw * 4);
            ti++;
        }
        if (len > 1 && pkt[0] < 2)
            memcpy(b[pkt[0]], pkt + 1, len - 1 < sizeof b[0] ? len - 1 : sizeof b[0]);
    }
    fclose(f);
    if (!write_png(argv[2], sheet, W, H))
        return 1;
    printf("%s: %d frames, %dx%d each\n", argv[2], ti, fw, fh);
    return 0;
}
