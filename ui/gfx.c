// Display-only extensions. No peripheral access except existing boot LCD blits.
#include "ui/gfx.h"
#include "driver/st7565.h"
#include <string.h>

#if defined(ENABLE_BOOT_LOGO) || defined(ENABLE_BOOT_GRID)
#include "ui/helper.h"
#ifdef WDG_SIM
#include <assert.h>
#endif

// Coordinates are relative to the 128 x 56 main buffer, bit 0 at the top.
static void stroke(unsigned x, unsigned y, unsigned width)
{
    #ifdef WDG_SIM
    assert(y < 56 && x < 128 && width <= 128 - x);
#endif
    uint8_t *p = gFrameBuffer[y >> 3] + x;
    const unsigned mask = 1u << (y & 7);
    while (width--)
        *p++ |= mask;
}

static void mark(unsigned frame)
{
    (void)frame;
#if defined(ENABLE_BOOT_LOGO) && defined(ENABLE_BOOT_ANIM)
    uint8_t noise = 0xa7u ^ (frame * 29u);
    int slip = 0;
#endif
    for (unsigned r = 0; r < 24; ++r) {
        const unsigned edge = r < 12 ? r : 23 - r;
        const unsigned cut = edge < 6 ? 6 - edge : 0;
        unsigned x = 16 + (23 - r) / 4;
        const unsigned y = r + 7;
#if defined(ENABLE_BOOT_LOGO) && defined(ENABLE_BOOT_ANIM)
        // 8-bit Galois LFSR. One displacement per group of three raster lines.
        if (r % 3 == 0) {
            noise = (noise >> 1) ^ ((noise & 1) ? 0xb8 : 0);
            slip = frame < 6 && (noise & 1) ? (int)(noise >> 4) - 7 : 0;
        }
        x += slip;
#endif
#ifdef ENABLE_BOOT_GRID
        if (r >= 3 + frame * 3)
            break;
#endif
        // W: three stems and two chamfered feet.
        const unsigned foot = r > 19 ? r - 19 : 0;
        if (r < 18) {
            stroke(x, y, 6);
            stroke(x+24, y, 6);
            if (r >= 6)
                stroke(x+12, y, 6);
        } else {
            // Cut a V between the feet so the W reads even at 1x.
            const unsigned notch = foot >> 1;
            stroke(x+foot, y, 15-foot-notch);
            stroke(x+15+notch, y, 15-foot-notch);
        }
        // D and G: bevels are shared. The G crossbar opens to the right.
        if (edge < 5) {
            stroke(x+34, y, 26-cut);
            stroke(x+64+cut, y, 26-cut);
        } else {
            stroke(x+34, y, 6);
            stroke(x+54-cut, y, 6);
            stroke(x+64+cut, y, 6);
            if (r >= 11)
                stroke(x+(r < 16 ? 76 : 84), y, r < 16 ? 14 : 6);
        }
    }
}

#ifdef ENABLE_BOOT_LOGO
static void console(unsigned frame)
{
    // Segmented, clipped bezel. The top page is fixed throughout the animation.
    for (unsigned i = 0; i < 6; ++i) {
        stroke(2+i, 47+i, 1);
        stroke(125-i, 47+i, 1);
    }
    stroke(7, 52, 114);
    for (unsigned y = 0; y < 47; ++y) {
        const unsigned w = y == 19 ? 7 : (y % 5 == 4 ? 3 : 1);
        stroke(2, y, w);
        stroke(126-w, y, w);
    }
    // A decorative terminal prompt, not telemetry. Reveal one cell per step.
    UI_PrintStringSmallNormal("> LINK OK", 11, 0, 5);
    unsigned cursor = 12 + 7 * frame;
    memset(gFrameBuffer[5] + cursor, 0, 76 - cursor);
    stroke(cursor, 46, 5);
    for (unsigned i = 0; i < 9; ++i)
        memset(gFrameBuffer[5]+82+4*i, i < frame ? 0x7e : 0x40, 3);
    stroke(11, 35, 106);
    for (unsigned i = 0; i < 6; ++i)
        stroke(12+4*i, 34, 3);
}
#else
static void horizon(unsigned frame)
{
    // Vanishing point and nine receding rays with moving cross-lines.
    for (unsigned d = 0; d < 20; ++d) {
        unsigned y = 36+d;
        unsigned z = (d + (9-frame)) & 15;
        if (d == 0 || z == 4 || z == 11) {
            stroke(0, y, 128);
        } else {
            stroke(63, y, 2);
            for (unsigned ray = 1; ray <= 4; ++ray) {
                unsigned dx = (ray*(10+d)) >> 1;
                unsigned w = (ray+1) >> 1;
                stroke(64+dx, y, w);
                stroke(64-dx-w, y, w);
            }
        }
    }
    if (frame < 8)
        stroke(8, 10+frame*3, 112);
    // Negative image: white vector lettering and wireframe on a black field.
    for (unsigned y = 0; y < FRAME_LINES; ++y)
        for (unsigned i = 0; i < LCD_WIDTH; ++i)
            gFrameBuffer[y][i] ^= 0xff;
}
#endif

