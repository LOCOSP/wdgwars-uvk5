/* Copyright 2023 Dual Tachyon
 * https://github.com/DualTachyon
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 *     Unless required by applicable law or agreed to in writing, software
 *     distributed under the License is distributed on an "AS IS" BASIS,
 *     WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *     See the License for the specific language governing permissions and
 *     limitations under the License.
 */

#include <string.h>
#ifdef ENABLE_APRS_RX
#include "app/aprs.h"
#endif

#include <stdlib.h>  // abs()

#include "app/chFrScanner.h"
#include "app/dtmf.h"
#ifdef ENABLE_AM_FIX
	#include "am_fix.h"
#endif
#include "bitmaps.h"
#include "board.h"
#include "driver/bk4819.h"
#include "driver/st7565.h"
#include "external/printf/printf.h"
#include "functions.h"
#include "helper/battery.h"
#include "misc.h"
#include "radio.h"
#include "settings.h"
#include "ui/helper.h"
#include "ui/inputbox.h"
#include "ui/main.h"
#if defined(ENABLE_HUD_MAIN) || defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY) || defined(ENABLE_RSSI_HUD) || defined(ENABLE_RX_CORNERS)
#include "ui/gfx.h"
#endif
#include "ui/ui.h"
#ifdef ENABLE_UART_STREAM
#include "app/stream.h"
#define HUD_INFO(i) (*STREAM_View(i))
#else
#define HUD_INFO(i) gEeprom.VfoInfo[i]
#endif
#ifdef ENABLE_HUD_MAIN
#define HUD_VIEW(i) (&HUD_INFO(i))
#endif
#define LIVE_ROW 3

center_line_t center_line = CENTER_LINE_NONE;

const int8_t dBmCorrTable[7] = {
			-15, // band 1
			-25, // band 2
			-20, // band 3
			-4, // band 4
			-7, // band 5
			-6, // band 6
			 -1  // band 7
		};

const char *VfoStateStr[] = {
       [VFO_STATE_NORMAL]="",
       [VFO_STATE_BUSY]="BUSY",
       [VFO_STATE_BAT_LOW]="BAT LOW",
       [VFO_STATE_TX_DISABLE]="TX DISABLE",
       [VFO_STATE_TIMEOUT]="TIMEOUT",
       [VFO_STATE_ALARM]="ALARM",
       [VFO_STATE_VOLTAGE_HIGH]="VOLT HIGH"
};

// ***************************************************************************

#ifdef ENABLE_HUD_MAIN
// Fixed pages 0..2 and 4..6. Only page 3 can be refreshed by a live meter.
static void HUD_Dial(const char *text, unsigned level)
{
	uint8_t *p=gFrameBuffer[LIVE_ROW];
	memset(p,0,128);
	UI_PrintStringSmallNormal(text,1,0,LIVE_ROW);
	if (center_line!=CENTER_LINE_RSSI)
		memset(p+41,8,29);
	for (unsigned i=0;i<13;i++) {
#ifdef ENABLE_RSSI_HISTORY
		if (center_line==CENTER_LINE_RSSI) {
			p[74+2*i]=i<level ? 0x7e:0x40;
			continue;
		}
#endif
		uint8_t *q=p+74+4*i;
		q[0]=i<level ? 0x70:0x60;
		q[1]=i<level ? 0x3e:0x18;
		q[2]=i<level ? 0x0f:0x06;
	}
}

// 10 cells including the decimal point. Positive polarity only, even on MR.
static void HUD_FormatMHz(char *s, unsigned f)
{
	sprintf(s,"%u.%05u",f/100000,f%100000);
	s[10]=0; // 4 MHz digits, dot and 5 fractional digits at most
}

static void HUD_MHz(uint8_t *dst, unsigned f, char *s)
{
	static const uint8_t digits[][3]={
		{0,64,0},{0,0,0},{124,68,124},{8,124,0},{116,84,92},{68,84,124},
		{28,16,124},{92,84,116},{124,84,116},{4,4,124},{124,84,124},{92,84,124}
	};
	HUD_FormatMHz(s,f);
	while (*s) {
		const uint8_t *glyph=digits[*s++ - '.'];
		for (unsigned x=0;x<3;x++) dst[x]|=glyph[x];
		dst+=4;
	}
}

