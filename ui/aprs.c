// WDGWARS, APRS page for the ST7565. 18 small glyphs per row.
#ifdef ENABLE_APRS_RX
#include <string.h>
#include "app/aprs.h"
#include "driver/st7565.h"
#include "driver/bk4819.h"
#include "external/printf/printf.h"
#include "misc.h"
#include "radio.h"
#include "ui/main.h"
#include "ui/helper.h"

#ifdef ENABLE_HUD_APRS
#include "ui/gfx.h"
#include "ui/battery.h"
#include "helper/battery.h"

// Native type for key legends. The star is the physical MAIL/LIST shortcut.
static void hints(const char *text)
{
    UI_PrintStringSmallNormal(text,0,0,6);
    if (text[0]=='*' && text[2]!='D') {
#ifndef ENABLE_APRS_POINTER
        static const uint8_t mail[7]={0x7e,0x42,0x46,0x4a,0x46,0x42,0x7e};
        memcpy(gFrameBuffer[6]+8,gFrameBuffer[6]+1,6);
        memcpy(gFrameBuffer[6],mail,7);
#endif
        GFX_Slashes(gFrameBuffer[6]+43,3);
        GFX_Slashes(gFrameBuffer[6]+92,1);
    }
}
#else
static void invert(uint8_t *p)
{
    for (unsigned x=0;x<128;++x)
        p[x]^=(x==0 || x==127) ? 0x3c : 0x7f;
}
#endif

void UI_AprsStatus(void)
{
    char b[20];
    unsigned unread=0;
    for (unsigned i=aprsUnread;i;i>>=1) unread+=i&1;
#ifdef ENABLE_HUD_APRS
    // Last 17 columns also belong to the low-battery partial LCD refresh.
    bool ghz=aprsFrequency>=100000000u;
    UI_PrintStringSmallBufferNormal(ghz?"AP":"APRS",gStatusLine);
    sprintf(b,"%3u.%05u",(unsigned)(aprsFrequency/100000),(unsigned)(aprsFrequency%100000));
    UI_PrintStringSmallBufferNormal(b,gStatusLine+(ghz?22:30));
    b[0]='+'; b[1]='0'+unread; b[2]=0;
    UI_PrintStringSmallBufferNormal(b,gStatusLine+96);
    UI_DrawBattery(gStatusLine+111,gBatteryDisplayLevel,gLowBatteryBlink);
#else
    sprintf(b,"APRS %3u.%05u +%u",(unsigned)(aprsFrequency/100000),
            (unsigned)(aprsFrequency%100000),unread);
    UI_PrintStringSmallBufferNormal(b,gStatusLine);
    invert(gStatusLine);
#endif
    ST7565_BlitStatusLine();
}

#ifdef ENABLE_APRS_ACTIVITY
// Eight one-minute bins, rightmost is current. No independent timer or RX hook.
// Long gaps in display updates have unknown arrival times: do not backfill.
static uint32_t Activity(void)
{
    static uint32_t bins;
    static uint16_t minute, packets;
    unsigned gap=(uint16_t)(aprsMinute-minute);
    unsigned delta=(uint16_t)(aprsPackets-packets);
    minute=aprsMinute;
    packets=aprsPackets;
    bins=gap>=8 ? 0 : bins<<(gap*4);
    if (gap<=1) {
        unsigned n=(bins&15)+delta;
        bins=(bins&~15u) | (n>7 ? 7 : n);
    }
    return bins;
}
#endif

