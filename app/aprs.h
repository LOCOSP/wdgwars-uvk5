#ifndef APP_APRS_H
#define APP_APRS_H
#ifdef ENABLE_APRS_RX
#include <stdbool.h>
#include <stdint.h>
#include "driver/keyboard.h"

enum { APRS_STATIONS=6, APRS_MAIL=4, APRS_PAGE=90 };
typedef struct {
    char call[10];
    uint16_t minute;
    uint8_t bytes, digi;
} AprsStation;
extern AprsStation aprsStations[APRS_STATIONS];
extern char aprsMail[APRS_MAIL][78], aprsCall[10];
extern uint32_t aprsFrequency;
extern uint16_t aprsPackets, aprsMinute;
extern uint8_t aprsUnread, aprsCursor, aprsPage;
extern bool gAprsActive, aprsInbox, aprsDetail;
#ifdef ENABLE_APRS_DEBUG
extern bool gAprsIsolate;
#endif
#ifdef ENABLE_APRS_TX
void APRS_TxTick(void);
void APRS_Local(void);
enum { TX_LIST, TX_TO, TX_BODY, TX_CONFIRM, TX_MENU, TX_EDIT, TX_BEACON };
typedef struct {
    char field[68], to[10];
    const char *notice;
    uint8_t page, item;
} AprsPanel;
enum { APSET_ID, APSET_FREQ10, APSET_SYMBOL, APSET_STATUS_TEXT, APSET_PATH, APSET_PERIOD, APSET_POSITION, APSET_DELAY, APSET_ITEMS };
extern const char *const aprsLabels[APSET_ITEMS];
extern AprsPanel panel;
#endif
void APRS_Init(void);
void APRS_Edit(KEY_Code_t key);
bool APRS_Enable(bool on);
void APRS_ConfigureChip(void);
void APRS_OnInterrupt(uint16_t status);
void APRS_HalfSecond(void);
void APRS_Key(KEY_Code_t key);
const char *APRS_Text(void);
void UI_Aprs(void);
void UI_AprsStatus(void);
#endif
#endif