static void HUD_Vfo(unsigned i, bool primary, char *s)
{
	const unsigned row = 4*i;
	bool tx = primary && gCurrentFunction == FUNCTION_TRANSMIT;
	unsigned state = VfoState[i];
#ifdef ENABLE_ALARM
	if (tx && gAlarmState==ALARM_STATE_SITE_ALARM) {
		state=VFO_STATE_ALARM;
		tx=false;
	}
#endif
	const bool rx = !tx && FUNCTION_IsRx() && i == gEeprom.RX_VFO;
	const bool input = gInputBoxIndex && i == gEeprom.TX_VFO;
	const VFO_Info_t *v = HUD_VIEW(i);
	const unsigned ch = v->CHANNEL_SAVE;
	const bool mr = IS_MR_CHANNEL(ch);
	const FREQ_Config_t *cfg = tx ? v->pTX : v->pRX;
	const unsigned f = cfg->Frequency;
	const unsigned power = v->OUTPUT_POWER % 3;
	uint8_t *head = gFrameBuffer[row];
	if (input && mr)
		sprintf(s,"M%.3s",INPUTBOX_GetAscii());
	else if (mr)
		sprintf(s,"M%03u",ch+1);
#ifdef ENABLE_NOAA
	else if (input && IS_NOAA_CHANNEL(ch))
		sprintf(s,"N%.2s",INPUTBOX_GetAscii());
	else if (IS_NOAA_CHANNEL(ch))
		sprintf(s,"N%u",ch-NOAA_CHANNEL_FIRST+1);
#endif
	else
		sprintf(s,"F%u%s",v->Band+1u,f>=_1GHz_in_KHz?"+":"");
	UI_PrintStringSmallNormal(s,16,0,row);
	UI_PrintStringSmallNormal(i?"B":"A",2,0,row);
	if (i==gEeprom.TX_VFO) {
		head[12]=0x3e; head[13]=0x1c; head[14]=8;
	}
	UI_PrintStringSmallNormal(tx?"TX":input?"IN":rx?"RX":"",45,0,row);
	s[0]="LMH"[power]; s[1]=0;
	UI_PrintStringSmallNormal(s,60,0,row);
	if (mr && !input) {
		const ChannelAttributes_t att = gMR_ChannelAttributes[ch];
		if (att.scanlist1) memcpy(head+68,BITMAP_ScanList1,6);
		if (att.scanlist2) memcpy(head+75,BITMAP_ScanList2,6);
	}

	const unsigned mode = mr ? gEeprom.CHANNEL_DISPLAY_MODE : MDF_FREQUENCY;
	const bool error = state && state<ARRAY_SIZE(VfoStateStr);
	if (input && IS_FREQ_CHANNEL(ch)) {
		const int before=3+(f>=_1GHz_in_KHz);
		const char *a=INPUTBOX_GetAscii();
		sprintf(s,"%.*s.%.3s",before,a,a+before);
	} else if (mr && input)
		sprintf(s,"CH-%.3s",INPUTBOX_GetAscii());
#ifdef ENABLE_NOAA
	else if (input && IS_NOAA_CHANNEL(ch))
		sprintf(s,"N%.2s",INPUTBOX_GetAscii());
#endif
	else if (mode==MDF_FREQUENCY)
		HUD_FormatMHz(s,f);
	else if (mode>=MDF_NAME && v->Name[0])
		sprintf(s,"%.10s",v->Name);
	else
		sprintf(s,"CH-%03u",ch+1);
	UI_PrintString(error ? VfoStateStr[state] : s,2,0,row+1,8);

	// One field for mode and width. If indicators are present, shorten
	// FM/AM/USB to F/A/U and keep every flag, even with a ten-letter name.
	const char *mod=gModulationStr[v->Modulation];
	const char width=v->CHANNEL_BANDWIDTH?'N':'W';
	const char reverse=v->FrequencyReverse?'R':' ';
	const char comp=v->Compander?'C':' ';
	const char scr=v->SCRAMBLING_TYPE && gSetting_ScrambleEnable?'S':' ';
#ifdef ENABLE_DTMF_CALLING
	const char dec=(v->DTMF_DECODING_ENABLE || gSetting_KILLED)?'D':' ';
#else
	const char dec=' ';
#endif
	if (reverse!=' ' || comp!=' ' || scr!=' ' || dec!=' ') {
		s[0]=mod[0]; s[1]=width; s[2]=0;
		UI_PrintStringSmallNormal(s,85,0,row);
		s[0]=reverse; s[1]=comp; s[2]=scr; s[3]=dec; s[4]=0;
		UI_PrintStringSmallNormal(s,100,0,row);
	} else {
		UI_PrintStringSmallNormal(mod,85,0,row);
		UI_PrintStringSmallNormal(width=='N'?"N":"W",108,0,row);
	}

	// Left field: header y=1..9, value y=11..22, blank y=0,10,23.
	// Fold punctuation at the two extremes of the 14-pixel font inward.
	for (unsigned x=0;x<128;x++) {
		unsigned value = gFrameBuffer[row+1][x] | (gFrameBuffer[row+2][x]<<8);
		value=(value&0x1ffe)|((value&1)<<1)|((value&0x2000)>>1);
		unsigned bits=(head[x]<<2) | (value<<10);
		if (x<(primary ? 83 : 45)) bits^=0x3fe;
		head[x]=bits;
		gFrameBuffer[row+1][x]=bits>>8;
		gFrameBuffer[row+2][x]=bits>>16;
	}

	// Right field: positive secondary MHz y=10..14, tone and sign y=16..22.
	if (mode==MDF_NAME_FREQ && !input && !error)
		HUD_MHz(gFrameBuffer[row+1]+86,f,s);
	const unsigned dir=v->TX_OFFSET_FREQUENCY_DIRECTION;
	if (dir && dir<3 && v->TX_OFFSET_FREQUENCY)
		UI_PrintStringSmallNormal(dir==1?"+":"-",121,0,row+2);
	s[0]=0;
	if (v->Modulation==MODULATION_FM) {
		if (cfg->CodeType==CODE_TYPE_CONTINUOUS_TONE && cfg->Code<ARRAY_SIZE(CTCSS_Options)) {
			unsigned tone=CTCSS_Options[cfg->Code];
			sprintf(s,"%u.%u",tone/10,tone%10);
		} else if ((cfg->CodeType==CODE_TYPE_DIGITAL || cfg->CodeType==CODE_TYPE_REVERSE_DIGITAL)
		           && cfg->Code<ARRAY_SIZE(DCS_Options))
			sprintf(s,"D%03o%c",DCS_Options[cfg->Code] & 0777u,cfg->CodeType==CODE_TYPE_DIGITAL?'N':'I');
	}
	UI_PrintStringSmallNormal(s,85,0,row+2);
}
#endif

