// Display-only extensions. No peripheral access except existing boot LCD blits.
#include "ui/gfx.h"
#include "driver/st7565.h"
#include <string.h>

#if defined(ENABLE_HUD_MAIN) || defined(ENABLE_HUD_MENU) || defined(ENABLE_BOOT_LOGO) || defined(ENABLE_HUD_APRS)
// Five columns per cut. Only called for dedicated empty slots.
void GFX_Slashes(uint8_t *slot, unsigned count)
{
    for (unsigned i=0; i<count; ++i,slot+=5) {
        slot[0]=0x60; slot[1]=0x78; slot[2]=0x1e; slot[3]=0x07;
    }
}
#endif
#if defined(ENABLE_HUD_MAIN) || defined(ENABLE_HUD_APRS) || defined(ENABLE_BOOT_LOGO)
void GFX_Foot(void)
{
    uint8_t *p=gFrameBuffer[6];
    p[0]=p[127]=0x1f;
    p[1]=p[126]=0x20;
    p[2]=p[125]=0x40;
    p[3]|=0x80; p[124]=0x80;
}

void GFX_Frame(void)
{
    uint8_t *p=gFrameBuffer[0];
    p[0]=p[127]=0xf8;
    p[1]=p[126]=4;
    p[2]=p[125]=2;
    p[3]=p[124]=1;
    for (unsigned r=1;r<6;r++)
        gFrameBuffer[r][0]=gFrameBuffer[r][127]=0xff;
    GFX_Foot();
}
#endif
#if defined(ENABLE_HUD_MENU) || defined(ENABLE_HUD_APRS)
// 7 px of type, one dark scanline above and below, one column per gap.
void GFX_Select(unsigned row, unsigned width)
{
    uint8_t *p=gFrameBuffer[row];
    p[1]=0x63; p[2]=0x36; p[3]=0x1c;
    for (unsigned x=1;x<width;x++) {
        gFrameBuffer[row-1][x]|=0x80;
        p[x]^=0xff;
    }
}

void GFX_Pointer(uint8_t *slot)
{
    slot[0]=0x7f; slot[1]=0x3e; slot[2]=0x1c; slot[3]=8;
}
#endif

#ifdef ENABLE_BOOT_LOGO
#include "ui/helper.h"
#ifdef ENABLE_UART_STREAM
#include "app/stream.h"
#endif

#if defined(ENABLE_BOOT_CITY) && !defined(ENABLE_BOOT_PLAIN)
static void skyline(void)
{
    // Wireframe towers in front of a striped sun. One byte per tower:
    // bits 7..5 width (3 + 2n), bits 4..0 height - 2. The horizon is scanline 39.
    static const uint8_t city[]={0x2A,0x38,0x07,0x5D,0x2E,0x34,0x46,0x23,0x61,0x25,0x40,0x24,0x27,0x32,0x4C,0x3C,0x08,0x56,0x2B,0x3A};
    unsigned i=0,bx=0,w=0,h=0;
    for (unsigned x=0;x<128;x++) {
        if (x==0 || x>bx+w) {
            if (x) { bx+=w+1; i++; }
            w=3+(city[i]>>5)*2;
            h=2+(city[i]&31);
        }
        const int top=39-(int)h;
        for (int y=0;y<39;y++) {
            const int dx=(int)x-64,dy=y-27;
            const bool sun=dx*dx+dy*dy<=529;
            bool on;
            if (x<bx+w && (y>=top || (h>=24 && x==bx+w/2 && y>=top-5))) {
                const bool edge=y<=top || x==bx || x==bx+w-1;
                on=edge ? !sun : (((x-bx)&1)==0 && (y-top)%3==2 && ((x*5+y*3)&3)==0);
            } else
                on=sun && !(y>=24 && (y-24)%5<(y-19)/5);
            if (on) {
                uint8_t *p=y<8 ? gStatusLine : gFrameBuffer[y/8-1];
                p[x]|=1u<<(y&7);
            }
        }
    }
}
#endif