static void draw(unsigned frame)
{
    UI_DisplayClear();
    mark(frame);
#ifdef ENABLE_BOOT_LOGO
    console(frame);
#else
    horizon(frame);
#endif
}

#ifdef ENABLE_BOOT_ANIM
static uint8_t start, last;
#endif

void GFX_BootBegin(uint8_t remaining)
{
    for (unsigned i = 0; i < 64; ++i) {
#ifdef ENABLE_BOOT_LOGO
        unsigned bits = i < 2 ? 0 : i < 7 ? 128u >> (i-2) :
                        i < 43 ? 4 : i < 60 ? ((i & 3) < 2 ? 28 : 0) : 4;
#else
        unsigned bits = 0xffu ^ (i < 44 ? 0x20 : (1u << (2 + (i & 3))));
#endif
        gStatusLine[i] = gStatusLine[127-i] = bits;
    }
#ifdef ENABLE_BOOT_ANIM
    start = remaining >= 100 ? remaining : 0;
    last = 0;
    draw(start ? 0 : 9);
#else
    (void)remaining;
    draw(9);
#endif
}

#ifdef ENABLE_BOOT_ANIM
void GFX_BootTick(uint8_t remaining)
{
    if (!start || remaining > start - 10 * (last + 1))
        return;
    last = (start - remaining) / 10u;
    if (last >= 9) {
        last = 9;
        start = 0;
    }
    draw(last);
    ST7565_BlitFullScreen();
}
#endif
#endif

#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY) || defined(ENABLE_RSSI_HUD)
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY)
static uint32_t previous_freq;
static uint8_t previous_vfo;
#endif
#ifdef ENABLE_RSSI_PEAK
static uint8_t peak, hold;
#endif
#ifdef ENABLE_RSSI_HISTORY
static uint8_t history[24];
#endif

void GFX_MeterReset(void)
{
#ifdef ENABLE_RSSI_PEAK
    peak = hold = 0;
#endif
#ifdef ENABLE_RSSI_HISTORY
    memset(history, 0, sizeof(history));
#endif
}

// p spans x=62..127. No text pixels or other pages belong to this widget.
void GFX_Meter(uint8_t *p, uint8_t level, bool sample, uint32_t frequency, uint8_t vfo)
{
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY)
    if (previous_freq != frequency || previous_vfo != vfo) {
        GFX_MeterReset();
        previous_freq = frequency;
        previous_vfo = vfo;
    }
#else
    (void)frequency;
    (void)vfo;
    (void)sample;
#endif
    if (level > 13)
        level = 13;
#ifdef ENABLE_RSSI_HISTORY
    enum { STEP = 3 };
#else
    enum { STEP = 5 };
#endif
#ifdef ENABLE_RSSI_HUD
    // Slanted cells. Broken fill above S9, small indexing ticks on the baseline.
    for (unsigned i = 0; i < 13; ++i) {
        uint8_t *q = p + i*STEP;
        unsigned fill = i < level ? (i < 9 ? 0x7e : 0x66) : 0;
        q[0] = (fill & 0x78) | 0x40;
        q[STEP-2] = (fill & 0x1e) | (i == 8 ? 1 : 0);
#ifndef ENABLE_RSSI_HISTORY
        q[1] = q[2] = fill;
#endif
        q[STEP-1] = 0;
    }
