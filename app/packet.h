// Derived from K5-APRS (https://github.com/nsnw/uv-k5-aprs), Copyright 2026 Andy Smith (VE6LY).
// Apache-2.0. WDGWARS changes: bounded UI frame, NRZI sink, shared host encoder.
#pragma once
#include "app/ax25.h"
#include "external/printf/printf.h"
#include <string.h>

// Six padded characters, reserved bits, SSID. Only the destination has C set.
static void address(uint8_t *p,const char *s,unsigned ssid)
{
    for (unsigned i=0;i<6;i++) p[i]=(*s && *s!='-' ? *s++ : ' ')<<1;
    p[6]=0x60|(ssid<<1);
}

#define APRS_TOCALL "APZWDG"
_Static_assert(sizeof(APRS_TOCALL)==7, "APRS TOCALL must be six bytes");
static unsigned header(uint8_t *p,const char *call,unsigned ssid,unsigned path)
{
    address(p,APRS_TOCALL,0);
    p[6]|=128;
    address(p+7,call,ssid);
    if (path) address(p+14,"WIDE1",1);
    if (path==2) address(p+21,"WIDE2",1);
    unsigned n=14+7*path;
    p[n-1]|=1;
    p[n++]=3; p[n++]=0xf0;
    return n;
}

// true = mark. Flags bypass stuffing, run length spans octets and both FCS bytes.
static bool emit(uint8_t *p,unsigned n,unsigned delay10,bool (*sink)(bool))
{
    uint16_t crc=AX25_Crc(p,n);
    p[n++]=crc; p[n++]=crc>>8;
    unsigned lead=(delay10*3+1)/2,ones=0;
    bool mark=true;
    for (int i=-(int)lead;i<(int)n+3;i++) {
        bool data=(unsigned)i<n;
        unsigned v=data?p[i]:0x7e;
        for (int j=0;j<8;j++,v>>=1) {
            if (!(v&1)) { mark=!mark; ones=0; }
            if (!sink(mark)) return false;
            if (data && (v&1) && ++ones==5) {
                mark=!mark;
                if (!sink(mark)) return false;
                ones=0;
            }
        }
    }
    return true;
}

// A numbered message has a maximum of 81 information bytes.
static unsigned messageInfo(uint8_t *p,const char *to,const char *text,const char *id,bool ack)
{
    return sprintf((char *)p,":%-9s:%s%s%s",to,text,ack?"":"{",id);
}

// DDMM.mmN/DDDMM.mmE. Only fixed ASCII digits, no float conversion.
static bool positionOK(const char *p)
{
    if (!p[0]) return true;
    if (p[8]!='/') return false;
    if ((p[7]!='N' && p[7]!='S') || (p[17]!='E' && p[17]!='W')) return false;
    for (unsigned i=0;i<17;i++) {
        if (i==7 || i==8) continue;
        if (i==4 || i==14) { if (p[i]!='.') return false; }
        else if ((unsigned)(p[i]-'0')>9) return false;
    }
    return p[2]<'6' && p[12]<'6' && memcmp(p,"9000.00",7)<=0 &&
           memcmp(p+9,"18000.00",8)<=0;
}

static unsigned beaconInfo(uint8_t *p,const char *pos,const char *symbol,const char *status)
{
    unsigned n=1;
    p[0]='>';
    if (*pos) {
        p[0]='=';   // position without timestamp, station can receive messages
        memcpy(p+1,pos,18);
        p[9]=symbol[0];
        p[19]=symbol[1];
        n=20;
    }
    for (unsigned j=0;j<24 && status[j];j++) p[n++]=status[j];
    return n;
}
