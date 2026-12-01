/* macview - macOS preview of the billboard, using the same src/render.h as the Windows
 * viewer (so it looks the same). Two sources:
 *   macview [PORT] [options]                live: frames from `billboard.exe -udp HOST:PORT`
 *   macview -replay REC [-from S] [-to S]   replays a udprec.py recording, looping
 * Options:
 *   -from S / -to S   replay range in seconds from the start of the recording
 *   -snap FILE.png    also save the rendered frame about once a second (for checking remotely)
 *   look options      see src/render.h (-aspect, -gain, -glow, -tsize, -taspect, -round, ...)
 * Default port 47620. Cmd+Q or close the window to quit. Build: see build.sh
 * Keys (render_key in src/render.h): 7 8 9 preset (billboard square fill) | 0 flat on/off |
 *       a aspect | + - gain | g glow | s shape | [ ] tile size |
 *       , . tile narrower/wider | \ tile aspect = cell | o rounding | d dot size | r raw.
 *       Replay: space pause | left / right seek 10 s (shift: 60 s).
 *       The title bar shows the settings as options for billboard.exe. */
#import <Cocoa/Cocoa.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../src/render.h"

static struct render_cfg cfg;
static uint8_t leds[2][63 * 3];
static NSLock *lock;
static int port = 47620;
static const char *snap_path;
static double snap_last;

/* ---- replay ---- */
struct rec_pkt {
    double t; /* seconds from the start of the recording */
    const uint8_t *data;
    int len;
};
static const char *replay_path;
static uint8_t *rec_buf;
static struct rec_pkt *rec;
static int nrec;
static double rec_from = 0, rec_to = -1;
static volatile double playhead;
static volatile int paused;
static volatile double seek_req = -1;

static int load_recording(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    rec_buf = malloc((size_t)sz);
    if (!rec_buf || fread(rec_buf, 1, (size_t)sz, f) != (size_t)sz) {
        fclose(f);
        return 0;
    }
    fclose(f);
    int cap = 1024;
    rec = malloc(sizeof *rec * cap);
    double t0 = -1;
    for (long o = 0; o + 10 <= sz;) {
        double t;
        uint16_t len;
        memcpy(&t, rec_buf + o, 8);
        memcpy(&len, rec_buf + o + 8, 2);
        o += 10;
        if (o + len > sz)
            break;
        if (t0 < 0)
            t0 = t;
        if (len >= 2 && rec_buf[o] < 2) { /* billboard boards only */
            if (nrec == cap)
                rec = realloc(rec, sizeof *rec * (cap *= 2));
            rec[nrec].t = t - t0;
            rec[nrec].data = rec_buf + o;
            rec[nrec].len = len;
            nrec++;
        }
        o += len;
    }
    return nrec > 0;
}

static void apply_pkt(const struct rec_pkt *p)
{
    size_t len = (size_t)p->len - 1 < sizeof leds[0] ? (size_t)p->len - 1 : sizeof leds[0];
    memcpy(leds[p->data[0]], p->data + 1, len);
}

/* index of the first packet at or after time t */
static int rec_find(double t)
{
    int lo = 0, hi = nrec;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if (rec[m].t < t) lo = m + 1;
        else hi = m;
    }
    return lo;
}

/* jump to time t: show the latest frame of each board from before t */
static int rec_seek(double t)
{
    int idx = rec_find(t), found = 0;
    [lock lock];
    memset(leds, 0, sizeof leds);
    for (int i = idx - 1; i >= 0 && found != 3; i--) {
        int b = rec[i].data[0];
        if (!(found & (1 << b))) {
            apply_pkt(&rec[i]);
            found |= 1 << b;
        }
    }
    [lock unlock];
    playhead = t;
    return idx;
}

