/* The screen's power, shared by every viewer:
 *   off      a completely black screen until the first LED frame that isn't all dark
 *            (`live`: the game is connected and has sent one; it stays set until the game
 *            goes away), then the screen turns on (starts counts the times it did)
 *   on       on_t counts the seconds since; when the game goes away it fades to black over
 *            1.5 s (fade 1 -> 0) and is off again, so the next start boots again. If the game
 *            comes back while it's fading, it just stays on.
 * LEDs going dark while the game runs don't restart anything.
 * Plain C, no OS dependencies. */
#pragma once

struct power {
    int off;         /* screen off (black) */
    float fade;      /* 1 = on .. 0 = faded out */
    float on_t;      /* seconds since the screen turned on (CRT power-on, boot animations) */
    unsigned starts; /* +1 every time it turns on */
};

/* On, for a long time (the tools). */
static inline void power_init(struct power *p)
{
    p->off = 0;
    p->fade = 1;
    p->on_t = 1000;
    p->starts = 0;
}

/* Advances by dt seconds; `live` as above. */
static inline void power_tick(struct power *p, int live, float dt)
{
    if (p->off) {
        if (!live)
            return;
        p->off = 0;
        p->fade = 1;
        p->on_t = 0;
        p->starts++;
    } else if (!live) {
        p->fade -= dt / 1.5f;
        if (p->fade <= 0) {
            p->fade = 0;
            p->off = 1;
            return;
        }
    } else {
        p->fade = 1;
    }
    p->on_t += dt;
}