#elif defined(ENABLE_RSSI_HISTORY)
    for (unsigned i = 0; i < 13; ++i) {
        uint8_t bar = 0;
        if (i < level)
            bar = i < 9 ? 0x7fu ^ (0x7fu >> (i+1)) : 0x55;
        p[3*i] = p[3*i+1] = bar;
        p[3*i+2] = 0;
    }
#endif
#ifdef ENABLE_RSSI_HISTORY
    p[39] = p[41] = 0;
    p[40] = 0x55;
    if (sample) {
        for (unsigned i = 1; i < sizeof(history); ++i)
            history[i-1] = history[i];
        // Bit 6 = baseline, bit 0 = full scale. 0 in RAM means no sample.
        history[23] = (uint8_t)(0x40u >> (level / 2));
    }
    unsigned prev = 0;
    for (unsigned i = 0; i < sizeof(history); ++i) {
        const unsigned dot = history[i];
        // Join steep transitions without thickening single-pixel diagonals.
        unsigned pixels = dot;
        if (prev && prev > dot)
            pixels = prev - dot;
        else if (prev && prev < dot)
            pixels = (dot - prev) << 1;
        p[42+i] = pixels;
        prev = dot;
    }
#endif
#ifdef ENABLE_RSSI_PEAK
    if (sample) {
        if (level >= peak) {
            peak = level;
            hold = 2;
        } else if (hold) {
            --hold;
        } else {
            --peak;
        }
    }
    if (peak > level) {
        p[(peak-1)*STEP+1] = 0x7f;
    }
#endif
}
#endif

#ifdef ENABLE_SCAN_PULSE
void GFX_Scan(uint8_t *slot)
{
    // The existing seven-column scan label occupies offsets 1..7.
    static uint8_t phase;
    slot[9] = (uint8_t)(3u << phase);
    phase = (phase + 2u) & 6u;
}
#endif

#ifdef ENABLE_USB_PULSE
#include "bitmaps.h"
void GFX_Usb(uint8_t *slot)
{
    // Pulse inside the original nine-column USB glyph. Battery bars stay intact.
    static uint8_t phase;
    memcpy(slot, BITMAP_USB_C, sizeof(BITMAP_USB_C));
    slot[3 + phase] |= 0x38;
    if (++phase == 4)
        phase = 0;
}
#endif

#ifdef ENABLE_RX_CORNERS
void GFX_Corners(unsigned line)
{
    // Keep the VFO arrow (0..7), RX label (15..27) and all numbers untouched.
    // Shorten the right arm beside a scan-list glyph, skip crowded corners.
    for (unsigned bottom = 0; bottom < 2; ++bottom) {
        uint8_t *p = gFrameBuffer[line + 2*bottom];
        const unsigned side = bottom ? 0xf0 : 0x0f;
        const unsigned arm = bottom ? 0x80 : 1;
        const unsigned left = bottom ? 0 : 9;
        if (!(p[left] | p[left+1] | p[left+2] | p[left+3] | p[left+4])) {
            p[left] = side;
            p[left+1] = p[left+2] = p[left+3] = arm;
        }
        if (!(p[127] | p[126])) {
            p[127] = side;
            for (unsigned i = 126; i > 121 && !p[i-1]; --i)
                p[i] = arm;
        }
    }
}
#endif

#ifdef ENABLE_RX_FLASH
void GFX_Edge(uint8_t *slot, bool rx)
{
    // One status redraw only. Keep the original icon legible in negative.
    static bool previous;
    if (previous != rx) {
        previous = rx;
        // Idle is blank. Use falling diagonal strokes instead of a solid block.
        const bool blank = !rx && !slot[1];
        for (unsigned i = 0; i < 8; ++i)
            slot[i] ^= blank ? 0x11u << (i & 3) : 0x7f;
    }
}
#endif