static void *replay_thread(void *arg)
{
    void (^redraw)(void) = (__bridge void (^)(void))arg;
    double end = rec_to > 0 && rec_to < rec[nrec - 1].t ? rec_to : rec[nrec - 1].t;
    int idx = rec_seek(rec_from);
    redraw();
    double last = CFAbsoluteTimeGetCurrent();
    for (;;) {
        usleep(4000);
        double now = CFAbsoluteTimeGetCurrent(), dt = now - last;
        last = now;
        int got = 0;
        if (seek_req >= 0) {
            double t = seek_req;
            seek_req = -1;
            if (t < rec_from) t = rec_from;
            if (t > end) t = end;
            idx = rec_seek(t);
            got = 1;
        }
        if (!paused)
            playhead += dt;
        if (playhead >= end) { /* loop */
            idx = rec_seek(rec_from);
            got = 1;
        }
        [lock lock];
        while (idx < nrec && rec[idx].t <= playhead) {
            apply_pkt(&rec[idx++]);
            got = 1;
        }
        [lock unlock];
        if (got)
            redraw();
    }
    return NULL;
}

/* ---- view ---- */
@interface BBView : NSView {
    struct renderer rend;
    uint32_t *px;
    int pw, ph;
}
- (void)updateTitle;
@end

@implementation BBView
- (instancetype)initWithFrame:(NSRect)r
{
    self = [super initWithFrame:r];
    render_init(&rend, &cfg);
    return self;
}
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (void)updateTitle
{
    char d[256];
    render_describe(&cfg, d, sizeof d);
    NSString *src;
    if (replay_path) {
        int t = (int)playhead;
        src = [NSString stringWithFormat:@"replay %d:%02d%@", t / 60, t % 60, paused ? @" PAUSED" : @""];
    } else {
        src = [NSString stringWithFormat:@"udp/%d", port];
    }
    self.window.title = [NSString stringWithFormat:@"%@   %s", src, d];
}
- (void)viewDidMoveToWindow { [self updateTitle]; }
- (void)keyDown:(NSEvent *)e
{
    NSString *k = e.charactersIgnoringModifiers;
    if (!k.length) {
        [super keyDown:e];
        return;
    }
    unichar c = [k characterAtIndex:0];
    if (replay_path && (c == ' ' || c == NSLeftArrowFunctionKey || c == NSRightArrowFunctionKey)) {
        double step = (e.modifierFlags & NSEventModifierFlagShift) ? 60 : 10;
        if (c == ' ') paused = !paused;
        else seek_req = playhead + (c == NSLeftArrowFunctionKey ? -step : step);
        [self updateTitle];
        return;
    }
    if (!render_key(&cfg, c, render_cell_aspect(&rend))) {
        [super keyDown:e];
        return;
    }
    if (pw) render_reconfig(&rend, &cfg);
    [self updateTitle];
    self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)dirty
{
    (void)dirty;
    NSRect b = [self convertRectToBacking:self.bounds];
    int w = (int)b.size.width, h = (int)b.size.height;
    if (w < 1 || h < 1)
        return;
    if (w != pw || h != ph) {
        free(px);
        px = malloc((size_t)w * h * 4);
        pw = w;
        ph = h;
        render_resize(&rend, w, h);
    }
    uint8_t snap[2][63 * 3];
    [lock lock];
    memcpy(snap, leds, sizeof snap);
    [lock unlock];
    render_frame(&rend, snap[0], snap[1], px);

    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef bc = CGBitmapContextCreate(px, w, h, 8, (size_t)w * 4, cs,
                                            kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
    CGImageRef img = CGBitmapContextCreateImage(bc);
    CGContextDrawImage([NSGraphicsContext currentContext].CGContext, self.bounds, img);
    double now = CFAbsoluteTimeGetCurrent();
    if (snap_path && now - snap_last >= 1.0) {
        snap_last = now;
        NSURL *u = [NSURL fileURLWithPath:@(snap_path)];
        CGImageDestinationRef dst = CGImageDestinationCreateWithURL((__bridge CFURLRef)u, CFSTR("public.png"), 1, NULL);
        if (dst) {
            CGImageDestinationAddImage(dst, img, NULL);
            CGImageDestinationFinalize(dst);
            CFRelease(dst);
        }
    }
    CGImageRelease(img);
    CGContextRelease(bc);
    CGColorSpaceRelease(cs);
}
@end

@interface AppDel : NSObject <NSApplicationDelegate>
@end
@implementation AppDel
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)a { (void)a; return YES; }
@end

