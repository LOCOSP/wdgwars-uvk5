#ifndef APP_STREAM_H
#define APP_STREAM_H
#include "radio.h"
extern uint8_t STREAM_Mask;
#ifdef ENABLE_APRS_RX
extern char STREAM_Block[230];
#endif
bool STREAM_Ready(void);
void STREAM_Pump(void);
void STREAM_Tick(void);
void STREAM_Key(void);
void STREAM_Squelch(void);
void STREAM_Command(uint16_t id, const uint8_t *data);
VFO_Info_t *STREAM_View(unsigned vfo);
bool STREAM_Spectrum(void);
#endif
