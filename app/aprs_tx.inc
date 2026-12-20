// Adapted from K5-APRS tx.c (https://github.com/nsnw/uv-k5-aprs), Copyright 2026 Andy Smith (VE6LY).
// Apache-2.0. WDGWARS changes: local-only session, independent SysTick cutoff,
// stock VFO calibration, one guard for every packet. Included only by aprs.c.
#include "ARMCM0.h"
#include "bsp/dp32g030/syscon.h"
#include "driver/system.h"
#include "helper/battery.h"
#include "app/packet.h"

static volatile uint16_t carrier, gap;
static uint32_t previous, ticks, elapsed;
static bool local;
AprsPanel panel;
static volatile uint8_t tap;
static uint8_t tries, retry, seq, lastKey;
static char outgoing[68], number[3];
typedef struct { char call[10], id[6]; } Receipt;
static Receipt seen[8];
static uint8_t cursor, pending;
static uint8_t frame[116]; // 30 header + 11 envelope + 67 body + 3 ID + 2 FCS
static uint16_t untilBeacon;
static bool manual;
// Automatic packets (ACK, periodic beacon) stay off until the operator has
// deliberately sent something in this session.
static bool armed;
static const uint8_t minutes[]={0,1,2,5,10,30};
static bool periodAllowed(unsigned seconds)
{
    for (unsigned i=0;i<sizeof minutes;i++) if (seconds==60u*minutes[i]) return true;
    return false;
}

static void resetBeacon(void)
{
    manual=false;
    // A pending half-second slice may run immediately after a blocking TX.
    // Allow two extra slices so it cannot shorten the requested period.
    untilBeacon=2*cfg.beaconSeconds+2;
}
static void cut(void)
{
    BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,false);
    BK4819_WriteRegister(BK4819_REG_36,0);
    BK4819_WriteRegister(BK4819_REG_30,0);
}

// A stalled HDLC producer cannot extend the carrier. No normal PTT state here.
void APRS_TxTick(void)
{
    if (gap) --gap;
    if (tap) --tap;
    if (recent) --recent;
    if (carrier && !--carrier) cut();
}

static bool bitTime(bool mark)
{
    if (!carrier) return false;
    // Do not charge CRC computation to the first preamble symbol.
    if (previous==UINT32_MAX) previous=SysTick->VAL;
    BK4819_WriteRegister(BK4819_REG_71,mark?12389:22714);
    do {
        uint32_t now=SysTick->VAL;
        elapsed+=previous-now+(now>previous ? SysTick->LOAD+1 : 0);
        previous=now;
        if (!carrier) return false;
    } while (elapsed<ticks);
    elapsed-=ticks;
    return elapsed<ticks;
}

static bool validCall(const char *s)
{
    unsigned n=0, digit=0, first=0;
    while (s[n] && s[n]!='-') {
        char c=s[n++];
        if (c>='0' && c<='9') digit=n;
        else if (c>='A' && c<='Z') { if (!first) first=n; }
        else return false;
    }
    if (!first || first>=digit || digit==n || n>6) return false;
    if (!s[n]) return true;
    s+=n+1;
    return (s[0]>='1' && s[0]<='9') &&
        (!s[1] || (s[0]=='1' && s[1]>='0' && s[1]<='5' && !s[2]));
}

enum { DROP, LATER, SENT };
static int refuse(const char *reason)
{
    panel.notice=reason;
    return DROP;
}

