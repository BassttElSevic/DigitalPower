/* A landscape synthesized one scanline at a time. All dimensions are pixels. */
#include "orbit.h"
#include "lcd.h"
#include "iris_letters.inc"

_Static_assert(LCD_WIDTH == 320 && LCD_HEIGHT == 172, "Compose Orbit in landscape");

typedef struct {
    uint32_t zenith, haze, horizon, light, shadow;
} Palette;

enum { ROSE = 0xd60270, IRIS = 0x9b4f96, COBALT = 0x0038a8 };
static const Palette twilight[] = {
    {0x140b36, 0xb51c81, 0xff8393, 0xfff3d6, 0x15104a},
    {0x15042a, ROSE,     0xff799f, 0xffdfef, 0x281049},
    {0x130a3a, 0x8d259c, 0xf66fcc, 0xfff1f5, 0x1e1045},
    {0x090831, 0x452695, 0xff5098, 0xf7cfff, 0x111253},
    {0x060a2e, 0x342785, 0xcc57ae, 0xb7e8ff, 0x090c46},
    {0x0a1039, 0x7237b6, 0xff649a, 0xffefe9, 0x191248},
};
typedef struct {
    Palette p;
    int cx, cy, tilt;
    uint32_t time;
} Scene;

/* Independent R/B lanes. t is in [0,256]. */
static uint32_t mix(uint32_t a, uint32_t b, unsigned t)
{
    uint32_t rb = (a & 0xff00ff)*(256-t) + (b & 0xff00ff)*t;
    uint32_t g = (a & 0xff00)*(256-t) + (b & 0xff00)*t;
    return ((rb >> 8) & 0xff00ff) | ((g >> 8) & 0xff00);
}

static uint32_t noise(uint32_t n)
{
    n ^= n >> 16;
    n *= 0x7feb352dU;
    return n ^ (n >> 15);
}

static int magnitude(int x) { return x < 0 ? -x : x; }

/* Parabolic sine approximation for a continuous orbit across the 30 detents. */
static int wave(unsigned step)
{
    unsigned t = step % ORBIT_STEPS;
    int x = (int)(t % 15);
    int height = 4*x*(15-x);
    return t < 15 ? height : -height;
}

static Scene compose(unsigned step, uint32_t time)
{
    step %= ORBIT_STEPS;
    Palette a = twilight[step/5], b = twilight[(step/5+1) % 6];
    unsigned f = (step % 5)*256/5;
    Palette p = {mix(a.zenith,b.zenith,f), mix(a.haze,b.haze,f),
                 mix(a.horizon,b.horizon,f), mix(a.light,b.light,f),
                 mix(a.shadow,b.shadow,f)};
    return (Scene){p, 215 + wave(step)/12, 58 - wave(step+7)/22,
                   3 + wave(step+5)/17, time};
}

/* Elliptical annuli disappear behind the body on the far side. */
static uint32_t planet(const Scene *s, int dx, int dy, uint32_t sky)
{
    const Palette *p = &s->p;
    int r2 = dx*dx + dy*dy;
    int v = dy*32 + dx*s->tilt;
    int ring = dx*dx + v*v/40;
    if (r2 < 5500) {
        int glow = (5500-r2)/23;
        sky = mix(sky, p->horizon, glow*glow/256);
    }
    if (r2 <= 37*37) {
        int latitude = dy + dx/6 + dx*dx/180;
        int band = (latitude+48) % 11;
        unsigned t = (unsigned)(latitude+38)*3;
        if (t > 256) t = 256;
        sky = mix(p->light, p->horizon, t);
        if (latitude > -15 && band < 2) sky = mix(sky,p->light,55);
        if (latitude > 0) sky = mix(sky,p->haze,latitude*4);
        if (r2 > 35*35) sky = mix(sky,p->light,130);
        if (r2 > 36*36) sky = p->light;
    }
    if ((v >= 0 || r2 > 37*37) && ring >= 52*52 && ring <= 85*85) {
        if (ring <= 57*57 || (ring >= 60*60 && ring <= 72*72))
            sky = mix(p->light,p->horizon,(ring-52*52)/17);
        else if (ring < 76*76 || ring > 83*83)
            sky = mix(sky,p->light,160);
    }
    return sky;
}

