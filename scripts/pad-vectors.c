#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../src/xid.h"
int main(void){
    // The left stick reports descending evdev bounds on the RG350M.
    assert(scale_axis(2000,2000,1300,200)==-127);
    assert(scale_axis(1650,2000,1300,200)==0);
    assert(scale_axis(1300,2000,1300,200)==127);
    assert(scale_axis(500,500,2800,200)==-127);
    assert(scale_axis(1687,500,2800,200)==0);
    assert(scale_axis(2800,500,2800,200)==127);
    uint8_t b[64];
    const int index[]={4,5,6,7,9,8,10,11};
    const int digital[]={32,16,64,128,1,2,4,8};
    for(int i=0;i<16;i++) {
        xid_encode((struct report){.buttons=1u<<i},b);
        assert(b[0]==0 && b[1]==20 && b[3]==0);
        assert(b[2]==(i<8?0:digital[i-8]));
        for(int j=4;j<12;j++)assert(b[j]==((i<8&&j==index[i])?255:0));
    }
    struct report r={.axis={127,127,-127,-127}};
    xid_encode(r,b);
    const uint8_t expected[]={255,127,0,128,0,128,255,127};
    assert(!memcmp(b+12,expected,sizeof expected));
    assert(xid_reply(0xc1,6,0x4200,80,r,b)==41 && b[2]==41);
    assert(xid_reply(0xc1,6,0x4200,16,r,b)==16 && b[1]==0x42);
    assert(xid_reply(0xc1,6,0x4200,6,r,b)==6 && b[0]==18);
    assert(xid_reply(0xc1,1,0x100,20,r,b)==20 && b[1]==20);
    assert(xid_reply(0xc1,1,0x200,6,r,b)==6 && b[1]==6);
    assert(xid_reply(0xc1,1,0x201,6,r,b)==0);
    // GET_REPORT returns live input, even immediately after a capability probe.
    for(int len=1;len<=64;len++){
        assert(xid_reply(0xc1,1,0x100,20,r,b)==20 && b[2]==255);
        int n=len<20?len:20;
        assert(xid_reply(0xa1,1,0x100,len,(struct report){0},b)==(size_t)n);
        assert(!memcmp(b,(uint8_t[20]){0,20},n));
    }
    puts("All 16 mappings, four axis extrema and XID probes passed.");
}