// Sole entry to key-up. No caller supplies an RF frequency or power.
static int transmit(unsigned len)
{
    uint32_t f=cfg.frequency;
    if (!local || !gAprsActive || gRxVfo!=&receiver || gReducedService ||
        SerialConfigInProgress() || gPttIsPressed || gCurrentFunction!=FUNCTION_FOREGROUND ||
        !GPIO_CheckBit(&GPIOC->DATA,GPIOC_PIN_PTT)) return refuse("RX ONLY");
    if (!validCall(aprsCall) || !memcmp(cfg.call,"N0CALL",6) || cfg.ssid>15) return refuse("NO CALL");
    if (f<14401250 || f>14598750 || f!=aprsFrequency || receiver.pRX->Frequency!=f ||
        receiver.pTX->Frequency!=f || TX_freq_check(f) || receiver.OUTPUT_POWER!=OUTPUT_POWER_LOW ||
        !receiver.TXP_CalculatedSetting || receiver.TXP_CalculatedSetting==255 ||
        len<16 || len>sizeof(frame)-2 || cfg.delay10<10 || cfg.delay10>100)
        return refuse("TX LOCK");
    if (__get_PRIMASK() || (SysTick->CTRL&7)!=7 || SysTick->LOAD!=479999)
        return refuse("CLOCK LOCK");
    if (gLowBattery || gBatteryDisplayLevel<2 || gBatteryDisplayLevel>6) return refuse("BATTERY");
    if (gap) return LATER;
#ifdef ENABLE_UART_STREAM
    if (sLine[0]) return LATER;
#endif
    if (recent || g_SquelchLost || BK4819_GetRSSI()>=receiver.SquelchOpenRSSIThresh) {
        if (gTxVfo->BUSY_CHANNEL_LOCK || receiver.BUSY_CHANNEL_LOCK) return refuse("BUSY LOCK");
        static uint8_t rnd;
        rnd=(uint8_t)(rnd*109+89+SysTick->VAL);
        gap=100+rnd;
        return LATER;
    }
    const uint32_t delta=SYSCON_RC_FREQ_DELTA;
    uint32_t trim=(delta & SYSCON_RC_FREQ_DELTA_RCHF_DELTA_MASK)>>SYSCON_RC_FREQ_DELTA_RCHF_DELTA_SHIFT;
    ticks=(48000000u+((delta&SYSCON_RC_FREQ_DELTA_RCHF_SIG_MASK)?trim:-trim)+600)/1200;
    AUDIO_AudioPathOff();
    BK4819_WriteRegister(BK4819_REG_3F,0);
    BK4819_WriteRegister(BK4819_REG_58,0);
    BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,false);
    BK4819_SetFilterBandwidth(BK4819_FILTER_BW_WIDE,false);
    BK4819_SetFrequency(f);
    BK4819_SetCompander(0);
    BK4819_ExitBypass();
    BK4819_EnterTxMute();
    BK4819_ExitSubAu();
    BK4819_WriteRegister(BK4819_REG_37,0x1d0f);
    BK4819_WriteRegister(BK4819_REG_52,0x028f);
    BK4819_WriteRegister(BK4819_REG_30,0);
    BK4819_WriteRegister(BK4819_REG_70,0xc200);
    BK4819_WriteRegister(BK4819_REG_71,12389);
    // ExitBypass already selects AF_MUTE.
    BK4819_PickRXFilterPathBasedOnFrequency(f);
    BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED,true);
    carrier=275;
    BK4819_EnableTXLink(); // microphone ADC disabled
    SYSTEM_DelayMs(10);
    if (carrier) BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE,true);
    SYSTEM_DelayMs(5);
    if (carrier) BK4819_SetupPowerAmplifier(receiver.TXP_CalculatedSetting,f);
    SYSTEM_DelayMs(50);
    if (carrier) BK4819_ExitTxMute();
    elapsed=0;
    previous=UINT32_MAX;
    bool ok=emit(frame,len,cfg.delay10,bitTime) && carrier;
    cut();
    carrier=0;
    gap=1001;
    BK4819_WriteRegister(BK4819_REG_70,0);
    BK4819_ToggleGpioOut(BK4819_GPIO5_PIN1_RED,false);
    RADIO_SetupRegisters(true);
    if (!ok) return refuse("TX TIMEOUT");
    // Publish only after RF shutdown and RX restoration. Reserve room for LF/NUL.
    memcpy(sLine,"K5,APRSTX,",10);
    unsigned end=10+AX25_FormatTNC2(frame,len,sLine+10,sizeof(sLine)-11);
    sLine[end++]='\n';
    sLine[end]=0;
#ifndef ENABLE_UART_STREAM
    UART_Send(sLine,end);
#endif
    return SENT;
}

static void cancelQueue(void)
{
    // Do not remember a reply that never went on air as already sent.
    for (unsigned i=0;i<8;i++) if (pending&(1u<<i)) seen[i].call[0]=0;
    tries=pending=0;
    resetBeacon();
}

static void txReset(void)
{
    local=armed=false;
    cancelQueue();
    panel.notice=NULL;
    panel.page=tap=0;
}
void APRS_Local(void) { local=true; }

// Called only for a matching padded destination. Never acknowledge an ack or rej.
static bool incoming(const char *src,const char *text)
{
    if (!local || !validCall(src) || !strcmp(src,aprsCall)) return false;
    unsigned size=strlen(text);
    bool ack=size>=4 && !memcmp(text,"ack",3);
    bool id_only=size>=4 && size<=8;
    for (unsigned i=3;id_only && i<size;i++) {
        char c=text[i]|0x20;
        id_only=(c>='0' && c<='9') || (c>='a' && c<='z');
    }
    if (id_only && (ack || !memcmp(text,"rej",3))) {
        if (tries && tries<4 && !strcmp(src,panel.to) && !strcmp(text+3,number)) {
            tries=0;
            panel.notice=ack?"ACK":"REJ";
            return true;
        }
        return true;
    }
    const char *id=strchr(text,'{');
    if (!id || id-text>67 || !*++id || strlen(id)>5) return false;
    for (const char *p=id;*p;p++)
        if (!(*p>='0' && *p<='9') && !(*p>='A' && *p<='Z') && !(*p>='a' && *p<='z')) return false;
    for (unsigned i=0;i<8;i++)
        if (!strcmp(seen[i].call,src) && !strcmp(seen[i].id,id)) return true;
    if (!armed || (pending&(1u<<cursor))) return false;
    strcpy(seen[cursor].call,src);
    strcpy(seen[cursor].id,id);
    pending|=1u<<cursor;
    cursor=(cursor+1)&7;
    return false;
}