#ifndef ENABLE_HUD_MAIN
static void DrawSmallAntennaAndBars(uint8_t *p, unsigned int level)
{
	if(level>6)
		level = 6;

	memcpy(p, BITMAP_Antenna, ARRAY_SIZE(BITMAP_Antenna));

	for(uint8_t i = 1; i <= level; i++) {
		char bar = (0xff << (6-i)) & 0x7F;
		memset(p + 2 + i*3, bar, 2);
	}
}
#endif
#if (defined(ENABLE_AUDIO_BAR) && !defined(ENABLE_HUD_MAIN)) || (!defined(ENABLE_HUD_MAIN) && defined(ENABLE_RSSI_BAR) && !defined(ENABLE_RSSI_HISTORY) && !defined(ENABLE_RSSI_HUD))

static void DrawLevelBar(uint8_t xpos, uint8_t line, uint8_t level)
{
	const char hollowBar[] = {
		0b01111111,
		0b01000001,
		0b01000001,
		0b01111111
	};

	uint8_t *p_line = gFrameBuffer[line];
	level = MIN(level, 13);

	for(uint8_t i = 0; i < level; i++) {
		if(i < 9) {
			for(uint8_t j = 0; j < 4; j++)
				p_line[xpos + i * 5 + j] = (~(0x7F >> (i+1))) & 0x7F;
		}
		else {
			memcpy(p_line + (xpos + i * 5), &hollowBar, ARRAY_SIZE(hollowBar));
		}
	}
}
#endif

#ifdef ENABLE_AUDIO_BAR

unsigned int sqrt16(unsigned int value)
{	// return square root of 'value'
	unsigned int shift = 16;         // number of bits supplied in 'value' .. 2 ~ 32
	unsigned int bit   = 1u << --shift;
	unsigned int sqrti = 0;
	while (bit)
	{
		const unsigned int temp = ((sqrti << 1) | bit) << shift--;
		if (value >= temp) {
			value -= temp;
			sqrti |= bit;
		}
		bit >>= 1;
	}
	return sqrti;
}

void UI_DisplayAudioBar(void)
{
	if (gSetting_mic_bar)
	{
		if(gLowBattery && !gLowBatteryConfirmed)
			return;
#ifdef ENABLE_HUD_MAIN
		if (center_line!=CENTER_LINE_AUDIO_BAR) return;
#endif

#ifndef ENABLE_HUD_MAIN
		const unsigned int line      = LIVE_ROW;
#endif

		if (gCurrentFunction != FUNCTION_TRANSMIT ||
			gScreenToDisplay != DISPLAY_MAIN
#ifdef ENABLE_DTMF_CALLING
			|| gDTMF_CallState != DTMF_CALL_STATE_NONE
#endif
			)
		{
			return;  // screen is in use
		}

#if defined(ENABLE_ALARM) || defined(ENABLE_TX1750)
		if (gAlarmState != ALARM_STATE_OFF)
			return;
#endif
		const unsigned int voice_amp  = BK4819_GetVoiceAmplitudeOut();  // 15:0

		// make non-linear to make more sensitive at low values
		const unsigned int level      = MIN(voice_amp * 8, 65535u);
		const unsigned int sqrt_level = MIN(sqrt16(level), 124u);
		uint8_t bars = 13 * sqrt_level / 124;

#ifdef ENABLE_HUD_MAIN
		HUD_Dial("MIC",bars);
#else
		uint8_t *p_line = gFrameBuffer[line];
		memset(p_line, 0, LCD_WIDTH);
		DrawLevelBar(62, line, bars);
#endif

		if (gCurrentFunction == FUNCTION_TRANSMIT)
			ST7565_BlitFullScreen();
	}
}
#endif


#ifdef ENABLE_UART_STREAM
int16_t UI_RssiDBm(void)
{
	return
		BK4819_GetRSSI_dBm()
#ifdef ENABLE_AM_FIX
		+ ((gSetting_AM_fix && gRxVfo->Modulation == MODULATION_AM) ? AM_fix_get_gain_diff() : 0)
#endif
		+ dBmCorrTable[gRxVfo->Band];
}
#endif

void DisplayRSSIBar(const bool now)
{
#if defined(ENABLE_RSSI_BAR)

#ifndef ENABLE_HUD_MAIN
	const unsigned int txt_width    = 7 * 8;                 // 8 text chars
	const unsigned int bar_x        = 2 + txt_width + 4;     // X coord of bar graph

#endif
	const unsigned int line         = LIVE_ROW;
	char               str[16];

#ifndef ENABLE_HUD_MAIN
	uint8_t           *p_line        = gFrameBuffer[line];
	const char plus[] = {
		0b00011000,
		0b00011000,
		0b01111110,
		0b01111110,
		0b01111110,
		0b00011000,
		0b00011000,
	};

#endif
	if ((gEeprom.KEY_LOCK && gKeypadLocked > 0) || center_line != CENTER_LINE_RSSI)
		return;     // display is in use

	if (gCurrentFunction == FUNCTION_TRANSMIT ||
		gScreenToDisplay != DISPLAY_MAIN
#ifdef ENABLE_DTMF_CALLING
		|| gDTMF_CallState != DTMF_CALL_STATE_NONE
#endif
		)
		return;     // display is in use

#ifndef ENABLE_HUD_MAIN
	if (now)
		memset(p_line, 0, LCD_WIDTH);
#endif


	const int16_t s0_dBm   = -gEeprom.S0_LEVEL;                  // S0 .. base level
#ifdef ENABLE_UART_STREAM
	const int16_t rssi_dBm = UI_RssiDBm();
#else
	const int16_t rssi_dBm =
		BK4819_GetRSSI_dBm()
#ifdef ENABLE_AM_FIX
		+ ((gSetting_AM_fix && gRxVfo->Modulation == MODULATION_AM) ? AM_fix_get_gain_diff() : 0)
#endif
		+ dBmCorrTable[gRxVfo->Band];
#endif

	int s0_9 = gEeprom.S0_LEVEL - gEeprom.S9_LEVEL;
	const uint8_t s_level = MIN(MAX((int32_t)(rssi_dBm - s0_dBm)*100 / (s0_9*100/9), 0), 9); // S0 - S9
	uint8_t overS9dBm = MIN(MAX(rssi_dBm + gEeprom.S9_LEVEL, 0), 99);
	uint8_t overS9Bars = MIN(overS9dBm/10, 4);

#ifdef ENABLE_HUD_MAIN
	sprintf(str,overS9Bars ? "%ddBm+%u" : "%ddBm S%u",rssi_dBm,overS9Bars ? overS9dBm : s_level);
	HUD_Dial(str,s_level+overS9Bars);
#ifdef ENABLE_HUD_STATUS
	if (gHudSignal!=s_level) {
		gHudSignal=s_level;
		gUpdateStatus=true;
	}
#endif
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY)
	GFX_Meter(gFrameBuffer[LIVE_ROW]+74,s_level+overS9Bars,now,gRxVfo->pRX->Frequency,gEeprom.RX_VFO);
