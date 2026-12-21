// Derived from K5-APRS (https://github.com/nsnw/uv-k5-aprs), Copyright 2026 Andy Smith (VE6LY),
// Apache License 2.0. Modified for WDGWARS RX mode, display, inbox and UART.
// Receive-only APRS decoder. The BK4819 FSK receiver is used as a raw Bell 202
// bit slicer (method from K5-APRS, https://github.com/nsnw/uv-k5-aprs, Apache-2.0);
// HDLC/AX.25 framing is done in software. 4B adds optional local packet TX.
#ifdef ENABLE_APRS_RX
#include <string.h>
#include <stddef.h>
#include "audio.h"
#include "driver/backlight.h"
#include "driver/eeprom.h"
#include "external/printf/printf.h"
#include "ui/menu.h"

#include "app/aprs.h"
#include "app/ax25.h"
#include "driver/bk4819.h"
#include "driver/uart.h"
#include "radio.h"
#include "misc.h"
#include "settings.h"
#include "functions.h"
#include "app/chFrScanner.h"
#include "app/scanner.h"
#include "app/dtmf.h"
#include "ui/inputbox.h"
#include "ui/ui.h"
#ifdef ENABLE_UART_STREAM
#include "app/stream.h"
#endif

#define IRQ_FSK_RX_SYNC       (1u << 1)
#define IRQ_FIFO_ALMOST_FULL  (1u << 12)
#define IRQ_FSK_RX_FINISHED   (1u << 13)
#define FIFO_WORDS_PER_IRQ    4

bool gAprsActive;
#ifdef ENABLE_APRS_DEBUG
bool gAprsIsolate;
#endif

static Ax25Rx sRx;
#ifdef ENABLE_APRS_TX
static volatile uint8_t recent;
static bool uiPacket;
#endif
#ifdef ENABLE_UART_STREAM
#define sLine STREAM_Block
#else
static char sLine[230];
#endif
static void record(const char *text);

static void Arm(void)
{
	BK4819_WriteRegister(BK4819_REG_59, 0x4068);   // clear RX FIFO
	BK4819_WriteRegister(BK4819_REG_59, 0x1068);   // FSK RX on, scrambler off, 4-byte sync
}

void APRS_ConfigureChip(void)
{
	// <15:13> TX mode 1, <12:10> RX mode 4, <9:8> RX gain 3, <7:6> preamble 3,
	// <3:1> RX bandwidth 1, <0> FSK enable
	BK4819_WriteRegister(BK4819_REG_58, 0x33C3);
	BK4819_WriteRegister(BK4819_REG_72, 0x3065);   // 1200 baud
	BK4819_WriteRegister(BK4819_REG_5A, 0xFEFE);   // sync = NRZI image of 0x7E flags
	BK4819_WriteRegister(BK4819_REG_5B, 0xFEFE);
	BK4819_WriteRegister(BK4819_REG_5C, 0xAA30);   // chip CRC off
	BK4819_WriteRegister(BK4819_REG_5D, 0xFF00);   // 256-byte packets
	Arm();
	AX25_Reset(&sRx);
}

static void OnFrame(const uint8_t *frame, uint16_t len)
{
	// The station list and inbox must not depend on the host line being free.
	static char text[221];
	uint16_t n = AX25_FormatTNC2(frame, len, text, 220);
#ifdef ENABLE_APRS_TX
    // RX forwarding remains unchanged. Only UI frames with PID F0 may solicit ACK.
    unsigned pos=7;
    while (pos<len && !(frame[pos-1]&1)) pos+=7;
    uiPacket=pos>=14 && pos+2<=len && frame[pos]==3 && frame[pos+1]==0xf0;
#endif
    record(text);
    BACKLIGHT_TurnOn();   // show that a packet arrived (honours the backlight time setting)
#ifdef ENABLE_UART_STREAM
	if (sLine[0]) return; // still draining a previous block: skip the host copy only
#endif
	memcpy(sLine, "K5,APRS,", 8);
	memcpy(sLine + 8, text, n);
	n += 8;
	sLine[n++] = '\n';
	sLine[n]=0;
#ifndef ENABLE_UART_STREAM
	UART_Send(sLine,n);
#endif
}

