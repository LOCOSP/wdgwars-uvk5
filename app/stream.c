// RX telemetry for v0.22. Called exclusively from the foreground, never an ISR.
#include <string.h>
#include "app/stream.h"
#include "audio.h"
#include "driver/systick.h"
#ifdef ENABLE_APRS_RX
#include "app/aprs.h"
#endif
#include "app/chFrScanner.h"
#include "app/scanner.h"
#include "app/dtmf.h"
#include "bsp/dp32g030/uart.h"
#include "driver/bk4819.h"
#include "driver/keyboard.h"
#include "external/printf/printf.h"
#include "functions.h"
#include "misc.h"
#include "settings.h"
#include "ui/inputbox.h"
#include "ui/main.h"
#include "ui/ui.h"
#ifdef ENABLE_FMRADIO
#include "app/fm.h"
#endif
#ifdef ENABLE_SPECTRUM
#include "app/spectrum.h"
#endif

uint8_t STREAM_Mask;
static VFO_Info_t shadow;
static uint8_t owner;  // 0 = no override, 1 = A, 2 = B
static uint16_t period, due, keys;
static uint8_t sent, state, sql;
static uint32_t sqlFreq;
// 9 + 10 + 1 + 10 + 1 + 2 + 1 + 128 + LF + NUL = 164.
#ifdef ENABLE_APRS_RX
char STREAM_Block[230];   // shared with APRS, which cannot run during sweep
#else
static char STREAM_Block[164];
#endif
static char line[34];
#ifdef ENABLE_SPECTRUM
static uint8_t scope;
#endif

static bool room(void)
{
    return (UART1->IF & UART_IF_TXFIFO_FULL_MASK) == UART_IF_TXFIFO_FULL_BITS_NOT_SET;
}

bool STREAM_Ready(void)
{
    return !line[0] && !STREAM_Block[0] && room();
}

// Never wait for a FIFO slot. No new line or legacy reply can interleave.
void STREAM_Pump(void)
{
    char *out=line[0] ? line : STREAM_Block;
    if (out[0]) {
        for (unsigned n=0; n<8 && room(); ++n) {
            UART1->TDR = (uint8_t)out[sent++];
            if (!out[sent]) {
                sent = 0;
                out[0] = 0;
                break;
            }
        }
    }
#ifdef ENABLE_SPECTRUM
    if (scope && !line[0] && !STREAM_Block[0]) {
        if (gCurrentFunction==FUNCTION_TRANSMIT || gPttIsPressed) { scope=0; return; }
        if (scope == 1) {
            strcpy(line, "K5,STATE,busy,spec\n");
            scope = 2;
        } else {
            scope = 0;
            APP_RunSpectrum();
            state = 0xff;
            keys = 300;
            gUpdateDisplay = true;
            gUpdateStatus = true;
        }
    }
#endif
}

#ifdef ENABLE_SPECTRUM
bool STREAM_Spectrum(void)
{
    if (!(STREAM_Mask & 8))
        return false;
    scope = 1; // start the modal app only after its entry event has drained
    return true;
}
#endif

VFO_Info_t *STREAM_View(unsigned vfo)
{
    return owner == vfo+1 ? &shadow : &gEeprom.VfoInfo[vfo];
}

static void release(void)
{
    sql = owner = 0;
    if (gRxVfo == &shadow) {
        gRxVfo = &gEeprom.VfoInfo[gEeprom.RX_VFO];
        if (gCurrentFunction != FUNCTION_TRANSMIT && !gReducedService)
            RADIO_SetupRegisters(!gPttIsPressed);
    }
    gUpdateDisplay = true;
}

void STREAM_Key(void)
{
    keys = 300;
#ifdef ENABLE_APRS_RX
    if (gAprsActive) return;
#endif
    if (owner)
        release();
}