static void service(void)
{
    if (retry) --retry;
    if (!retry && tries==1) { tries=0; panel.notice="NO ACK"; }
    if (untilBeacon) --untilBeacon;
    bool beacon=manual || (armed && !untilBeacon && cfg.beaconSeconds>=60);
    if (panel.page || (!pending && (!tries || retry) && !beacon)) return;
    unsigned n=header(frame,aprsCall,cfg.ssid,cfg.route);
    if (pending) {
        unsigned i=0;
        while (!(pending&(1u<<i))) i++;
        Receipt *r=seen+i;
        int result=transmit(n+messageInfo(frame+n,r->call,"ack",r->id,true));
        if (result!=LATER) pending&=~(1u<<i);
        if (result==DROP) r->call[0]=0;
        if (result==SENT) panel.notice="ACK SENT";
        return;
    }
    if (!tries || retry) {
        int result;
        if (!validCall(aprsCall)) result=refuse("NO CALL");
        else if (!positionOK(cfg.position) || (!cfg.position[0] && !cfg.status[0]))
            result=refuse("SET POS/STATUS");
        else result=transmit(n+beaconInfo(frame+n,cfg.position,cfg.symbol,cfg.status));
        if (result!=LATER) resetBeacon();
        if (result==SENT) panel.notice="BEACON SENT";
        return;
    }
    int result=transmit(n+messageInfo(frame+n,panel.to,outgoing,number,false));
    if (result==DROP) tries=0;
    if (result==SENT) { --tries; retry=60; panel.notice="SENT / WAIT ACK"; }
}

static void input(KEY_Code_t key,unsigned limit)
{
    static const char *const groups[]={" 0","-.1,/?","ABC2","DEF3","GHI4","JKL5","MNO6","PQRS7","TUV8","WXYZ9"};
    char *p=panel.field;
    unsigned n=strlen(p);
    if (key<=KEY_9) {
        const char *g=groups[key];
        if (tap && key==lastKey && n) {
            const char *a=strchr(g,p[n-1]);
            p[n-1]=a && a[1] ? a[1]:g[0];
        } else if (n<limit) {
            p[n]=g[0]; p[n+1]=0;
        } else return;
        lastKey=key; tap=85;
    } else {
        tap=0;
        if (key==KEY_STAR && n) p[n-1]=0;
        if (key==KEY_F) p[0]=0;
    }
}

#include "app/aprs_menu.inc"

static bool txKey(KEY_Code_t key)
{
    if (panel.page) panel.notice=NULL;
    if (panel.page==TX_MENU || panel.page==TX_EDIT) {
        menuKey(key);
        return true;
    }
    if (!panel.page) {
        if (key==KEY_F) {
            if (!writable) { panel.notice="EEPROM LOCK"; return true; }
            panel.page=TX_MENU;
            showSetting();
            return true;
        }
        if (key==KEY_2) { panel.notice=NULL; panel.page=TX_BEACON; return true; }
        if (key!=KEY_1) return false;
        if (tries) { panel.notice="WAIT ACK"; return true; }
        const char *src=aprsInbox ? aprsMail[aprsCursor]:aprsStations[aprsCursor].call;
        unsigned n=0;
        while (n<9 && src[n] && src[n]!='>') { panel.field[n]=src[n]; n++; }
        panel.field[n]=0;
        panel.page=TX_TO; panel.notice=NULL; tap=0;
    } else if (key==KEY_EXIT) {
        panel.page=TX_LIST;
    } else if (key==KEY_MENU) {
        tap=0;
        if (panel.page==TX_BEACON) {
            manual=armed=true; panel.page=TX_LIST; panel.notice="QUEUED";
        } else if (panel.page==TX_TO) {
            if (!validCall(panel.field)) { panel.notice="INVALID CALL"; return true; }
            strcpy(panel.to,panel.field); panel.field[0]=0; panel.page=TX_BODY;
        } else if (panel.page==TX_BODY) {
            if (panel.field[0]) panel.page=TX_CONFIRM;
        } else {
            strcpy(outgoing,panel.field);
            seq=(seq+1)%100;
            sprintf(number,"%02u",seq);
            tries=4; retry=0; armed=true; panel.page=TX_LIST; panel.notice="QUEUED";
        }
    } else if (panel.page!=TX_CONFIRM && panel.page!=TX_BEACON) input(key,panel.page==TX_TO?9:67);
    return true;
}
