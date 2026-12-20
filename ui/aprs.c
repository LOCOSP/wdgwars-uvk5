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

static void invert(uint8_t *p)
{
    for (unsigned x=0;x<128;++x)
        p[x]^=(x==0 || x==127) ? 0x3c : 0x7f;
}

void UI_AprsStatus(void)
{
    char b[20];
    unsigned unread=0;
    for (unsigned i=aprsUnread;i;i>>=1) unread+=i&1;
    sprintf(b,"APRS %3u.%05u +%u",(unsigned)(aprsFrequency/100000),
            (unsigned)(aprsFrequency%100000),unread);
    UI_PrintStringSmallBufferNormal(b,gStatusLine);
    invert(gStatusLine);
    ST7565_BlitStatusLine();
}

void UI_Aprs(void)
{
    char b[22];
    const char *footer="* MAIL   MENU OPEN";
#ifdef ENABLE_APRS_TX
    if (panel.page==TX_MENU) {
        unsigned start=panel.item>4?panel.item-4:0;
        for (unsigned i=0;i<5;i++) {
            sprintf(b,"%u  %s",start+i+1,aprsLabels[start+i]);
            UI_PrintStringSmallNormal(b,2,0,i);
            if (start+i==panel.item) invert(gFrameBuffer[i]);
        }
        sprintf(b,"%.18s",panel.field);
        UI_PrintStringSmallNormal(b,2,0,5);
        footer="MENU EDIT  EXIT RX";
    } else if (panel.page==TX_BEACON) {
        UI_PrintString("BEACON?",0,128,1,8);
        UI_PrintStringSmallNormal(aprsCall,2,0,4);
        footer="MENU SEND  EXIT NO";
    } else if (panel.page) {
        const char *title=panel.page==TX_EDIT ? aprsLabels[panel.item] :
            panel.page==TX_TO ? "TO / CALL-SSID" :
            panel.page==TX_BODY ? "MESSAGE" : "SEND?";
        sprintf(b,"%-14s%3u",title,(unsigned)strlen(panel.field));
        UI_PrintStringSmallNormal(b,2,0,0);
        invert(gFrameBuffer[0]);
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
        sprintf(b,"%s %4d #%05u",aprsInbox?"MAIL":"RX dBm",dbm,aprsPackets);
        UI_PrintStringSmallNormal(b,0,0,0);
        if (aprsInbox) footer="* LIST   MENU OPEN";
        if (aprsInbox ? !aprsMail[0][0] : !aprsStations[0].call[0]) {
            UI_PrintString(aprsInbox?"NO MAIL":"LISTENING",0,128,2,8);
            for (unsigned x=12;x<118;x+=4) gFrameBuffer[4][x]=x&4?0x08:0x1c;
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
                    sprintf(b,"%-9s %3um %c",s->call,age>999?999:age,s->digi?'*':'>');
                }
                UI_PrintStringSmallNormal(b,4,0,row);
                if (i==aprsCursor) invert(gFrameBuffer[row]);
            }
        }
    }
#ifdef ENABLE_APRS_TX
    if (!panel.page && panel.notice) footer=panel.notice;
#endif
    UI_PrintStringSmallNormal(footer,0,0,6);
    for (unsigned x=0;x<128;x+=3) gFrameBuffer[6][x]|=0x80;
    ST7565_BlitFullScreen();
}
#endif
