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
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY) || defined(ENABLE_RSSI_HUD) || defined(ENABLE_RX_CORNERS)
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
#include "ui/menu.h"
#include "font.h"
#define HUD_VIEW(i) (&HUD_INFO(i))
#define LIVE_ROW 6
#else
#define LIVE_ROW 3
#endif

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
// Rows 0..3 primary, 4..5 companion, 6 live instrument. No alternate LCD buffer.
static void HUD_Invert(uint8_t *p, unsigned n)
{
	while (n--) *p++ ^= 0xff;
}

// The spectrum build already carries a 3x5 alphabet. Give telemetry one pixel
// of vertical breathing room on each side. Other builds use the normal font.
static void HUD_Small(const char *text, unsigned x, unsigned row)
{
#ifdef ENABLE_SPECTRUM
	while (*text && x+3<=128) {
		const unsigned c=(uint8_t)*text++;
		if (c>=32 && c<128)
			for (unsigned j=0;j<3;j++)
				gFrameBuffer[row][x+j]=gFont3x5[c-32][j]<<1;
		x+=4;
	}
#else
	UI_PrintStringSmallNormal(text,x,0,row);
#endif
}

static void HUD_Vfo(unsigned i, bool primary, char *s)
{
	const unsigned row = primary ? 0 : 4;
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
	const char id = 'A'+i;
	if (input && mr)
		sprintf(s,"%c M%.3s",id,INPUTBOX_GetAscii());
	else if (mr)
		sprintf(s,"%c M%03u",id,ch+1);
#ifdef ENABLE_NOAA
	else if (input && IS_NOAA_CHANNEL(ch))
		sprintf(s,"%c N%.2s",id,INPUTBOX_GetAscii());
	else if (IS_NOAA_CHANNEL(ch))
		sprintf(s,"%c N%u",id,ch-NOAA_CHANNEL_FIRST+1);
#endif
	else
		sprintf(s,"%c F%u%s",id,v->Band+1u,f>=_1GHz_in_KHz?"+":"");
	UI_PrintStringSmallNormal(s,1,0,row);
	HUD_Invert(head,11);
	head[11]=0x3e;
	head[12]=i==gEeprom.TX_VFO ? 0x1c : 0;
	head[44]=0x2a;
	if (mr) {
		const ChannelAttributes_t att = gMR_ChannelAttributes[ch];
		if (att.scanlist1) memcpy(head+116,BITMAP_ScanList1,6);
		if (att.scanlist2) memcpy(head+122,BITMAP_ScanList2,6);
	}
	if (primary) {
		if (mr && v->Name[0]) {
			sprintf(s,"%.10s",v->Name);
			UI_PrintStringSmallNormal(s,46,0,0);
		} else {
			for (unsigned x=50;x<114;x+=4) head[x]=x%16==2 ? 0x3e : 0x08;
		}
	}
	const char *error = state && state<ARRAY_SIZE(VfoStateStr) ? VfoStateStr[state] : NULL;
	if (input && IS_FREQ_CHANNEL(ch)) {
		int before=3+(f>=_1GHz_in_KHz);
		const char *a=INPUTBOX_GetAscii();
		sprintf(s,"%.*s.%.3s",before,a,a+before);
	} else {
		sprintf(s,"%3u.%05u",f/100000,f%100000);
	}
	if (!primary) {
		UI_PrintStringSmallNormal(error ? error : s,46,0,row);
		if (gEeprom.DUAL_WATCH != DUAL_WATCH_OFF && (gDualWatchActive || i==gEeprom.RX_VFO))
			head[13]=0x7e;
	} else {
		if (error)
			UI_PrintString(error,6,0,1,8);
		else if (f>=_1GHz_in_KHz)
			UI_PrintString(s,7,0,1,9);
		else {
			UI_PrintStringSmallNormal(s+7,85,0,2);
			s[7]=0;
			UI_DisplayFrequency(s,4,1,false);
		}
		UI_PrintStringSmallNormal(tx?"TX":rx?"RX":input?"IN":"--",107,0,1);
#ifdef ENABLE_SPECTRUM
		HUD_Small(gSubMenu_TXP[power],106,2);
#else
		UI_PrintStringSmallNormal(gSubMenu_TXP[power],99,128,2);
#endif
		HUD_Invert(gFrameBuffer[1]+101,26);
		gFrameBuffer[1][100]=0x7e;
		gFrameBuffer[1][0]=0xfc; gFrameBuffer[1][1]=2; gFrameBuffer[1][2]=1;
		gFrameBuffer[2][0]=0x3f; gFrameBuffer[2][1]=0x40; gFrameBuffer[2][2]=0x80;
#ifdef ENABLE_RX_CORNERS
		if (rx && g_SquelchLost && !error) {
			gFrameBuffer[1][3]=gFrameBuffer[2][3]=0x81;
			gFrameBuffer[1][127]=gFrameBuffer[2][127]=0xff;
		}
#endif
	}
	const unsigned meta = primary ? 3 : 5;
	HUD_Small(gModulationStr[v->Modulation],3,meta);
#ifdef ENABLE_SPECTRUM
	HUD_Small(v->CHANNEL_BANDWIDTH ? "NAR":"WID",20,meta);
#else
	HUD_Small(v->CHANNEL_BANDWIDTH ? "N":"W",23,meta);
#endif
	s[0]='-'; s[1]=0;
	if (v->Modulation==MODULATION_FM) {
		if (cfg->CodeType==CODE_TYPE_CONTINUOUS_TONE && cfg->Code<ARRAY_SIZE(CTCSS_Options)) {
			unsigned tone=CTCSS_Options[cfg->Code];
			sprintf(s,"%u.%u",tone/10,tone%10);
		} else if ((cfg->CodeType==CODE_TYPE_DIGITAL || cfg->CodeType==CODE_TYPE_REVERSE_DIGITAL)
		           && cfg->Code<ARRAY_SIZE(DCS_Options))
			sprintf(s,"D%03o%c",DCS_Options[cfg->Code] & 0777u,cfg->CodeType==CODE_TYPE_DIGITAL?'N':'I');
	}
#ifdef ENABLE_SPECTRUM
	HUD_Small(s,44,meta);
#else
	HUD_Small(s,33,meta);
#endif
	const unsigned dir=v->TX_OFFSET_FREQUENCY_DIRECTION;
	sprintf(s,"%c%c%c%c%c%c", "LMH"[power],
	        dir<3 && v->TX_OFFSET_FREQUENCY ? " +-"[dir]:' ',
	        v->FrequencyReverse?'R':' ', v->Compander?'C':' ',
#ifdef ENABLE_DTMF_CALLING
	        (v->DTMF_DECODING_ENABLE || gSetting_KILLED)?'D':' ',
#else
	        ' ',
#endif
	        v->SCRAMBLING_TYPE && gSetting_ScrambleEnable?'S':' ');
	HUD_Small(s,83,meta);
#ifdef ENABLE_SPECTRUM
	uint8_t *rail=gFrameBuffer[meta];
	rail[37]=rail[75]=0x3e;
	for (unsigned x=110;x<127;x+=3) rail[x]=x&1 ? 0x14:0x08;
	if (primary) for (unsigned x=0;x<128;x++) rail[x]^=0x7f;
#else
	gFrameBuffer[meta][31]=gFrameBuffer[meta][74]=0x55;
#endif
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
#if defined(ENABLE_AUDIO_BAR) || (defined(ENABLE_RSSI_BAR) && !defined(ENABLE_RSSI_HISTORY) && !defined(ENABLE_RSSI_HUD))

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

		const unsigned int line      = LIVE_ROW;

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

		uint8_t *p_line = gFrameBuffer[line];
		memset(p_line, 0, LCD_WIDTH);

#ifdef ENABLE_HUD_MAIN
		UI_PrintStringSmallNormal("MIC",1,0,line);
		UI_PrintStringSmallNormal(gSubMenu_TXP[gCurrentVfo->OUTPUT_POWER%3],26,0,line);
#endif
		DrawLevelBar(62, line, bars);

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

	const unsigned int txt_width    = 7 * 8;                 // 8 text chars
	const unsigned int bar_x        = 2 + txt_width + 4;     // X coord of bar graph

	const unsigned int line         = LIVE_ROW;
	uint8_t           *p_line        = gFrameBuffer[line];
	char               str[16];

#if !defined(ENABLE_HUD_MAIN) || !defined(ENABLE_SPECTRUM)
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

	if (now)
		memset(p_line, 0, LCD_WIDTH);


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

#if defined(ENABLE_HUD_MAIN) && defined(ENABLE_SPECTRUM)
	sprintf(str,"%4d",rssi_dBm);
	UI_PrintStringSmallNormal(str,0,0,line);
	HUD_Small("dBm",29,line);
	if (overS9Bars)
		sprintf(str,"S9+%u",overS9dBm);
	else
		sprintf(str,"S%u",s_level);
	HUD_Small(str,42,line);
#else
	if(overS9Bars == 0) {
		sprintf(str, "% 4d S%d", rssi_dBm, s_level);
	}
	else {
		sprintf(str, "% 4d  %2d", rssi_dBm, overS9dBm);
		memcpy(p_line + 2 + 7*5, &plus, ARRAY_SIZE(plus));
	}

	UI_PrintStringSmallNormal(str, 2, 0, line);
#endif
#if !defined(ENABLE_RSSI_HISTORY) && !defined(ENABLE_RSSI_HUD)
	DrawLevelBar(bar_x, line, s_level + overS9Bars);
#endif
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY) || defined(ENABLE_RSSI_HUD)
	GFX_Meter(p_line + bar_x, s_level + overS9Bars, now,
	          gRxVfo->pRX->Frequency, gEeprom.RX_VFO);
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
	HUD_Vfo(active,true,String);
	do {
#ifdef ENABLE_SCAN_RANGES
		if (gScanRangeStart) {
			for (unsigned r=0;r<2;r++) {
				unsigned f=r ? gScanRangeStop : gScanRangeStart;
				sprintf(String,"%s %3u.%05u", r?"END":"SCN",f/100000,f%100000);
				UI_PrintStringSmallNormal(String,3,0,4+r);
			}
			break;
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

			UI_PrintStringSmallNormal(pPrintStr, 1, 0, 5);

			pPrintStr = "";
			if (!gDTMF_InputMode) {
				if (gDTMF_CallState == DTMF_CALL_STATE_CALL_OUT) {
					pPrintStr = (gDTMF_State == DTMF_STATE_CALL_OUT_RSP) ? "CALL OUT(RSP)" : "CALL OUT";
				} else if (gDTMF_CallState == DTMF_CALL_STATE_RECEIVED || gDTMF_CallState == DTMF_CALL_STATE_RECEIVED_STAY) {
					sprintf(String, "CALL FRM:%.9s", (DTMF_FindContact(gDTMF_Caller, Contact)) ? Contact : gDTMF_Caller);
					pPrintStr = String;
				} else if (gDTMF_IsTx) {
					pPrintStr = (gDTMF_State == DTMF_STATE_TX_SUCC) ? "DTMF TX(SUCC)" : "DTMF TX";
				}
			}
			else
#endif
			{
				sprintf(String, ">%.16s", gDTMF_InputBox);
				pPrintStr = String;
			}

			UI_PrintStringSmallNormal(pPrintStr, 1, 0, 4);

			center_line = CENTER_LINE_IN_USE;
			break;
		}

		HUD_Vfo(!active,false,String);
	} while (0);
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
	if (center_line==CENTER_LINE_NONE) {
		UI_PrintStringSmallNormal(gCurrentFunction==FUNCTION_TRANSMIT ? "TX" : "RSSI  --",1,0,6);
		for (unsigned x=62;x<127;x+=5) gFrameBuffer[6][x]= (x-62)%15 ? 0x40:0x70;
	}
#endif
	ST7565_BlitFullScreen();
}

// ***************************************************************************