enum { VFO, MR, SCAN, MENU, FM, SPEC, APRS_MODE };
static unsigned mode(void)
{
#ifdef ENABLE_APRS_RX
    if (gAprsActive) return APRS_MODE;
#endif
    if (gScreenToDisplay == DISPLAY_MENU) return MENU;
#ifdef ENABLE_FMRADIO
    if (gFmRadioMode || gScreenToDisplay == DISPLAY_FM) return FM;
#endif
    if (gCurrentFunction == FUNCTION_BAND_SCOPE) return SPEC;
    if (gScanStateDir != SCAN_OFF || SCANNER_IsScanning() || gScreenToDisplay == DISPLAY_SCANNER)
        return SCAN;
    return IS_FREQ_CHANNEL(gEeprom.ScreenChannel[gEeprom.RX_VFO]) ? VFO : MR;
}

static bool busy(void)
{
    // Only CheckKeys' debounced events own the UI. A raw sample or the
    // PTT debounce counter may disappear before the next 10 ms slice.
    return keys || gKeyBeingHeld || gKeyReading1 != KEY_INVALID ||
           gPttIsPressed || gScreenToDisplay == DISPLAY_MENU;
}

static const char *rxGuard(bool sweeping)
{
#ifdef ENABLE_APRS_RX
    if (gAprsActive) return "mode";
#endif
    if (busy() || gReducedService || gCurrentFunction == FUNCTION_TRANSMIT ||
        gInputBoxIndex || gDTMF_InputMode || gMonitor || SerialConfigInProgress() ||
        gRequestSaveChannel || gRequestSaveVFO || gVfoConfigureMode != VFO_CONFIGURE_NONE)
        return "busy";
    // A block sweep restores the receiver itself, so a memory channel is fine;
    // with dual watch the listened VFO alternates between MR and VFO.
    const unsigned m=mode();
    if ((m!=VFO && !(sweeping && m==MR)) || gScreenToDisplay!=DISPLAY_MAIN || gCssBackgroundScan)
        return "mode";
#if defined(ENABLE_DTMF_CALLING) || defined(ENABLE_VOX)
    // These optional builds can originate autonomous TX in the stock foreground.
    return "mode";
#endif
    return NULL;
}

// As in spectrum.c SetF: select the correct LNA, then restart the RX synthesizer.
static void measureAt(uint32_t f, uint16_t rx)
{
    BK4819_SetFrequency(f);
    BK4819_PickRXFilterPathBasedOnFrequency(f);
    BK4819_WriteRegister(BK4819_REG_30,0);
    BK4819_WriteRegister(BK4819_REG_30,rx);
}

static bool interrupted(void)
{
    return !GPIO_CheckBit(&GPIOC->DATA,GPIOC_PIN_PTT) || KEYBOARD_Poll()!=KEY_INVALID;
}

