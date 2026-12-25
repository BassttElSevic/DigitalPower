/* Blue Iris. Two translucent folds drawn directly into the LCD scanline. */
#include "iris.h"
#include "lcd.h"
#include "iris_letters.inc"
#include "iris_sine.inc"

typedef struct {
    int angle, shift, twist, breath, drift;
} Silk;

static inline int wave(int phase) { return sine[(unsigned)phase & 511U]; }
static inline int abs_i(int x) { return x < 0 ? -x : x; }
static inline int limit(int x) { return x > 255 ? 255 : x; }

/* Warp the space between the two creases. Each side of a crease has
 * a different falloff; the narrow highlights follow its curvature. */
static inline int fold(int d, int skew)
{
    int a = abs_i(d);
    int haze = 260 - (d < 0 ? a*3 : a*2);
    if (haze < 0) return 0;
    int edge = a < 26 ? (26-a)*5 : 0;
    int threads = wave(8*d + skew);
    if (threads < 178) threads = 178;
    return edge + ((haze * (140 + ((threads-178)>>1))) >> 8);
}

/* A small woven signature. Reuse the seven glyphs, sampling 14x19 at half scale. */
static void signature(uint16_t *row, unsigned left, unsigned y, unsigned width)
{
    enum { B,L,U,E,I,R,S };
    static const uint8_t word[] = {B,L,U,E,I,R,I,S};
    static const uint16_t start[] = {219,230,241,252,270,279,290,299};
    static const uint8_t rows[] = {0,3,4,6,9,11,13,14,16,18};
    if (y < 150 || y >= 150+sizeof rows) return;
    for (unsigned i = 0; i < sizeof word; ++i) {
        uint16_t bits = letters[word[i]][rows[y-150]];
        if (word[i] == R && y >= 154) bits = 7U | (7U << (y-148));
        for (unsigned x = 0; x < 7; ++x) {
            unsigned col = start[i] + x - left;
            if (col < width && (bits & (1U << (2*x)))) row[col] = LCD_RGB565(0xdeb8d9);
        }
    }
}

enum { TICKS = 16, PERIOD = IRIS_STEPS*TICKS, SPAN = 4, NODES = LCD_WIDTH/SPAN + 1, FLOW_RADIUS = 38 };
_Static_assert(LCD_WIDTH % SPAN == 0 && LCD_HEIGHT % 2 == 0, "Invalid interpolation grid");

/* The phase follows the shortest arc, including the 29 <-> 0 seam.
 * A single click has an intermediate pose. Large jumps ease out. */
static int advance(int position, int target)
{
    int d = (target-position + 3*PERIOD/2) % PERIOD - PERIOD/2;
    int speed = (abs_i(d)*3)/4;
    if (speed < TICKS/2) speed = TICKS/2;
    if (abs_i(d) <= speed) return target;
    return (position + (d < 0 ? -speed : speed) + PERIOD) % PERIOD;
}

static Silk shape(const IrisState *state)
{
    int angle = 135 + (int)state->position*512/PERIOD;
    int time = (int)(state->frame & 511)*4;
    return (Silk){angle, wave(angle)/2, 184 + wave(angle+75)/4,
                  wave(time)/2, wave(time+128)/2};
}

typedef struct {
    int h, offset, ripple;
} Warp;

static Warp warp(const Silk *s, int y)
{
    int h = y - LCD_HEIGHT/2;
    int weight = abs_i(h) >= FLOW_RADIUS ? 0 : (wave(h*256/FLOW_RADIUS + 128) + 256)/9;
    return (Warp){h, wave(s->angle + 2*h)/4 + s->drift*weight/128, s->breath*weight/128};
}

static inline uint16_t sample(const Silk *s, Warp w, int x)
{
    x -= LCD_WIDTH/2;
    int v = 3*w.h + x + wave(x + w.offset + s->angle)/3;
    int u = 2*x + (wave(v/2 + s->shift)*s->twist)/256;
    int a = v + wave(u + s->shift)/2 + w.ripple;
    int b = v - wave((u*3)/4 + s->angle)/2 - w.ripple;
    int rose = fold(a+52, u);
    int blue = fold(52-b, -u);
    int lilac = fold((a+b)/2 + wave(u/2)/3, u) >> 1;
    int red = 10 + rose + (blue>>2) + lilac;
    int green = 4 + (rose*rose>>9) + (blue*blue>>9) + (lilac>>1);
    int violet = 30 + (rose>>1) + blue + lilac;
    return LCD_RGB565((uint32_t)(limit(red)<<16 | limit(green)<<8 | limit(violet)));
}