#ifdef ENABLE_APRS_DEBUG
// Raw modem trace for bench diagnosis: "K5,FSK,<S=sync F=finished !=dropped, 4 hex per FIFO word>".
static char dbg[190];
static uint8_t dbgLen;
static void dbgPut(char c) { if (dbgLen < sizeof(dbg) - 2) dbg[dbgLen++] = c; else dbg[dbgLen - 1] = '!'; }
static void dbgFlush(void)
{
	if (!dbgLen || sLine[0]) return;
	memcpy(sLine, "K5,FSK,", 7);
	memcpy(sLine + 7, dbg, dbgLen);
	sLine[7 + dbgLen] = '\n';
	sLine[8 + dbgLen] = 0;
	dbgLen = 0;
}
#endif

void APRS_OnInterrupt(uint16_t status)
{
	if (!gAprsActive)
		return;
#ifdef ENABLE_APRS_DEBUG
	if (status & IRQ_FSK_RX_SYNC) dbgPut('S');
	if (status & IRQ_FIFO_ALMOST_FULL) {
		for (unsigned i = 0; i < FIFO_WORDS_PER_IRQ; i++) {
			const uint16_t w = BK4819_ReadRegister(BK4819_REG_5F);
			static const char hex[] = "0123456789ABCDEF";
			for (int n = 12; n >= 0; n -= 4) dbgPut(hex[(w >> n) & 15]);
			for (unsigned b = 0; b < 16; b++)
				AX25_PushToneBit(&sRx, (w >> ((b < 8 ? 7 : 23) - b)) & 1, OnFrame);
		}
	}
	if (status & IRQ_FSK_RX_FINISHED) { dbgPut('F'); Arm(); }
	if (status & IRQ_FSK_RX_SYNC) AX25_Reset(&sRx);
	dbgFlush();
	return;
#endif
#ifdef ENABLE_APRS_TX
    if (status&(IRQ_FSK_RX_SYNC|IRQ_FIFO_ALMOST_FULL)) recent=35;
#endif
    if (status & IRQ_FSK_RX_SYNC)
		AX25_Reset(&sRx);
	if (status & IRQ_FIFO_ALMOST_FULL) {
		for (unsigned i = 0; i < FIFO_WORDS_PER_IRQ; i++) {
			// FIFO words carry tone bits low byte first, MSB first within each byte.
			const uint16_t w = BK4819_ReadRegister(BK4819_REG_5F);
			for (unsigned b = 0; b < 16; b++)
				AX25_PushToneBit(&sRx, (w >> ((b < 8 ? 7 : 23) - b)) & 1, OnFrame);
		}
	}
	if (status & IRQ_FSK_RX_FINISHED)
		Arm();
}

// The station list is independent of the variable-size TNC2 text cache.
AprsStation aprsStations[APRS_STATIONS];
char aprsMail[APRS_MAIL][78], aprsCall[10];
uint32_t aprsFrequency;
uint16_t aprsPackets, aprsMinute;
uint8_t aprsUnread, aprsCursor, aprsPage;
bool aprsInbox, aprsDetail;
static char reports[640];
static VFO_Info_t receiver;
static int8_t savedScan;

// Fixed 64-byte little-endian v1 image. Call and SSID share one EEPROM page.
enum { CONFIG_BASE=0x1d00, CONFIG_END=0x1d40, MAGIC=0x4457 };
typedef struct {
    uint16_t magic;
    uint8_t version, reserved;
    uint32_t frequency;
    char call[6];
    uint8_t ssid, pad;
    char symbol[2];
    uint16_t beaconSeconds;
    char status[24];
    union {
        char path[20]; // v1
        struct { char position[18]; uint8_t route, delay10; }; // v2
    };
} AprsConfig;
static AprsConfig cfg;
static bool fresh, writable;
_Static_assert(sizeof(AprsConfig)==64 && offsetof(AprsConfig,call)==8 &&
               offsetof(AprsConfig,position)==44 && offsetof(AprsConfig,delay10)==63 &&
               CONFIG_BASE+sizeof(AprsConfig)==CONFIG_END && CONFIG_END<=0x1d40,
               "APRS EEPROM layout");