static const char *sweep(const uint8_t *p, uint32_t f)
{
    uint32_t step;
    memcpy(&step,p+4,4);
    unsigned n=p[8];
    if (!step || !n || n>64 || p[9]>MODULATION_USB || p[10]>BANDWIDTH_NARROW)
        return "range";
    // Check *all* bins (including the RX hole) before changing any register.
    uint32_t x=f;
    for (unsigned i=0;i<n;++i,x+=step) {
        if (x<f || RX_freq_check(x) || (!gSetting_350EN && FREQUENCY_GetBand(x)==BAND5_350MHz))
            return "range";
    }
    if (interrupted()) return "busy";
    char *q=STREAM_Block+sprintf(STREAM_Block,"K5,SWEEP,%u,%u,%u,",(unsigned)f,(unsigned)step,n);
    const bool audio=GPIO_CheckBit(&GPIOC->DATA,GPIOC_PIN_AUDIO_PATH);
    AUDIO_AudioPathOff();
    BK4819_Conditional_RX_TurnOn_and_GPIO6_Enable();
    const uint16_t rx=BK4819_ReadRegister(BK4819_REG_30);
    static const uint8_t regs[]={0x43,0x47,0x48,0x73,0x3d,0x3f};
    uint16_t saved[ARRAY_SIZE(regs)];
    for (unsigned j=0;j<ARRAY_SIZE(regs);j++) saved[j]=BK4819_ReadRegister(regs[j]);
    BK4819_WriteRegister(BK4819_REG_3F,0);
    RADIO_SetModulation(p[9]);
    BK4819_SetFilterBandwidth(p[10],true);
    static const char hex[]="0123456789ABCDEF";
    unsigned i;
    for (i=0;i<n;++i,f+=step) {
        measureAt(f,rx);
        SYSTICK_DelayUs(800);
        // As spectrum.c GetRssi: the glitch counter saturates until the RX has settled.
        unsigned w=0;
        while (w<40 && (BK4819_ReadRegister(BK4819_REG_63)&0xff)>=255) { ++w; SYSTICK_DelayUs(100); }
        if (interrupted()) break;
        // REG_67 is nine bits. No AM correction and no conversion to dBm.
        unsigned v=BK4819_GetRSSI() >> 1;
        if (v>255) v=255;
        if (w==40) v=0;   // receiver never settled: 00 means no measurement
        *q++=hex[v>>4]; *q++=hex[v&15];
    }
    *q++='\n'; *q=0;
    measureAt(gRxVfo->pRX->Frequency,rx);
    RADIO_SetupAGC(gRxVfo->Modulation==MODULATION_AM,false);
    SYSTICK_DelayUs(800);
    BK4819_WriteRegister(BK4819_REG_02,0);
    for (unsigned j=0;j<ARRAY_SIZE(regs);j++) BK4819_WriteRegister(regs[j],saved[j]);
    if (gRxIdleMode) {
        BK4819_Sleep();
        BK4819_ToggleGpioOut(BK4819_GPIO0_PIN28_RX_ENABLE,false);
    }
    if (audio) AUDIO_AudioPathOn();
    if (i==n) return NULL;
    STREAM_Block[0]=0; // discard the entire partial line
    return "busy";
}

static const char *tune(uint16_t id, const uint8_t *p)
{
    const char *why=rxGuard(id==0x0704);
    if (why) return why;
    uint32_t f;
    memcpy(&f,p,4);
    if (id==0x0704) return sweep(p,f);
    unsigned i = gEeprom.RX_VFO;
    VFO_Info_t *v = &gEeprom.VfoInfo[i];
    if (RX_freq_check(f) || p[4]>MODULATION_USB || p[5]>BANDWIDTH_NARROW ||
        !v->StepFrequency)
        return "range";
    f = FREQUENCY_RoundToStep(f,v->StepFrequency);
    unsigned band = FREQUENCY_GetBand(f);
    if (RX_freq_check(f) || f < frequencyBandTable[band].lower ||
        f > frequencyBandTable[band].upper || (!gSetting_350EN && band==BAND5_350MHz))
        return "range";

    // Copy RX settings, never alias pRX to the persisted channel (also in reverse).
    shadow = *v;
    shadow.freq_config_RX = *v->pRX;
    shadow.freq_config_TX = *v->pTX;
    shadow.pRX = &shadow.freq_config_RX;
    shadow.pTX = &shadow.freq_config_TX;
    shadow.FrequencyReverse = false;
    shadow.Band = band;
    shadow.CHANNEL_SAVE = FREQ_CHANNEL_FIRST + band;
    shadow.freq_config_RX.Frequency = f;
    shadow.Modulation = p[4];
    shadow.CHANNEL_BANDWIDTH = p[5];
    RADIO_ConfigureSquelchAndOutputPower(&shadow);
    sql = 0;
    owner = i+1;
    gRxVfo = &shadow;
    RADIO_SetupRegisters(true);
    gUpdateDisplay = true;
    if (due < 3) due = 3;  // allow settling and preserve the RSSI rate cap
    sprintf(line,"K5,TUNE,%u\n",(unsigned)f);
    return NULL;
}

