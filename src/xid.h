// Protocol adapted from Paul Demers' RP2040-OGXbox-Controller (MIT, see LICENSE-XID).
#ifndef RG_XID_H
#define RG_XID_H
#include "report.h"
#include <string.h>
#include <stddef.h>

static const uint8_t xid_desc[]={16,0x42,0,1,1,1,20,6,255,255,255,255,255,255,255,255};
static const uint8_t xid_prefix[]={18,1,0x10,1,0,0};
static const uint8_t xid_probe[]={
    9,2,41,0,1,1,0,0x80,50, 9,4,0,0,2,3,0,0,0,
    9,0x21,0x10,1,0,1,0x22,0x65,0,
    7,5,0x81,3,64,0,4, 7,5,2,3,64,0,4
};
static const uint8_t xid_inputs[]={
    0,20,255,0,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255
};
static const uint8_t xid_outputs[]={0,6,255,255,255,255};

static void xid_encode(struct report r, uint8_t out[20]) {
    unsigned b=r.buttons;
    out[0]=0; out[1]=20; out[3]=0;
    out[2]=(b>>12) | ((b>>5)&16) | ((b>>3)&32) | ((b>>4)&192);
    // A, B, X, Y, Black (R1), White (L1), LT, RT.
    const int map[]={0,1,2,3,5,4,6,7};
    for(int i=0;i<8;i++) out[4+i]=(b&(1u<<map[i]))?255:0;
    for(int i=0;i<4;i++){
        int v=r.axis[i]*(i%2?-1:1);
        uint16_t w=(uint16_t)(v*(v<0?32768:32767)/127);
        out[12+2*i]=w&255;
        out[13+2*i]=w>>8;
    }
}

static size_t xid_reply(unsigned type,unsigned req,unsigned value,unsigned length,
                        struct report r,uint8_t out[64]) {
    const uint8_t *d=NULL;
    size_t n=0;
#define REPLY(a) do {d=(a);n=sizeof(a);} while(0)
    if(type==0xc1 && req==6 && value==0x4200){
        if(length==6) REPLY(xid_prefix);
        else if(length==80) REPLY(xid_probe);
        else REPLY(xid_desc);
    } else if(type==0xc1 && req==1 && value==0x100) REPLY(xid_inputs);
    else if(type==0xc1 && req==1 && value==0x200) REPLY(xid_outputs);
    else if(type==0xa1 && req==1 && value==0x100){
        xid_encode(r,out); n=20;
    }
#undef REPLY
    if(n>length) n=length;
    if(d) memcpy(out,d,n);
    return n;
}
#endif