#endif
#else
	if(overS9Bars == 0) {
		sprintf(str, "% 4d S%d", rssi_dBm, s_level);
	}
	else {
		sprintf(str, "% 4d  %2d", rssi_dBm, overS9dBm);
		memcpy(p_line + 2 + 7*5, &plus, ARRAY_SIZE(plus));
	}

	UI_PrintStringSmallNormal(str, 2, 0, line);
#if !defined(ENABLE_RSSI_HISTORY) && !defined(ENABLE_RSSI_HUD)
	DrawLevelBar(bar_x, line, s_level + overS9Bars);
#endif
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY) || defined(ENABLE_RSSI_HUD)
	GFX_Meter(p_line + bar_x, s_level + overS9Bars, now,
	          gRxVfo->pRX->Frequency, gEeprom.RX_VFO);
#endif
#endif
	if (now)
		ST7565_BlitLine(line);
#else
	int16_t rssi = BK4819_GetRSSI();
	uint8_t Level;

	if (rssi >= gEEPROM_RSSI_CALIB[gRxVfo->Band][3]) {
		Level = 6;
	} else if (rssi >= gEEPROM_RSSI_CALIB[gRxVfo->Band][2]) {
		Level = 4;
	} else if (rssi >= gEEPROM_RSSI_CALIB[gRxVfo->Band][1]) {
		Level = 2;
	} else if (rssi >= gEEPROM_RSSI_CALIB[gRxVfo->Band][0]) {
		Level = 1;
	} else {
		Level = 0;
	}

	uint8_t *pLine = (gEeprom.RX_VFO == 0)? gFrameBuffer[2] : gFrameBuffer[6];
	if (now)
		memset(pLine, 0, 23);
	DrawSmallAntennaAndBars(pLine, Level);
	if (now)
		ST7565_BlitFullScreen();
#endif

}

#ifdef ENABLE_AGC_SHOW_DATA
void UI_MAIN_PrintAGC(bool now)
{
	char buf[20];
	memset(gFrameBuffer[LIVE_ROW], 0, 128);
	union {
		struct {
			uint16_t _ : 5;
			uint16_t agcSigStrength : 7;
			int16_t gainIdx : 3;
			uint16_t agcEnab : 1;
		};
    	uint16_t __raw;
	} reg7e;
	reg7e.__raw = BK4819_ReadRegister(0x7E);
	uint8_t gainAddr = reg7e.gainIdx < 0 ? 0x14 : 0x10 + reg7e.gainIdx;
	union {
		struct {
			uint16_t pga:3;
			uint16_t mixer:2;
			uint16_t lna:3;
			uint16_t lnaS:2;
		};
		uint16_t __raw;
	} agcGainReg;
	agcGainReg.__raw = BK4819_ReadRegister(gainAddr);
	int8_t lnaShortTab[] = {-28, -24, -19, 0};
	int8_t lnaTab[] = {-24, -19, -14, -9, -6, -4, -2, 0};
	int8_t mixerTab[] = {-8, -6, -3, 0};
	int8_t pgaTab[] = {-33, -27, -21, -15, -9, -6, -3, 0};
	int16_t agcGain = lnaShortTab[agcGainReg.lnaS] + lnaTab[agcGainReg.lna] + mixerTab[agcGainReg.mixer] + pgaTab[agcGainReg.pga];

	sprintf(buf, "%d%2d %2d %2d %3d", reg7e.agcEnab, reg7e.gainIdx, -agcGain, reg7e.agcSigStrength, BK4819_GetRSSI());
	UI_PrintStringSmallNormal(buf, 2, 0, LIVE_ROW);
	if(now)
		ST7565_BlitLine(LIVE_ROW);
}
#endif

void UI_MAIN_TimeSlice500ms(void)
{
	if(gScreenToDisplay==DISPLAY_MAIN) {
#ifdef ENABLE_AGC_SHOW_DATA
		UI_MAIN_PrintAGC(true);
		return;
#endif

		if(FUNCTION_IsRx()) {
			DisplayRSSIBar(true);
		}
	}
}

// ***************************************************************************