void STREAM_Command(uint16_t id, const uint8_t *p)
{
#ifdef ENABLE_APRS_RX
    if (id==0x0703) {
#ifdef ENABLE_APRS_DEBUG
        // bench only: bit 1 selects the isolated receiver setup (FSK interrupts only, no DTMF/CxCSS detectors)
        if (*p>3) strcpy(line,"K5,ERR,range\n");
        else if (gAprsIsolate=(*p>>1), !APRS_Enable(*p&1)) strcpy(line,"K5,ERR,busy\n");
#else
        if (*p>1) strcpy(line,"K5,ERR,range\n");
        else if (!APRS_Enable(*p)) strcpy(line,"K5,ERR,busy\n");
#endif
        else sprintf(line,"K5,OK,aprs,%u\n",gAprsActive);
        return;
    }
#endif
    if (id==0x0701) {
        unsigned ms = p[1] | (p[2]<<8);
        STREAM_Mask = p[0] & 11;
        period = !ms ? 10 : ms<50 ? 5 : ms>65530 ? 6553 : (ms+9)/10;
        due = period;
        state = 0xff;
        sql = 0;
        if (!p[0] && owner) release();
        gUpdateStatus = true;
        sprintf(line,"K5,OK,%u,%u\n",STREAM_Mask,period*10u);
    } else {
        const char *why=tune(id,p);
        if (why) sprintf(line,"K5,ERR,%s\n",why);
    }
}

// Called from CheckRadioInterrupts in the foreground. FUNCTION_Init also clears
// g_SquelchLost on retune, which is not an over-the-air squelch event.
void STREAM_Squelch(void)
{
    if (!(STREAM_Mask & 2)) return;
    unsigned f=gRxVfo->pRX->Frequency;
    unsigned edge=1u+g_SquelchLost;
    // Two 2-bit slots. Preserve first and latest if the line is congested.
    sql=(sql && sqlFreq==f) ? (sql & 3u) | (edge<<2) : edge;
    sqlFreq=f;
}

void STREAM_Tick(void)
{
    static const char *const modes[]={"vfo","mr","scan","menu","fm","spec"
#ifdef ENABLE_APRS_RX
        ,"aprs"
#endif
    };
    if (keys) --keys;
    if (!STREAM_Mask) return;
    if (due) --due;
    if (line[0] || STREAM_Block[0] || gReducedService) return;
    unsigned m=mode(), s=m*2+busy();
    if ((STREAM_Mask&8) && s!=state) {
        state=s;
        sprintf(line,"K5,STATE,%s,%s\n",s&1 ? "busy":"idle",modes[m]);
        return;
    }
    if (gCurrentFunction==FUNCTION_TRANSMIT || gRxIdleMode || m==FM || m==SPEC) {
        sql=0;
        return;
    }
    if (sql && sqlFreq!=gRxVfo->pRX->Frequency) sql=0;
    if (!sql && (!(STREAM_Mask&1) || due)) return;
    const FREQ_Config_t *rx=gRxVfo->pRX;
    const unsigned f=rx->Frequency;
    const int dbm=UI_RssiDBm();
    if (sql) {
        char code[7]="-";
        unsigned open=(sql & 3u)-1;
        sql>>=2;
        if (gCurrentCodeType==CODE_TYPE_CONTINUOUS_TONE && rx->Code<ARRAY_SIZE(CTCSS_Options))
            sprintf(code,"%u",CTCSS_Options[rx->Code]);
        else if ((gCurrentCodeType==CODE_TYPE_DIGITAL ||
                  gCurrentCodeType==CODE_TYPE_REVERSE_DIGITAL) && rx->Code<ARRAY_SIZE(DCS_Options))
            sprintf(code,"D%03o",DCS_Options[rx->Code] & 0777u);
        sprintf(line,"K5,SQL,%u,%d,%u,%s\n",f,dbm,open,code);
    } else {
        due=period;
        sprintf(line,"K5,RSSI,%u,%d,%u\n",f,dbm,BK4819_ReadRegister(BK4819_REG_65)&127);
    }
}