static void identity(void);
static void saveConfig(void)
{
    // Only explicit menu confirmation reaches here. Write page 0 last.
    for (int off=fresh ? 56 : 8;off>=(fresh ? 0 : 8);off-=8)
        EEPROM_WriteAprsPage(CONFIG_BASE+off,(const uint8_t *)&cfg+off);
    fresh=false;
    identity();
}

static void startRx(void)
{
    RADIO_InitInfo(&receiver,FREQ_CHANNEL_FIRST+FREQUENCY_GetBand(aprsFrequency),aprsFrequency);
    receiver.Modulation=MODULATION_FM;
    receiver.CHANNEL_BANDWIDTH=BANDWIDTH_NARROW;
    gRxVfo=&receiver;
}

#ifdef ENABLE_APRS_TX
#include "app/aprs_tx.inc"
#endif
static void identity(void)
{
    unsigned n=0;
    while (n<6 && cfg.call[n] && cfg.call[n]!=' ') {
        char c=cfg.call[n];
        if (!((c>='A' && c<='Z') || (c>='0' && c<='9'))) { n=0; break; }
        aprsCall[n++]=c;
    }
#ifdef ENABLE_APRS_TX
    for (unsigned j=n;j<6;j++)
        if (cfg.call[j] && cfg.call[j]!=' ') n=0;
#endif
    aprsCall[n]=0;
    if (n && cfg.ssid && cfg.ssid<=15) sprintf(aprsCall+n,"-%u",cfg.ssid);
}

void APRS_Init(void)
{
    EEPROM_ReadBuffer(CONFIG_BASE,&cfg,sizeof(cfg));
    fresh=(cfg.magic!=MAGIC || (cfg.version!=1 && cfg.version!=2));
    writable=true;
    if (fresh) {
        for (unsigned i=0;i<sizeof(cfg);i++)
            if (((uint8_t *)&cfg)[i]!=0xff) writable=false;
        memset(&cfg,0,sizeof(cfg));
        cfg.magic=MAGIC;
        cfg.version=1;
        cfg.frequency=14480000;
        memcpy(cfg.symbol,"/>",2);
        memcpy(cfg.path,"WIDE1-1",7);
    }
    aprsFrequency=14480000;
    if (!RX_freq_check(cfg.frequency) &&
        (gSetting_350EN || FREQUENCY_GetBand(cfg.frequency)!=BAND5_350MHz))
        aprsFrequency=cfg.frequency;
#ifdef ENABLE_APRS_TX
    if (cfg.version==1) {
        uint8_t r=!memcmp(cfg.path,"WIDE1-1,WIDE2-1",16)?2:
                  !memcmp(cfg.path,"WIDE1-1",8)?1:0;
        memset(cfg.position,0,18);
        cfg.route=r;
        cfg.delay10=30;
        cfg.version=2;
        fresh=true; // migrate only at an explicit save
    }
    if (cfg.route>2) cfg.route=0;
    if (cfg.delay10<10 || cfg.delay10>100 || cfg.delay10%10) cfg.delay10=30;
    if (cfg.ssid>15) cfg.call[0]=0;
    if (!periodAllowed(cfg.beaconSeconds)) cfg.beaconSeconds=0;
#endif
    if (cfg.ssid>15) cfg.ssid=0;
    identity();
}