void UI_DisplayMain(void)
{
	char               String[22];

	center_line = CENTER_LINE_NONE;

	// clear the screen
	UI_DisplayClear();

	if(gLowBattery && !gLowBatteryConfirmed) {
		UI_DisplayPopup("LOW BATTERY");
		ST7565_BlitFullScreen();
		return;
	}

	if (gEeprom.KEY_LOCK && gKeypadLocked > 0)
	{	// tell user how to unlock the keyboard
		UI_PrintString("Long press #", 0, LCD_WIDTH, 1, 8);
		UI_PrintString("to unlock",    0, LCD_WIDTH, 3, 8);
		ST7565_BlitFullScreen();
		return;
	}

#ifdef ENABLE_APRS_RX
	if (gAprsActive) { UI_Aprs(); return; }
#endif
#ifdef ENABLE_HUD_MAIN
	const unsigned active = gCurrentFunction==FUNCTION_TRANSMIT ?
		(gCurrentVfo==&gEeprom.VfoInfo[1]) :
		(gInputBoxIndex ? gEeprom.TX_VFO : ((FUNCTION_IsRx() || gRxVfoIsActive) ? gEeprom.RX_VFO : gEeprom.TX_VFO));
	HUD_Vfo(0,active==0,String);
	HUD_Vfo(1,active==1,String);
	if (gDTMF_InputMode) {
		sprintf(String,">%.14s",gDTMF_InputBox);
		UI_PrintStringSmallNormal(String,1,0,LIVE_ROW);
		center_line=CENTER_LINE_IN_USE;
	}
#ifdef ENABLE_DTMF_CALLING
	else if (gDTMF_CallState!=DTMF_CALL_STATE_NONE || gDTMF_IsTx) {
		char contact[16];
		if (gDTMF_CallState==DTMF_CALL_STATE_CALL_OUT)
			sprintf(String,"%s %.14s",gDTMF_State==DTMF_STATE_CALL_OUT_RSP ? "RSP":"OUT",
			        DTMF_FindContact(gDTMF_String,contact)?contact:gDTMF_String);
		else if (gDTMF_CallState==DTMF_CALL_STATE_RECEIVED || gDTMF_CallState==DTMF_CALL_STATE_RECEIVED_STAY) {
			char dest[16];
			sprintf(String,"%.9s>%.8s",DTMF_FindContact(gDTMF_Caller,contact)?contact:gDTMF_Caller,
			        DTMF_FindContact(gDTMF_Callee,dest)?dest:gDTMF_Callee);
		} else
			sprintf(String,"%s %.14s",gDTMF_State==DTMF_STATE_TX_SUCC ? "OK":"TX",gDTMF_String);
		UI_PrintStringSmallNormal(String,1,0,LIVE_ROW);
		center_line=CENTER_LINE_IN_USE;
	}
#endif
#ifdef ENABLE_SCAN_RANGES
	else if (gScanRangeStart && !FUNCTION_IsRx() && gCurrentFunction!=FUNCTION_TRANSMIT) {
		UI_PrintStringSmallNormal("SCN",0,0,LIVE_ROW);
		HUD_MHz(gFrameBuffer[LIVE_ROW]+25,gScanRangeStart,String);
		UI_PrintStringSmallNormal(">",70,0,LIVE_ROW);
		HUD_MHz(gFrameBuffer[LIVE_ROW]+85,gScanRangeStop,String);
		center_line=CENTER_LINE_IN_USE;
	}
#endif
#else
	unsigned int activeTxVFO = gRxVfoIsActive ? gEeprom.RX_VFO : gEeprom.TX_VFO;

	for (unsigned int vfo_num = 0; vfo_num < 2; vfo_num++)
	{
		const unsigned int line0 = 0;  // text screen line
		const unsigned int line1 = 4;
		const unsigned int line       = (vfo_num == 0) ? line0 : line1;
		const bool         isMainVFO  = (vfo_num == gEeprom.TX_VFO);
		uint8_t           *p_line0    = gFrameBuffer[line + 0];
		uint8_t           *p_line1    = gFrameBuffer[line + 1];
		enum Vfo_txtr_mode mode       = VFO_MODE_NONE;

		if (activeTxVFO != vfo_num) // this is not active TX VFO
		{
#ifdef ENABLE_SCAN_RANGES
			if(gScanRangeStart) {
				UI_PrintString("ScnRng", 5, 0, line, 8);
				sprintf(String, "%3u.%05u", gScanRangeStart / 100000, gScanRangeStart % 100000);
				UI_PrintStringSmallNormal(String, 56, 0, line);
				sprintf(String, "%3u.%05u", gScanRangeStop / 100000, gScanRangeStop % 100000);
				UI_PrintStringSmallNormal(String, 56, 0, line + 1);
				continue;
			}
#endif


			if (gDTMF_InputMode
#ifdef ENABLE_DTMF_CALLING
				|| gDTMF_CallState != DTMF_CALL_STATE_NONE || gDTMF_IsTx
#endif
			) {
				char *pPrintStr = "";
				// show DTMF stuff
#ifdef ENABLE_DTMF_CALLING
				char Contact[16];
				if (!gDTMF_InputMode) {
					if (gDTMF_CallState == DTMF_CALL_STATE_CALL_OUT) {
						pPrintStr = DTMF_FindContact(gDTMF_String, Contact) ? Contact : gDTMF_String;
					} else if (gDTMF_CallState == DTMF_CALL_STATE_RECEIVED || gDTMF_CallState == DTMF_CALL_STATE_RECEIVED_STAY){
						pPrintStr = DTMF_FindContact(gDTMF_Callee, Contact) ? Contact : gDTMF_Callee;
					}else if (gDTMF_IsTx) {
						pPrintStr = gDTMF_String;
					}
				}

				UI_PrintString(pPrintStr, 2, 0, 2 + (vfo_num * 3), 8);

				pPrintStr = "";
				if (!gDTMF_InputMode) {
					if (gDTMF_CallState == DTMF_CALL_STATE_CALL_OUT) {
						pPrintStr = (gDTMF_State == DTMF_STATE_CALL_OUT_RSP) ? "CALL OUT(RSP)" : "CALL OUT";
					} else if (gDTMF_CallState == DTMF_CALL_STATE_RECEIVED || gDTMF_CallState == DTMF_CALL_STATE_RECEIVED_STAY) {
						sprintf(String, "CALL FRM:%s", (DTMF_FindContact(gDTMF_Caller, Contact)) ? Contact : gDTMF_Caller);
						pPrintStr = String;
					} else if (gDTMF_IsTx) {
						pPrintStr = (gDTMF_State == DTMF_STATE_TX_SUCC) ? "DTMF TX(SUCC)" : "DTMF TX";
					}
				}
				else
#endif
				{
					sprintf(String, ">%s", gDTMF_InputBox);
					pPrintStr = String;
				}

				UI_PrintString(pPrintStr, 2, 0, 0 + (vfo_num * 3), 8);

				center_line = CENTER_LINE_IN_USE;
				continue;
			}

			// highlight the selected/used VFO with a marker
			if (isMainVFO)
				memcpy(p_line0 + 0, BITMAP_VFO_Default, sizeof(BITMAP_VFO_Default));
		}
		else // active TX VFO
		{	// highlight the selected/used VFO with a marker
			if (isMainVFO)
				memcpy(p_line0 + 0, BITMAP_VFO_Default, sizeof(BITMAP_VFO_Default));
			else
				memcpy(p_line0 + 0, BITMAP_VFO_NotDefault, sizeof(BITMAP_VFO_NotDefault));
		}

		if (gCurrentFunction == FUNCTION_TRANSMIT)
		{	// transmitting

#ifdef ENABLE_ALARM
			if (gAlarmState == ALARM_STATE_SITE_ALARM)
				mode = VFO_MODE_RX;
			else
#endif
			{
				if (activeTxVFO == vfo_num)
				{	// show the TX symbol
					mode = VFO_MODE_TX;
					UI_PrintStringSmallBold("TX", 14, 0, line);
				}
			}
		}
		else
		{	// receiving .. show the RX symbol
			mode = VFO_MODE_RX;
			if (FUNCTION_IsRx() && gEeprom.RX_VFO == vfo_num) {
				UI_PrintStringSmallBold("RX", 14, 0, line);
			}
		}

		if (IS_MR_CHANNEL(gEeprom.ScreenChannel[vfo_num]))
		{	// channel mode
			const unsigned int x = 2;
			const bool inputting = gInputBoxIndex != 0 && gEeprom.TX_VFO == vfo_num;
			if (!inputting)
				sprintf(String, "M%u", gEeprom.ScreenChannel[vfo_num] + 1);
			else
				sprintf(String, "M%.3s", INPUTBOX_GetAscii());  // show the input text
			UI_PrintStringSmallNormal(String, x, 0, line + 1);
		}
		else if (IS_FREQ_CHANNEL(gEeprom.ScreenChannel[vfo_num]))
		{	// frequency mode
			// show the frequency band number
			const unsigned int x = 2;
			char * buf = HUD_INFO(vfo_num).pRX->Frequency < _1GHz_in_KHz ? "" : "+";
			sprintf(String, "F%u%s", 1 + gEeprom.ScreenChannel[vfo_num] - FREQ_CHANNEL_FIRST, buf);
			UI_PrintStringSmallNormal(String, x, 0, line + 1);
		}
#ifdef ENABLE_NOAA
		else
		{
			if (gInputBoxIndex == 0 || gEeprom.TX_VFO != vfo_num)
			{	// channel number
				sprintf(String, "N%u", 1 + gEeprom.ScreenChannel[vfo_num] - NOAA_CHANNEL_FIRST);
			}
			else
			{	// user entering channel number
				sprintf(String, "N%u%u", '0' + gInputBox[0], '0' + gInputBox[1]);
			}
			UI_PrintStringSmallNormal(String, 7, 0, line + 1);
		}
#endif

		// ************

		enum VfoState_t state = VfoState[vfo_num];

#ifdef ENABLE_ALARM
		if (gCurrentFunction == FUNCTION_TRANSMIT && gAlarmState == ALARM_STATE_SITE_ALARM) {
			if (activeTxVFO == vfo_num)
				state = VFO_STATE_ALARM;
		}
#endif

		uint32_t frequency = HUD_INFO(vfo_num).pRX->Frequency;

		if (state != VFO_STATE_NORMAL)
		{
			if (state < ARRAY_SIZE(VfoStateStr))
				UI_PrintString(VfoStateStr[state], 31, 0, line, 8);
		}
		else if (gInputBoxIndex > 0 && IS_FREQ_CHANNEL(gEeprom.ScreenChannel[vfo_num]) && gEeprom.TX_VFO == vfo_num)
		{	// user entering a frequency
			const char * ascii = INPUTBOX_GetAscii();
			bool isGigaF = frequency>=_1GHz_in_KHz;
			sprintf(String, "%.*s.%.3s", 3 + isGigaF, ascii, ascii + 3 + isGigaF);
#ifdef ENABLE_BIG_FREQ
			if(!isGigaF) {
				// show the remaining 2 small frequency digits
				UI_PrintStringSmallNormal(String + 7, 113, 0, line + 1);
				String[7] = 0;
				// show the main large frequency digits
				UI_DisplayFrequency(String, 32, line, false);
			}
			else
#endif
			{
				// show the frequency in the main font
				UI_PrintString(String, 32, 0, line, 8);
			}

			continue;
		}
		else
		{
			if (gCurrentFunction == FUNCTION_TRANSMIT)
			{	// transmitting
				if (activeTxVFO == vfo_num)
					frequency = gEeprom.VfoInfo[vfo_num].pTX->Frequency;
			}

			if (IS_MR_CHANNEL(gEeprom.ScreenChannel[vfo_num]))
			{	// it's a channel

				// show the scan list assigment symbols
				const ChannelAttributes_t att = gMR_ChannelAttributes[gEeprom.ScreenChannel[vfo_num]];
				if (att.scanlist1)
					memcpy(p_line0 + 113, BITMAP_ScanList1, sizeof(BITMAP_ScanList1));
				if (att.scanlist2)
					memcpy(p_line0 + 120, BITMAP_ScanList2, sizeof(BITMAP_ScanList2));

				// compander symbol
#ifndef ENABLE_BIG_FREQ
				if (att.compander)
					memcpy(p_line0 + 120 + LCD_WIDTH, BITMAP_compand, sizeof(BITMAP_compand));
#else
				// TODO:  // find somewhere else to put the symbol
#endif

				switch (gEeprom.CHANNEL_DISPLAY_MODE)
				{
					case MDF_FREQUENCY:	// show the channel frequency
						sprintf(String, "%3u.%05u", frequency / 100000, frequency % 100000);
#ifdef ENABLE_BIG_FREQ
						if(frequency < _1GHz_in_KHz) {
							// show the remaining 2 small frequency digits
							UI_PrintStringSmallNormal(String + 7, 113, 0, line + 1);
							String[7] = 0;
							// show the main large frequency digits
							UI_DisplayFrequency(String, 32, line, false);
						}
						else
#endif
						{
							// show the frequency in the main font
							UI_PrintString(String, 32, 0, line, 8);
						}

						break;

					case MDF_CHANNEL:	// show the channel number
						sprintf(String, "CH-%03u", gEeprom.ScreenChannel[vfo_num] + 1);
						UI_PrintString(String, 32, 0, line, 8);
						break;

					case MDF_NAME:		// show the channel name
					case MDF_NAME_FREQ:	// show the channel name and frequency

						SETTINGS_FetchChannelName(String, gEeprom.ScreenChannel[vfo_num]);
						if (String[0] == 0)
						{	// no channel name, show the channel number instead
							sprintf(String, "CH-%03u", gEeprom.ScreenChannel[vfo_num] + 1);
						}

						if (gEeprom.CHANNEL_DISPLAY_MODE == MDF_NAME) {
							UI_PrintString(String, 32, 0, line, 8);
						}
						else {
							UI_PrintStringSmallBold(String, 32 + 4, 0, line);
							// show the channel frequency below the channel number/name
							sprintf(String, "%03u.%05u", frequency / 100000, frequency % 100000);
							UI_PrintStringSmallNormal(String, 32 + 4, 0, line + 1);
						}

						break;
				}
			}
			else
			{	// frequency mode
				sprintf(String, "%3u.%05u", frequency / 100000, frequency % 100000);

#ifdef ENABLE_BIG_FREQ
				if(frequency < _1GHz_in_KHz) {
					// show the remaining 2 small frequency digits
					UI_PrintStringSmallNormal(String + 7, 113, 0, line + 1);
					String[7] = 0;
					// show the main large frequency digits
					UI_DisplayFrequency(String, 32, line, false);
				}
				else
#endif
				{
					// show the frequency in the main font
					UI_PrintString(String, 32, 0, line, 8);
				}

				// show the channel symbols
				const ChannelAttributes_t att = gMR_ChannelAttributes[gEeprom.ScreenChannel[vfo_num]];
				if (att.compander)
#ifdef ENABLE_BIG_FREQ
					memcpy(p_line0 + 120, BITMAP_compand, sizeof(BITMAP_compand));
#else
					memcpy(p_line0 + 120 + LCD_WIDTH, BITMAP_compand, sizeof(BITMAP_compand));
#endif
			}
		}

		// ************

		{	// show the TX/RX level
			uint8_t Level = 0;

			if (mode == VFO_MODE_TX)
			{	// TX power level
				switch (gRxVfo->OUTPUT_POWER)
				{
					case OUTPUT_POWER_LOW:  Level = 2; break;
					case OUTPUT_POWER_MID:  Level = 4; break;
					case OUTPUT_POWER_HIGH: Level = 6; break;
				}
			}
			else
			if (mode == VFO_MODE_RX)
			{	// RX signal level
				#ifndef ENABLE_RSSI_BAR
					// bar graph
					if (gVFO_RSSI_bar_level[vfo_num] > 0)
						Level = gVFO_RSSI_bar_level[vfo_num];
				#endif
			}
			if(Level)
				DrawSmallAntennaAndBars(p_line1 + LCD_WIDTH, Level);
		}

		// ************

		String[0] = '\0';
		const VFO_Info_t *vfoInfo = &HUD_INFO(vfo_num);

		// show the modulation symbol
		const char * s = "";
		const ModulationMode_t mod = vfoInfo->Modulation;
		switch (mod){
			case MODULATION_FM: {
				const FREQ_Config_t *pConfig = (mode == VFO_MODE_TX) ? vfoInfo->pTX : vfoInfo->pRX;
				const unsigned int code_type = pConfig->CodeType;
				const char *code_list[] = {"", "CT", "DCS", "DCR"};
				if (code_type < ARRAY_SIZE(code_list))
					s = code_list[code_type];
				break;
			}
			default:
				s = gModulationStr[mod];
			break;
		}
		UI_PrintStringSmallNormal(s, LCD_WIDTH + 24, 0, line + 1);

		if (state == VFO_STATE_NORMAL || state == VFO_STATE_ALARM)
		{	// show the TX power
			const char pwr_list[][2] = {"L","M","H"};
			int i = vfoInfo->OUTPUT_POWER % 3;
			UI_PrintStringSmallNormal(pwr_list[i], LCD_WIDTH + 46, 0, line + 1);
		}

		if (vfoInfo->freq_config_RX.Frequency != vfoInfo->freq_config_TX.Frequency)
		{	// show the TX offset symbol
			const char dir_list[][2] = {"", "+", "-"};
			int i = vfoInfo->TX_OFFSET_FREQUENCY_DIRECTION % 3;
			UI_PrintStringSmallNormal(dir_list[i], LCD_WIDTH + 54, 0, line + 1);
		}

		// show the TX/RX reverse symbol
		if (vfoInfo->FrequencyReverse)
			UI_PrintStringSmallNormal("R", LCD_WIDTH + 62, 0, line + 1);

		if (vfoInfo->CHANNEL_BANDWIDTH == BANDWIDTH_NARROW)
			UI_PrintStringSmallNormal("N", LCD_WIDTH + 70, 0, line + 1);

#ifdef ENABLE_DTMF_CALLING
		// show the DTMF decoding symbol
		if (vfoInfo->DTMF_DECODING_ENABLE || gSetting_KILLED)
			UI_PrintStringSmallNormal("DTMF", LCD_WIDTH + 78, 0, line + 1);
#endif

		// show the audio scramble symbol
		if (vfoInfo->SCRAMBLING_TYPE > 0 && gSetting_ScrambleEnable)
			UI_PrintStringSmallNormal("SCR", LCD_WIDTH + 106, 0, line + 1);
#ifdef ENABLE_RX_CORNERS
		if (state == VFO_STATE_NORMAL && gCurrentFunction != FUNCTION_TRANSMIT &&
		    gEeprom.RX_VFO == vfo_num && g_SquelchLost && FUNCTION_IsRx())
			GFX_Corners(line);
#endif
	}
#endif

#ifdef ENABLE_AGC_SHOW_DATA
	center_line = CENTER_LINE_IN_USE;
	UI_MAIN_PrintAGC(false);
#endif

	if (center_line == CENTER_LINE_NONE)
	{	// we're free to use the middle line

		const bool rx = FUNCTION_IsRx();
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY)
		if (!rx)
			GFX_MeterReset();
#endif

#ifdef ENABLE_AUDIO_BAR
		if (gSetting_mic_bar && gCurrentFunction == FUNCTION_TRANSMIT) {
			center_line = CENTER_LINE_AUDIO_BAR;
			UI_DisplayAudioBar();
		}
		else
#endif

#if defined(ENABLE_AM_FIX) && defined(ENABLE_AM_FIX_SHOW_DATA)
		if (rx && HUD_INFO(gEeprom.RX_VFO).Modulation == MODULATION_AM && gSetting_AM_fix)
		{
			if (gScreenToDisplay != DISPLAY_MAIN
#ifdef ENABLE_DTMF_CALLING
				|| gDTMF_CallState != DTMF_CALL_STATE_NONE
#endif
				)
				return;

			center_line = CENTER_LINE_AM_FIX_DATA;
			AM_fix_print_data(gEeprom.RX_VFO, String);
			UI_PrintStringSmallNormal(String, 2, 0, LIVE_ROW);
		}
		else
#endif

#ifdef ENABLE_RSSI_BAR
		if (rx) {
			center_line = CENTER_LINE_RSSI;
			DisplayRSSIBar(false);
		}
		else
#endif
		if (rx || gCurrentFunction == FUNCTION_FOREGROUND || gCurrentFunction == FUNCTION_POWER_SAVE)
		{
			#if 1
				if (gSetting_live_DTMF_decoder && gDTMF_RX_live[0] != 0)
				{	// show live DTMF decode
					const unsigned int len = strlen(gDTMF_RX_live);
					const unsigned int idx = (len > (17 - 5)) ? len - (17 - 5) : 0;  // limit to last 'n' chars

					if (gScreenToDisplay != DISPLAY_MAIN
#ifdef ENABLE_DTMF_CALLING
						|| gDTMF_CallState != DTMF_CALL_STATE_NONE
#endif
						)
						return;

					center_line = CENTER_LINE_DTMF_DEC;

					sprintf(String, "DTMF %s", gDTMF_RX_live + idx);
					UI_PrintStringSmallNormal(String, 2, 0, LIVE_ROW);
				}
			#else
				if (gSetting_live_DTMF_decoder && gDTMF_RX_index > 0)
				{	// show live DTMF decode
					const unsigned int len = gDTMF_RX_index;
					const unsigned int idx = (len > (17 - 5)) ? len - (17 - 5) : 0;  // limit to last 'n' chars

					if (gScreenToDisplay != DISPLAY_MAIN ||
						gDTMF_CallState != DTMF_CALL_STATE_NONE)
						return;

					center_line = CENTER_LINE_DTMF_DEC;

					sprintf(String, "DTMF %s", gDTMF_RX_live + idx);
					UI_PrintStringSmallNormal(String, 2, 0, LIVE_ROW);
				}
			#endif

#ifdef ENABLE_SHOW_CHARGE_LEVEL
			else if (gChargingWithTypeC)
			{	// charging .. show the battery state
				if (gScreenToDisplay != DISPLAY_MAIN
#ifdef ENABLE_DTMF_CALLING
					|| gDTMF_CallState != DTMF_CALL_STATE_NONE
#endif
					)
					return;

				center_line = CENTER_LINE_CHARGE_DATA;

				sprintf(String, "Charge %u.%02uV %u%%",
					gBatteryVoltageAverage / 100, gBatteryVoltageAverage % 100,
					BATTERY_VoltsToPercent(gBatteryVoltageAverage));
				UI_PrintStringSmallNormal(String, 2, 0, LIVE_ROW);
			}
#endif
		}
	}

#ifdef ENABLE_HUD_MAIN
	if (center_line==CENTER_LINE_NONE && gCurrentFunction!=FUNCTION_TRANSMIT) {
		sprintf(String,"SQL %u",gEeprom.SQUELCH_LEVEL);
		HUD_Dial(String,(gEeprom.SQUELCH_LEVEL*13u+4)/9);
	}
#endif
	ST7565_BlitFullScreen();
}

// ***************************************************************************