int main(int argc, const char **argv)
{
    @autoreleasepool {
        cfg = render_defaults;
        for (int i = 1; i < argc; i++) {
            const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
            int used = render_parse_opt(&cfg, a, v);
            if (used < 0) { fprintf(stderr, "bad value for %s\n", a); return 2; }
            if (used > 0) i += used - 1;
            else if (!strcmp(a, "-snap") && v) snap_path = argv[++i];
            else if (!strcmp(a, "-replay") && v) replay_path = argv[++i];
            else if (!strcmp(a, "-from") && v) rec_from = atof(argv[++i]);
            else if (!strcmp(a, "-to") && v) rec_to = atof(argv[++i]);
            else if (a[0] != '-') port = atoi(a);
            else { fprintf(stderr, "unknown option %s\n", a); return 2; }
        }
        lock = [NSLock new];

        int s = -1;
        if (replay_path) {
            if (!load_recording(replay_path)) {
                fprintf(stderr, "macview: can't read billboard frames from %s\n", replay_path);
                return 1;
            }
            fprintf(stderr, "macview: replaying %s, %d frames, %.0f s\n", replay_path, nrec, rec[nrec - 1].t);
        } else {
            s = socket(AF_INET, SOCK_DGRAM, 0);
            struct sockaddr_in sa = {0};
            sa.sin_family = AF_INET;
            sa.sin_port = htons((uint16_t)port);
            sa.sin_addr.s_addr = INADDR_ANY;
            if (bind(s, (struct sockaddr *)&sa, sizeof sa) != 0) {
                perror("bind");
                return 1;
            }
            fprintf(stderr, "macview: listening on udp/%d\n", port);
        }

        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        AppDel *del = [AppDel new];
        NSApp.delegate = del;

        NSMenu *bar = [NSMenu new], *appm = [NSMenu new];
        NSMenuItem *appi = [NSMenuItem new];
        [bar addItem:appi];
        [appm addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
        appi.submenu = appm;
        NSApp.mainMenu = bar;

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(200, 200, 400, 480)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        win.backgroundColor = NSColor.blackColor;
        BBView *view = [[BBView alloc] initWithFrame:win.contentView.bounds];
        win.contentView = view;
        [win makeKeyAndOrderFront:nil];
        [win makeFirstResponder:view];

        void (^redraw)(void) = ^{
            dispatch_async(dispatch_get_main_queue(), ^{ view.needsDisplay = YES; });
        };

        if (replay_path) {
            pthread_t th;
            pthread_create(&th, NULL, replay_thread, (__bridge_retained void *)[redraw copy]);
            /* keep the replay clock in the title bar current */
            [NSTimer scheduledTimerWithTimeInterval:0.5 repeats:YES block:^(NSTimer *t) {
                (void)t;
                [view updateTitle];
            }];
        } else {
            dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)s, 0,
                                                           dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0));
            dispatch_source_set_event_handler(src, ^{
                uint8_t pkt[1024];
                ssize_t n;
                int got = 0;
                while ((n = recv(s, pkt, sizeof pkt, MSG_DONTWAIT)) > 0) {
                    if (pkt[0] > 1 || n < 2)
                        continue; /* billboard only */
                    size_t len = (size_t)n - 1 < sizeof leds[0] ? (size_t)n - 1 : sizeof leds[0];
                    [lock lock];
                    memcpy(leds[pkt[0]], pkt + 1, len);
                    [lock unlock];
                    got = 1;
                }
                if (got)
                    redraw();
            });
            dispatch_resume(src);
        }

        [NSApp activateIgnoringOtherApps:YES];
        [NSApp run];
    }
    return 0;
}