/* Keep two rows of control points, not a copy of the display. Each 4x2 cell
 * is determined by its four corners, so unchanged corners can be skipped
 * exactly. Compare the old and new shapes, including pixels returning to dark. */
typedef struct {
    uint16_t color[NODES];
    bool changed[NODES];
} Edge;

typedef struct { Edge *top, *bottom; } Strip;

static void evaluate(Edge *edge, const Silk *now, const Silk *old, unsigned y)
{
    Warp w = warp(now,y), prior = old ? warp(old,y) : w;
    bool same = old && now->angle == old->angle &&
                w.offset == prior.offset && w.ripple == prior.ripple;
    for (int i = 0; i < NODES; ++i) {
        edge->color[i] = sample(now,w,SPAN*i);
        edge->changed[i] = !same && (!old || edge->color[i] != sample(old,prior,SPAN*i));
    }
}

static inline uint16_t half(uint16_t a, uint16_t b)
{
    /* Average packed RGB565 without spilling a carry into the next channel. */
    return (a & b) + (((a ^ b) & 0xf7deU) >> 1);
}

static void scanline(uint16_t *row, unsigned left, unsigned y, unsigned width, void *ctx)
{
    const Strip *strip = ctx;
    const uint16_t *a = strip->top->color + left/SPAN;
    const uint16_t *b = strip->bottom->color + left/SPAN;
    uint16_t c = (y & 1) ? half(*a,*b) : *a;
    for (unsigned i = 0; i < width; i += SPAN) {
        ++a;
        ++b;
        uint16_t next = (y & 1) ? half(*a,*b) : *a;
        uint16_t mid = half(c,next);
        row[i] = c;
        row[i+1] = half(c,mid);
        row[i+2] = mid;
        row[i+3] = half(mid,next);
        c = next;
    }
    signature(row,left,y,width);
}

static bool dirty(Strip s, unsigned i)
{
    return s.top->changed[i] || s.top->changed[i+1] ||
           s.bottom->changed[i] || s.bottom->changed[i+1];
}

static bool paint(const IrisState *next, const IrisState *previous, uint32_t *pixels)
{
    static Edge edges[2];
    Strip strip = {edges, edges+1};
    Silk current = shape(next), prior = previous ? shape(previous) : current;
    const Silk *old = previous ? &prior : 0;
    unsigned margin = old && current.angle == old->angle ? LCD_HEIGHT/2 - FLOW_RADIUS : 0;
    if (margin && current.drift == prior.drift && current.breath == prior.breath) return true;
    evaluate(strip.top,&current,old,margin);
    for (unsigned y = margin; y < LCD_HEIGHT-margin; y += 2) {
        evaluate(strip.bottom,&current,old,y+2);
        unsigned i = 0;
        while (i < NODES-1) {
            if (!dirty(strip,i)) { ++i; continue; }
            unsigned begin = i++;
            /* Bridging a four-pixel gap is cheaper than another CASET/RASET and IRQ. */
            while (i < NODES-1) {
                if (dirty(strip,i)) ++i;
                else if (i+1 < NODES-1 && dirty(strip,i+1)) i += 2;
                else break;
            }
            unsigned width = SPAN*(i-begin);
            if (!LCD_Render(SPAN*begin,y,width,2,scanline,&strip)) return false;
            *pixels += 2*width;
        }
        strip = (Strip){strip.bottom, strip.top};
    }
    return true;
}

bool Iris_AtTarget(const IrisState *state, unsigned detent)
{
    return state->valid && state->position == (detent % IRIS_STEPS)*TICKS;
}

bool Iris_Draw(IrisState *state, unsigned detent, uint32_t frame)
{
    int target = (int)(detent % IRIS_STEPS)*TICKS;
    IrisState next = {
        .position = state->valid ? advance(state->position,target) : target,
        .frame = frame,
        .valid = true
    };
    if (!paint(&next,state->valid ? state : 0,&next.pixels)) {
        state->valid = false;
        return false;
    }
    *state = next;
    return true;
}

bool Iris_Redraw(const IrisState *state)
{
    uint32_t pixels = 0;
    return state->valid && paint(state,0,&pixels);
}