void UI_Aprs(void)
{
#ifdef ENABLE_APRS_ACTIVITY
    uint32_t activity=Activity();
#endif
    char b[22];
    const char *footer="* MAIL   MENU OPEN";
#ifdef ENABLE_APRS_TX
    if (panel.page==TX_MENU) {
        unsigned start=panel.item>4?panel.item-4:0;
        for (unsigned i=0;i<5;i++) {
            sprintf(b,"%u  %s",start+i+1,aprsLabels[start+i]);
#ifdef ENABLE_HUD_APRS
            UI_PrintStringSmallNormal(b,5,0,i);
            if (start+i==panel.item) GFX_Pointer(gFrameBuffer[i]);
#else
            UI_PrintStringSmallNormal(b,2,0,i);
            if (start+i==panel.item) invert(gFrameBuffer[i]);
#endif
        }
        sprintf(b,"%.18s",panel.field);
        UI_PrintStringSmallNormal(b,2,0,5);
        footer="MENU EDIT  EXIT RX";
    } else if (panel.page==TX_BEACON) {
        UI_PrintString("BEACON?",0,128,1,8);
#ifdef ENABLE_HUD_APRS
        UI_PrintStringSmallNormal(aprsCall,0,128,4);
        GFX_Slashes(gFrameBuffer[4]+3,4);
        GFX_Slashes(gFrameBuffer[4]+105,4);
#else
        UI_PrintStringSmallNormal(aprsCall,2,0,4);
#endif
        footer="MENU SEND  EXIT NO";
    } else if (panel.page) {
        const char *title=panel.page==TX_EDIT ? aprsLabels[panel.item] :
            panel.page==TX_TO ? "TO / CALL-SSID" :
            panel.page==TX_BODY ? "MESSAGE" : "SEND?";
        sprintf(b,"%-14s%3u",title,(unsigned)strlen(panel.field));
        UI_PrintStringSmallNormal(b,2,0,0);
#ifndef ENABLE_HUD_APRS
        invert(gFrameBuffer[0]);
#endif
        if (panel.page==TX_EDIT)
            UI_PrintStringSmallNormal("EDIT    MENU SAVE",2,0,1);
        else if (panel.page!=TX_TO) UI_PrintStringSmallNormal(panel.to,2,0,1);
        for (unsigned i=0;i<4 && 18*i<strlen(panel.field);i++) {
            sprintf(b,"%.18s",panel.field+i*18);
            UI_PrintStringSmallNormal(b,2,0,i+2);
        }
        footer=panel.page==TX_CONFIRM ? "MENU SEND  EXIT NO" : "* DEL  # CLR  MENU";
        if (panel.page==TX_EDIT && (panel.item==APSET_PATH || panel.item==APSET_PERIOD || panel.item==APSET_DELAY))
            footer="UP/DN   EXIT BACK";
#ifdef ENABLE_HUD_APRS
        // End of input, never a blinking multi-tap indicator.
        if (panel.page==TX_BODY || panel.page==TX_TO) {
            unsigned n=strlen(panel.field);
            if (n<(panel.page==TX_TO?9:67))
                memset(gFrameBuffer[2+n/18]+3+7*(n%18),0x60,5);
        }
#endif
        if (panel.notice) footer=panel.notice;
    } else
#endif
    if (aprsDetail) {
        const char *p=APRS_Text();
        if (aprsPage*APRS_PAGE>=strlen(p)) aprsPage=0;
        sprintf(b,"%s  %u/%u",aprsInbox ? "MESSAGE" : "TNC2",
                aprsPage+1u,(unsigned)(strlen(p)+APRS_PAGE-1)/APRS_PAGE);
        UI_PrintStringSmallNormal(b,2,0,0);
        p+=aprsPage*APRS_PAGE;
        for (unsigned y=1;y<=5 && *p;y++) {
            sprintf(b,"%.18s",p);
            UI_PrintStringSmallNormal(b,0,0,y);
            p+=strlen(b);
        }
        footer="UP/DN   EXIT BACK";
    } else {
#ifdef ENABLE_UART_STREAM
        int dbm=UI_RssiDBm();
#else
        int dbm=BK4819_GetRSSI_dBm()+dBmCorrTable[gRxVfo->Band];
#endif
#ifdef ENABLE_APRS_ACTIVITY
        if (!aprsInbox) {
            sprintf(b,"%4ddBm#%05u",dbm,aprsPackets);
            for (int x=125;x>=104;x-=3,activity>>=4) {
                unsigned bar=0x7f ^ (0x7f >> (activity&7));
                gFrameBuffer[0][x]=gFrameBuffer[0][x+1]=bar;
            }
        } else
#endif
#ifdef ENABLE_HUD_APRS
            sprintf(b,"%s%4d #%05u",aprsInbox?"MAIL ":"RX dBm",dbm,aprsPackets);
#else
            sprintf(b,"%s %4d #%05u",aprsInbox?"MAIL":"RX dBm",dbm,aprsPackets);
#endif
#ifdef ENABLE_HUD_APRS
        static const uint8_t antenna[8]={0x0e,0x51,0x26,0x1c,0x1c,0x26,0x51,0x0e};
        memcpy(gFrameBuffer[0],antenna,8);
        UI_PrintStringSmallNormal(b,8,0,0);
#else
        UI_PrintStringSmallNormal(b,0,0,0);
#endif
#ifdef ENABLE_HUD_APRS
        for (unsigned r=1;r<6;r++) gFrameBuffer[r][0]=gFrameBuffer[r][127]=0xff;
#endif
        if (aprsInbox) footer="* LIST   MENU OPEN";
        if (aprsInbox ? !aprsMail[0][0] : !aprsStations[0].call[0]) {
            UI_PrintString(aprsInbox?"NO MAIL":"LISTENING",0,128,2,8);
#ifdef ENABLE_HUD_APRS
            GFX_Slashes(gFrameBuffer[4]+54,4);
#else
            for (unsigned x=12;x<118;x+=4) gFrameBuffer[4][x]=x&4?0x08:0x1c;
#endif
        } else {
            for (unsigned row=1;row<=5;row++) {
                unsigned i=row-1+(aprsCursor>=5);
                if (aprsInbox) {
                    if (i>=APRS_MAIL || !aprsMail[i][0]) break;
                    sprintf(b,"%c%.16s",aprsUnread&(1u<<i) ? '*' : ' ',aprsMail[i]);
                } else {
                    AprsStation *s=&aprsStations[i];
                    if (!s->call[0]) break;
                    unsigned age=(uint16_t)(aprsMinute-s->minute);
#ifdef ENABLE_HUD_APRS
                    sprintf(b,"%-9s%c%3um  >",s->call,s->digi?'*':' ',age>999?999:age);
#else
                    sprintf(b,"%-9s %3um %c",s->call,age>999?999:age,s->digi?'*':'>');
#endif
                }
#ifdef ENABLE_HUD_APRS
                UI_PrintStringSmallNormal(b,5,0,row);
                if (i==aprsCursor) {
#ifdef ENABLE_APRS_POINTER
                    GFX_Pointer(gFrameBuffer[row]+1);
#else
                    GFX_Select(row,126);
#endif
                }
#else
                UI_PrintStringSmallNormal(b,4,0,row);
                if (i==aprsCursor) invert(gFrameBuffer[row]);
#endif
            }
        }
    }
#ifdef ENABLE_APRS_TX
    if (!panel.page && panel.notice) footer=panel.notice;
#endif
#ifdef ENABLE_HUD_APRS
#ifdef ENABLE_APRS_TX
    if (footer==panel.notice) {
        GFX_Pointer(gFrameBuffer[6]);
        UI_PrintStringSmallNormal(footer,5,128,6);
    } else
#endif
        hints(footer);
#else
    UI_PrintStringSmallNormal(footer,0,0,6);
    for (unsigned x=0;x<128;x+=3) gFrameBuffer[6][x]|=0x80;
#endif
    ST7565_BlitFullScreen();
}
#endif