/* Key heights above the shore every eight columns. Linear interpolation
 * preserves sharp peaks without recomputing noise octaves for each pixel. */
static void mountains(uint16_t *row, unsigned y, const Scene *s)
{
    static const uint8_t back[] = {
        36,39,31,33,42,50,39,37,28,30,23,18,26,22,15,14,20,19,12,6,4,
        8,14,19,15,17,22,29,31,37,46,40,35,28,34,39,34,44,50,46,43
    };
    static const uint8_t front[] = {
        31,27,24,17,19,14,11,16,14,10,7,10,15,12,10,5,3,0,0,0,0,
        0,0,1,5,8,8,6,11,13,16,14,18,25,27,34,30,23,25,24,27
    };
    int rise = ORBIT_HORIZON - (int)y;
    uint16_t far = LCD_RGB565(mix(IRIS,s->p.horizon,142-rise*2));
    uint16_t near = LCD_RGB565(mix(s->p.shadow,IRIS,116-rise));
    uint16_t shore = LCD_RGB565(mix(s->p.shadow,0x010315,128));
    for (int i = 0; i < LCD_WIDTH/8; ++i) {
        int a = back[i]*8, b = front[i]*8;
        for (int j = 0; j < 8; ++j) {
            int x = i*8+j;
            int detail = (int)(noise(x) >> 28);
            int level = rise*8-detail;
            if (level <= a) row[x] = far;
            if (level <= b) row[x] = near;
            if (level <= (magnitude(x-160)-94)*2) row[x] = shore;
            a += back[i+1]-back[i];
            b += front[i+1]-front[i];
        }
    }
    /* Spruce silhouettes on the two promontories. */
    static const uint16_t trees[][2] = {
        {1,41},{9,32},{17,51},{26,24},{34,19},{41,24},{50,11},{59,9},
        {255,8},{266,13},{277,12},{283,20},{293,33},{302,23},{313,42},{319,29}
    };
    for (unsigned i = 0; i < sizeof trees/sizeof *trees; ++i) {
        int x = trees[i][0], h = trees[i][1], d = h-rise;
        if (d < 0) continue;
        int width = (d + d%7*2)/6;
        for (int k = x-width; k <= x+width; ++k)
            if ((unsigned)k < LCD_WIDTH) row[k] = shore;
    }
}

/* BLUE / IRIS. Retain the bitmap counters, widen the capitals and shear each
 * scanline. Draw both shadow layers into the same row before the face. */
static void title(uint16_t *row, int y)
{
    enum { B, L, U, E, I, R, S };
    static const uint8_t words[][4] = { {B,L,U,E}, {I,R,I,S} };
    static const uint8_t x0[][4] = { {18,40,62,84}, {25,44,66,86} };
    static const uint8_t source[] = {
        0,1,2, 3,3,4,4,4, 5,6,7, 8,9,10,11,12,13,14,15, 16,17,18
    };
    unsigned line = y >= 44;
    int dy = y - (line ? 44 : 16);
    for (int depth = 2; depth >= 0; --depth) {
        int v = dy - depth*2;
        if ((unsigned)v >= sizeof source) continue;
        uint32_t face = mix(0xfffbea, line ? 0xe4ceff : 0xffbee4, v*11);
        uint16_t ink = LCD_RGB565(depth == 2 ? 0x170933 : depth == 1 ? 0x713398 : face);
        for (unsigned i = 0; i < 4; ++i) {
            uint16_t bits = letters[words[line][i]][source[v]];
            /* Give R a stepped diagonal leg to distinguish it from A. */
            if (words[line][i] == R && v >= 11)
                bits = 7U | (7U << (6+(v-11)/2));
            int x = x0[line][i] + (21-v)/5 - depth;
            for (int j = 0; j < 18; ++j)
                if (bits & (1U << (4*j/5))) row[x+j] = ink;
        }
    }
}

