// Direct macOS host test. Run only with the RG350M in Xbox mode.
#include <libusb.h>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include <time.h>
#include "../src/xid.h"

static int iteration;
#define check(n) check_at((n),__LINE__)
static void check_at(int n,int line) {
    if(n<0) { fprintf(stderr,"line %d, iteration %d: %s\n",line,iteration,libusb_error_name(n)); exit(1); }
}
// Validate the encoding without assuming that the controls are released.
// A valid state may change between any two USB transactions.
static struct {
    int low[4],high[4],changes,malformed;
    unsigned digital,pressure;
    uint8_t last[20];
} live;
static int valid_axis[65536];
static void init_axes(void){
    for(int a=-127;a<=127;a++)
        valid_axis[(uint16_t)(a*(a<0?32768:32767)/127)]=1;
}
static int observe(const uint8_t *data,int n,const char *kind){
    int bad=n!=20 || data[0] || data[1]!=20 || data[3];
    int16_t values[4]={0};
    if(!bad){
        for(int i=0;i<8;i++)if(data[4+i]!=0 && data[4+i]!=255)bad=1;
        for(int i=0;i<4;i++){
            uint16_t v=data[12+i*2]|(data[13+i*2]<<8);
            if(!valid_axis[v])bad=1;
            values[i]=(int16_t)v;
        }
    }
    if(bad){
        if(++live.malformed<=10)fprintf(stderr,"Malformed %s at iteration %d length %d\n",kind,iteration,n);
        return 1;
    }
    for(int i=0;i<4;i++){
        if(!live.changes || values[i]<live.low[i])live.low[i]=values[i];
        if(!live.changes || values[i]>live.high[i])live.high[i]=values[i];
    }
    live.digital|=data[2];
    for(int i=0;i<8;i++)if(data[4+i])live.pressure|=1u<<i;
    if(memcmp(live.last,data,20)){
        live.changes++;
        memcpy(live.last,data,20);
    }
    return 0;
}
static void coverage(void){
    printf("States=%d buttons=%d/16 digital=%02x pressure=%02x",live.changes,
           __builtin_popcount(live.digital)+__builtin_popcount(live.pressure),live.digital,live.pressure);
    for(int i=0;i<4;i++)printf(" %s=[%d,%d]",(const char *[]){"LX","LY","RX","RY"}[i],live.low[i],live.high[i]);
    puts("");
}

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IOLBF,0);
    int seconds=0;
    int human=argc==3 && !strcmp(argv[1],"--live");
    if(human)init_axes();
    if(human || (argc==3 && !strcmp(argv[1],"--stress"))){
        seconds=atoi(argv[2]);
        if(seconds<1 || seconds>86400)return 2;
    }
    libusb_context *ctx=NULL;
    check(libusb_init(&ctx));
    libusb_device_handle *h=libusb_open_device_with_vid_pid(ctx,0x045e,0x0202);
    if(!h){fprintf(stderr,"Duke not found\n");return 1;}
    libusb_device *d=libusb_get_device(h);
    struct libusb_config_descriptor *c=NULL;
    check(libusb_get_active_config_descriptor(d,&c));
    const struct libusb_interface_descriptor *i=c->interface[0].altsetting;
    printf("Speed %d, %d interfaces, class %02x/%02x, %d endpoints\n",libusb_get_device_speed(d),c->bNumInterfaces,i->bInterfaceClass,i->bInterfaceSubClass,i->bNumEndpoints);
    assert(c->bNumInterfaces==1 && i->bInterfaceClass==0x58 && i->bInterfaceSubClass==0x42 && i->bNumEndpoints==2);
    if(argc==2 && !strcmp(argv[1],"--reset")){
        check(libusb_reset_device(h));
        libusb_free_config_descriptor(c);libusb_close(h);libusb_exit(ctx);
        return 0;
    }
    check(libusb_claim_interface(h,0));
    uint8_t data[80], expected[64];
    const int requests[][3]={{6,0x4200,6},{6,0x4200,80},{6,0x4200,16},{1,0x100,20},{1,0x200,6}};
    for(int j=0;j<5;j++){
        const int *q=requests[j];
        int n=libusb_control_transfer(h,0xc1,q[0],q[1],0,data,q[2],1200);
        check(n);
        int want=xid_reply(0xc1,q[0],q[1],q[2],(struct report){0},expected);
        printf("Probe %d returned %d bytes\n",j,n);
        assert(n==want && !memcmp(data,expected,n));
    }
    int n=libusb_control_transfer(h,0xa1,1,0x100,0,data,20,1200);
    check(n); assert(n==20 && data[0]==0 && data[1]==20);
    n=libusb_control_transfer(h,0xa1,1,0x100,0,data,32,1200);
    check(n); assert(n==20 && data[0]==0 && data[1]==20);
    uint8_t motors[6]={0,6,0,0,0,0};
    n=libusb_control_transfer(h,0x21,9,0x200,0,motors,6,1200);
    check(n); assert(n==6);
    for(int j=0;j<2;j++){
        uint8_t ep=i->endpoint[j].bEndpointAddress;
        if(ep&0x80){
            check(libusb_interrupt_transfer(h,ep,data,32,&n,1200));
            assert(n==20 && data[0]==0 && data[1]==20);
        }else{
            check(libusb_interrupt_transfer(h,ep,motors,6,&n,1200));
            assert(n==6);
        }
        printf("Endpoint %02x transferred %d bytes\n",ep,n);
    }
    if(seconds || (argc==2 && !strcmp(argv[1],"--idle"))){
        const uint8_t neutral[20]={0,20};
        uint8_t ep=i->endpoint[0].bEndpointAddress;
        if(!(ep&0x80))ep=i->endpoint[1].bEndpointAddress;
        uint8_t out=i->endpoint[0].bEndpointAddress ^ i->endpoint[1].bEndpointAddress ^ ep;
        unsigned unexpected=0,reads=0,controls=0,writes=0;
        uint64_t start=clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW),next=10;
        for(int k=0;;k++){
            double elapsed=(clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)-start)*1e-9;
            if(elapsed>=next || (seconds?elapsed>=seconds:k>=1250)){
                printf("%.2fs IN=%u GET_REPORT=%u OUT=%u unexpected=%u\n",
                       elapsed,reads,controls,writes,unexpected);
                if(human)coverage();
                next+=10;
            }
            if(seconds?elapsed>=seconds:k>=1250)break;
            iteration=k;
            if(k%25==0){
                n=libusb_control_transfer(h,0xc1,1,0x100,0,data,20,1200);
                check(n); assert(n==20 && data[2]==255);
                n=libusb_control_transfer(h,0xa1,1,0x100,0,data,32,1200);
                check(n); assert(n==20);
                controls++;
                if(human?observe(data,n,"control"):memcmp(data,neutral,20)!=0)unexpected++;
                if(seconds){
                    check(libusb_interrupt_transfer(h,out,motors,6,&n,1200));
                    if(n!=6)unexpected++;
                    writes++;
                }
            }
            check(libusb_interrupt_transfer(h,ep,data,32,&n,1200));
            reads++;
            if(human?observe(data,n,"interrupt"):(n!=20 || memcmp(data,neutral,20)))unexpected++;
        }

        if(unexpected)return 1;
    }
    libusb_release_interface(h,0); libusb_free_config_descriptor(c); libusb_close(h); libusb_exit(ctx);
    puts("XID host checks passed");
}