// Reuse the stock channel-name edit scratch space. No MENU_AcceptSetting,
// gRequestSaveSettings or VFO reconfiguration is involved in this editor.
void APRS_Edit(KEY_Code_t key)
{
    static const char alphabet[]="_ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    if (!gIsInSubMenu) {
        if (!writable) { gBeepToPlay=BEEP_500HZ_60MS_DOUBLE_BEEP_OPTIONAL; return; }
        gIsInSubMenu=true;
        gInputBoxIndex=0;
        edit_index=0;
        for (unsigned j=0;j<6;j++)
            edit[j]=cfg.call[j] && strchr(alphabet,cfg.call[j]) ? cfg.call[j] : '_';
        edit[6]=0;
        gSubMenuSelection=cfg.ssid;
    } else if (key==KEY_EXIT) {
        gIsInSubMenu=false;
    } else if (key==KEY_MENU) {
        if (edit_index<7) ++edit_index;
        else {
            unsigned n=0;
            for (unsigned j=0;j<6;j++) if (edit[j]!='_') edit[n++]=edit[j];
            if (!n) { edit_index=0; return; }
            memset(cfg.call,0,6);
            memcpy(cfg.call,edit,n);
            cfg.ssid=gSubMenuSelection;
            saveConfig();
            gIsInSubMenu=false;
        }
    } else if (key==KEY_STAR) edit_index=6;
    else if (key==KEY_UP || key==KEY_DOWN) {
        int d=key==KEY_UP ? 1 : -1;
        if (edit_index<6) {
            char *c=edit+edit_index;
            int k=strchr(alphabet,*c)-alphabet;
            *c=alphabet[NUMBER_AddWithWraparound(k,d,0,sizeof(alphabet)-2)];
        } else if (edit_index==6) gSubMenuSelection=(gSubMenuSelection+d)&15;
    } else if (key<=KEY_9 && edit_index<6) edit[edit_index++]='0'+key;
    if (!gIsInSubMenu) edit_index=-1;
    gRequestDisplayScreen=DISPLAY_MENU;
}


static unsigned offset(unsigned n)
{
    unsigned k=0;
    for (unsigned i=0;i<n;++i) k+=aprsStations[i].bytes;
    return k;
}

const char *APRS_Text(void)
{
    if (aprsInbox) return aprsMail[aprsCursor];
    return aprsStations[aprsCursor].bytes ? reports+offset(aprsCursor) : "TEXT EXPIRED";
}

static void record(const char *text)
{
    const char *gt=strchr(text,'>');
    if (!gt || gt==text || gt-text>9) return;
    const char *body=strchr(gt,':');
    if (!body) return;
    ++aprsPackets;
    unsigned width=gt-text;
    unsigned i=0;
    while (i<APRS_STATIONS-1 &&
           (memcmp(aprsStations[i].call,text,width) || aprsStations[i].call[width])) ++i;
    if (!aprsInbox && aprsCursor<=i) {
        if (aprsCursor==i) aprsCursor=aprsPage=0;
        else if (aprsDetail || aprsCursor) ++aprsCursor;
    }
    unsigned at=offset(i), end=offset(i+1);
    memmove(reports+at,reports+end,offset(APRS_STATIONS)-end);
    memmove(aprsStations+1,aprsStations,i*sizeof(*aprsStations));
    AprsStation *s=aprsStations;
    memcpy(s->call,text,width);
    s->call[width]=0;
    s->minute=aprsMinute;
    s->digi=memchr(gt,'*',body-gt)!=NULL;
    s->bytes=strlen(text)+1;   // AX25_FormatTNC2 caps this at 220
    unsigned total=offset(APRS_STATIONS);
    for (unsigned j=APRS_STATIONS;total>sizeof(reports);) {
        total-=s[--j].bytes;
        s[j].bytes=0;
    }
    memmove(reports+s->bytes,reports,total-s->bytes);
    memcpy(reports,text,s->bytes);
    gUpdateDisplay=true;
    // TNC2 separator followed by :ADDRESSEE:message. Exact SSID, space padded.
    ++body;
    if (!aprsCall[0] || body[0]!=':' || strlen(body)<11 || body[10]!=':') return;
    unsigned len=strlen(aprsCall);
    if (memcmp(body+1,aprsCall,len)) return;
    while (len<9) if (body[1+len++]!=' ') return;
    body+=11;
#ifdef ENABLE_APRS_TX
    if (uiPacket && incoming(s->call,body)) return;
#endif
    memmove(aprsMail+1,aprsMail,sizeof(aprsMail)-sizeof(aprsMail[0]));
    char *m=aprsMail[0];
    memcpy(m,text,width);
    m[width++]='>';
    for (unsigned j=0;j<67 && body[j] && body[j]!='{';++j) m[width++]=body[j];
    m[width]=0;
    aprsUnread=((aprsUnread<<1)|1)&15;
    if (aprsInbox && (aprsDetail || aprsCursor)) {
        if (aprsCursor<APRS_MAIL-1) ++aprsCursor;
        else aprsDetail=false;
    }
    gUpdateStatus=true;
}