static void constellation(uint16_t *row, int y)
{
    static const uint8_t pos[][2] = {{142,28},{155,22},{164,25},{173,15},{187,10}};
    static const uint32_t color[] = {ROSE, ROSE, IRIS, COBALT, COBALT};
    for (unsigned i = 0; i < 5; ++i) {
        int d = magnitude(y-pos[i][1]), x = pos[i][0];
        if (d > 2) continue;
        uint16_t glow = LCD_RGB565(mix(color[i],0xffffff,d == 2 ? 56 : 118));
        row[x] = d ? glow : 0xffff;
        if (!d) row[x-1] = row[x+1] = glow;
    }
}

static void sky(uint16_t *row, unsigned y, const Scene *s)
{
    const Palette *p = &s->p;
    uint32_t base = y < 68 ? mix(p->zenith,p->haze,y*y/18)
                           : mix(p->haze,p->horizon,(y-68)*256/48);
    uint16_t color = LCD_RGB565(base);
    for (int x = 0; x < LCD_WIDTH; ++x) row[x] = color;
    for (int dx = -85; dx <= 85; ++dx)
        row[s->cx + dx] = LCD_RGB565(planet(s,dx,(int)y-s->cy,base));
    if (y < 80) {
        uint32_t star = noise(y*4513);
        for (unsigned i = 0; i < 3; ++i) {
            star = noise(star+79);
            unsigned x = star % LCD_WIDTH;
            if (row[x] == color) row[x] = LCD_RGB565(mix(base,0xffffff,55+(star>>25)));
        }
        int d = 47 - (int)y;
        if (d >= 0 && d < 11) {
            for (int k = 0; k < 3; ++k) {
                int x = 279+3*d+k;
                if (row[x] == color) row[x] = LCD_RGB565(mix(base,p->light,240-21*d-6*k));
            }
        }
        constellation(row,y);
    }
    if (y >= 62) mountains(row,y,s);
    if (y < 78) title(row,y);
}

static void lake(uint16_t *row, unsigned y, const Scene *s)
{
    unsigned d = y - ORBIT_HORIZON;
    const Palette *p = &s->p;
    uint32_t deep = mix(COBALT, 0x03072b, 40+d*3);
    uint32_t tint = mix(p->horizon, COBALT, 50+d*3);
    uint32_t light = mix(p->light, p->horizon, 25+d*4);
    unsigned width = 4+d/6;
    uint32_t drift = noise(y*23) + s->time * (1+d/16);
    int spread = 22 + (int)d/2;
    for (int x = 0; x < LCD_WIDTH;) {
        unsigned start = drift+x;
        uint32_t ripple = noise(start/width);
        int dist = magnitude(x-s->cx + (int)(ripple%21)-10);
        int edge = magnitude(x-160);
        uint32_t c = mix(deep,tint,dist >= 115 ? 0 : 230-dist*2);
        if (edge > 88+(int)d + (int)(ripple & 15)) c = deep;
        if (dist < spread && ((ripple>>8)&127) > d+18)
            c = mix(c,light,256-128*dist/spread);
        else if ((ripple & 15) < 3) c = mix(c,p->light,45);
        int end = x + width - start%width;
        if (end > LCD_WIDTH) end = LCD_WIDTH;
        uint16_t color = LCD_RGB565(c);
        while (x < end) row[x++] = color;
    }
}

static void scanline(uint16_t *dst, unsigned x, unsigned y, unsigned count, void *ctx)
{
    /* Orbit_Draw always requests complete, full-width rows. */
    (void)x;
    (void)count;
    if (y < ORBIT_HORIZON) sky(dst,y,ctx);
    else lake(dst,y,ctx);
}

bool Orbit_Draw(unsigned detent, uint32_t frame, bool whole)
{
    Scene scene = compose(detent,frame);
    unsigned first = whole ? 0 : ORBIT_HORIZON;
    return LCD_Render(0,first,LCD_WIDTH,LCD_HEIGHT-first,scanline,&scene);
}