void GFX_BootBegin(uint8_t remaining)
{
    (void)remaining;
    UI_DisplayClear();
    memset(gStatusLine,0,128);
#ifdef ENABLE_BOOT_PLAIN
    const unsigned row=1;
    UI_PrintString("H4M",0,127,3,8);
    UI_PrintStringSmallNormal("by LOCOSP",0,128,6);
#elif defined(ENABLE_BOOT_CITY)
    skyline();
    const unsigned row=4;
    UI_PrintStringSmallNormal("by LOCOSP",0,128,6);
#else
    GFX_Frame();
    memset(gFrameBuffer[0]+5,1,118);
    GFX_Slashes(gFrameBuffer[1]+18,4);
    GFX_Slashes(gFrameBuffer[1]+90,4);
    memset(gFrameBuffer[6]+5,0x80,118);
    for (unsigned x=0;x<5;x++) {
        gFrameBuffer[0][4+x]=gFrameBuffer[0][123-x]=0x7e>>x;
        gFrameBuffer[6][4+x]=gFrameBuffer[6][123-x]=0x7e<<x;
    }
    const unsigned row=2;
    UI_PrintStringSmallNormal("UV-K5",0,128,1);
    const char *link="LINK --";
#ifdef ENABLE_UART_STREAM
    if (STREAM_Mask) link="LINK OK";
#endif
    UI_PrintStringSmallNormal(link,9,0,5);
#ifdef ENABLE_BOOT_ANIM
    GFX_Slashes(gFrameBuffer[5]+65,remaining>100?4:11);
#else
    GFX_Slashes(gFrameBuffer[5]+65,11);
#endif
#endif
    // Double the existing large font horizontally, in place from the right.
#ifdef ENABLE_BOOT_PLAIN
    UI_PrintString("WDGWars",0,0,row,8);
#else
    UI_PrintString("WDGWARS",0,0,row,8);
#endif
    for (unsigned j=row;j<=row+1;j++) {
        uint8_t *p=gFrameBuffer[j];
        for (int i=55;i>=0;i--)
            p[8+2*i]=p[9+2*i]=p[i];
        memset(p,0,8);
#if !defined(ENABLE_BOOT_CITY) && !defined(ENABLE_BOOT_PLAIN)
        p[0]=0xff;
#endif
    }
    for (unsigned x=0;x<128;x++) {
        gStatusLine[x]^=0xff;
        for (unsigned y=0;y<7;y++) gFrameBuffer[y][x]^=0xff;
    }
}

#ifdef ENABLE_BOOT_ANIM
void GFX_BootTick(uint8_t remaining)
{
    // The animation uses the existing boot clock only.
#ifndef ENABLE_BOOT_CITY
    if (remaining==100 || remaining==60) {
        uint8_t *p=gFrameBuffer[5]+(remaining==100?85:105);
        if (*p!=0xff) return; // the wait loop may repeat a single timer value
        unsigned n=remaining==100?4:3;
        memset(p,0,n*5);
        GFX_Slashes(p,n);
        for (unsigned x=0;x<n*5;x++) p[x]^=0xff;
        ST7565_BlitLine(5);
    }
#else
    (void)remaining;
#endif
}
#endif
#elif defined(ENABLE_BOOT_GRID)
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
    for (unsigned r = 0; r < 24; ++r) {
        const unsigned edge = r < 12 ? r : 23 - r;
        const unsigned cut = edge < 6 ? 6 - edge : 0;
        unsigned x = 16 + (23 - r) / 4;
        const unsigned y = r + 7;
        if (r >= 3 + frame * 3)
            break;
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
}

static void draw(unsigned frame)
{
    UI_DisplayClear();
    mark(frame);
    horizon(frame);
    for (unsigned y=0;y<FRAME_LINES;++y)
        for (unsigned i=0;i<LCD_WIDTH;++i)
            gFrameBuffer[y][i]^=0xff;
}

#ifdef ENABLE_BOOT_ANIM
static uint8_t start, last;
#endif

void GFX_BootBegin(uint8_t remaining)
{
    for (unsigned i=0;i<64;++i) {
        unsigned bits=0xffu ^ (i < 44 ? 0x20 : (1u << (2 + (i & 3))));
        gStatusLine[i]=gStatusLine[127-i]=bits;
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
    enum { interval=10, steps=9 };
    if (!start || remaining > start - interval*(last+1))
        return;
    last = (start - remaining) / interval;
    if (last >= steps) {
        last=steps;
        start=0;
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
#ifdef ENABLE_HUD_MAIN
static uint8_t history[22];
#else
static uint8_t history[24];
#endif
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

// HUD: x=74..125, other layouts: x=62..127.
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
#ifdef ENABLE_HUD_MAIN
#ifdef ENABLE_RSSI_HISTORY
    enum { STEP = 2 };
#else
    enum { STEP = 4 };
#endif
    (void)p;
#else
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
#endif
#ifdef ENABLE_RSSI_HISTORY
#ifndef ENABLE_HUD_MAIN
    p[39] = p[41] = 0;
    p[40] = 0x55;
#endif
    if (sample) {
        for (unsigned i = 1; i < sizeof(history); ++i)
            history[i-1] = history[i];
        // Bit 6 = baseline, bit 0 = full scale. 0 in RAM means no sample.
        history[sizeof(history)-1] = (uint8_t)(0x40u >> (level / 2));
    }
#ifdef ENABLE_HUD_MAIN
    p[27] = 0x55;
#endif
    {
        unsigned prev = 0;
        for (unsigned i = 0; i < sizeof(history); ++i) {
            const unsigned dot = history[i];
            // Join steep transitions without thickening single-pixel diagonals.
            unsigned pixels = dot;
            if (prev && prev > dot)
                pixels = prev - dot;
            else if (prev && prev < dot)
                pixels = (dot - prev) << 1;
#ifdef ENABLE_HUD_MAIN
            p[30+i] = pixels;
#else
            p[42+i] = pixels;
#endif
            prev = dot;
        }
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
