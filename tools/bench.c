/* Host benchmark: renders frames from a recording through src/render.h and reports the
 * time per frame. Usage: bench REC W H [look options] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/render.h"

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: bench REC W H [look options]\n");
        return 2;
    }
    struct render_cfg cfg = render_defaults;
    for (int i = 4; i < argc; i++) {
        int used = render_parse_opt(&cfg, argv[i], i + 1 < argc ? argv[i + 1] : NULL);
        if (used <= 0) {
            fprintf(stderr, "bad option %s\n", argv[i]);
            return 2;
        }
        i += used - 1;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f)
        return 1;
    static uint8_t frames[4000][2][63 * 3];
    uint8_t cur[2][63 * 3] = {{0}};
    int nf = 0;
    double t;
    uint16_t len;
    uint8_t pkt[1024];
    long skip = 0;
    while (nf < 4000 && fread(&t, 8, 1, f) == 1 && fread(&len, 2, 1, f) == 1 &&
           fread(pkt, 1, len, f) == len) {
        if (++skip < 12000 || len < 2 || pkt[0] > 1) /* skip fakepipe + boot */
            continue;
        memcpy(cur[pkt[0]], pkt + 1, len - 1);
        if (pkt[0] == 1)
            memcpy(frames[nf++], cur, sizeof cur);
    }
    fclose(f);

    int w = atoi(argv[2]), h = atoi(argv[3]);
    struct renderer r;
    render_init(&r, &cfg);
    render_resize(&r, w, h);
    uint32_t *out = malloc((size_t)w * h * 4);
    render_frame(&r, frames[0][0], frames[0][1], out); /* warm up */
    /* worst case: every frame rendered (defeat the unchanged-frame skip) */
    double t0 = now();
    for (int i = 0; i < nf; i++) {
        r.last[0][0] ^= 1;
        render_frame(&r, frames[i][0], frames[i][1], out);
    }
    double worst = (now() - t0) * 1000 / nf;
    /* realistic: as the viewer runs it */
    int drawn = 0;
    t0 = now();
    for (int i = 0; i < nf; i++)
        drawn += render_frame(&r, frames[i][0], frames[i][1], out);
    double real = (now() - t0) * 1000 / nf;
    printf("%5dx%-5d panel %4dx%-4d: worst %5.2f ms/frame (%2.0f%% core @17fps), real %5.2f ms (%2.0f%%, %d/%d frames drawn)\n",
           w, h, r.pw, r.ph, worst, worst * 1.7, real, real * 1.7, drawn, nf);
    return 0;
}