void APRS_HalfSecond(void)
{
#ifdef ENABLE_APRS_TX
    if (gAprsActive && local) { service(); gUpdateDisplay=true; }
#endif
    static uint8_t ticks;
    if (++ticks==120) { ticks=0; ++aprsMinute; }
    if (gAprsActive && !aprsDetail) gUpdateDisplay=true;
#ifdef ENABLE_APRS_DEBUG
    if (gAprsActive) dbgFlush();
#endif
}

void APRS_Key(KEY_Code_t key)
{
#ifdef ENABLE_APRS_TX
    if (local && txKey(key)) { gUpdateDisplay=true; return; }
#endif
    if (key==KEY_EXIT) {
        if (aprsDetail) aprsDetail=false;
        else if (aprsInbox) aprsInbox=false;
        else { APRS_Enable(false); return; }
        if (!aprsInbox && !aprsStations[aprsCursor].call[0]) aprsCursor=0;
    } else if (key==KEY_STAR) {
        aprsInbox=!aprsInbox;
        aprsDetail=false;
        aprsCursor=0;
    } else if (key==KEY_MENU) {
        if (aprsInbox ? !aprsMail[aprsCursor][0] : !aprsStations[aprsCursor].call[0]) return;
        aprsDetail=!aprsDetail;
        aprsPage=0;
        if (aprsInbox) aprsUnread&=~(1u<<aprsCursor);
    } else if (key==KEY_UP || key==KEY_DOWN) {
        int delta=key==KEY_UP ? -1 : 1;
        if (aprsDetail) {
            unsigned next=aprsPage+delta;
            if (next<3 && next*APRS_PAGE<strlen(APRS_Text())) aprsPage=next;
        } else {
            unsigned next=aprsCursor+delta;
            if (aprsInbox ? next<APRS_MAIL && aprsMail[next][0] :
                            next<APRS_STATIONS && aprsStations[next].call[0])
                aprsCursor=next;
        }
    }
    gUpdateStatus=true; gUpdateDisplay=true;
}

bool APRS_Enable(bool on)
{
    if (on==gAprsActive) return true;
    if (on) {
        if (gReducedService || gScreenToDisplay!=DISPLAY_MAIN ||
            gCurrentFunction==FUNCTION_TRANSMIT || gPttIsPressed || gCssBackgroundScan ||
            gInputBoxIndex || gMonitor || gEeprom.KEY_LOCK || SerialConfigInProgress() ||
            gDTMF_InputMode || SCANNER_IsScanning() || gRequestSaveChannel || gRequestSaveVFO)
            return false;
        // Pause the channel scan without CHFRSCANNER_Stop (which can save).
        savedScan=gScanStateDir;
        gScanStateDir=SCAN_OFF;
        startRx();
        aprsCursor=aprsPage=0; aprsDetail=aprsInbox=false;
        gWasFKeyPressed=false;
    } else {
        BK4819_WriteRegister(BK4819_REG_58,0);
        gScanStateDir=savedScan;
#ifdef ENABLE_UART_STREAM
        gRxVfo=STREAM_View(gEeprom.RX_VFO);
#else
        gRxVfo=&gEeprom.VfoInfo[gEeprom.RX_VFO];
#endif
    }
#ifdef ENABLE_APRS_TX
    txReset();
#endif
    gAprsActive=on;
    gSchedulePowerSave=false;
    gBatterySaveCountdown_10ms=battery_save_count_10ms;
    if (!gReducedService) RADIO_SetupRegisters(true);   // never wake the receiver on a flat battery
    gUpdateDisplay=true; gUpdateStatus=true;
    return true;
}
#endif
