#ifndef WDG_GFX_H
#define WDG_GFX_H
#include <stdbool.h>
#include <stdint.h>

#if defined(ENABLE_HUD_MAIN) || defined(ENABLE_HUD_MENU) || defined(ENABLE_BOOT_LOGO) || defined(ENABLE_HUD_APRS)
void GFX_Slashes(uint8_t *slot, unsigned count);
#endif
#if defined(ENABLE_HUD_MAIN) || defined(ENABLE_HUD_APRS) || defined(ENABLE_BOOT_LOGO)
void GFX_Frame(void);
void GFX_Foot(void);
#endif
#if defined(ENABLE_HUD_MAIN) && defined(ENABLE_HUD_STATUS)
extern uint8_t gHudSignal;
#endif
#if defined(ENABLE_HUD_MENU) || defined(ENABLE_HUD_APRS)
void GFX_Select(unsigned row, unsigned width);
void GFX_Pointer(uint8_t *slot);
#endif
#if defined(ENABLE_BOOT_LOGO) || defined(ENABLE_BOOT_GRID)
void GFX_BootBegin(uint8_t remaining);
#ifdef ENABLE_BOOT_ANIM
void GFX_BootTick(uint8_t remaining);
#endif
#endif
#if defined(ENABLE_RSSI_PEAK) || defined(ENABLE_RSSI_HISTORY) || defined(ENABLE_RSSI_HUD)
void GFX_MeterReset(void);
void GFX_Meter(uint8_t *p, uint8_t level, bool sample, uint32_t frequency, uint8_t vfo);
#endif
#ifdef ENABLE_RX_CORNERS
void GFX_Corners(unsigned line);
#endif
#ifdef ENABLE_RX_FLASH
void GFX_Edge(uint8_t *slot, bool rx);
#endif
#ifdef ENABLE_SCAN_PULSE
void GFX_Scan(uint8_t *slot);
#endif
#ifdef ENABLE_USB_PULSE
void GFX_Usb(uint8_t *slot);
#endif
#endif
