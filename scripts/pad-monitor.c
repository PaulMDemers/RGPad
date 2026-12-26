// macOS USB report monitor, restricted to Adam's gamepad interface.
#include <IOKit/hid/IOHIDManager.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned count, changes;
static uint8_t last[6];
static void input(void *ctx, IOReturn result, void *sender, IOHIDReportType type,
                  uint32_t id, uint8_t *r, CFIndex len) {
    if (result || len != 6 || type != kIOHIDReportTypeInput) return;
    if (!count++ || memcmp(last,r,6)) {
        ++changes;
        memcpy(last,r,6);
        printf("buttons %02x%02x   L %4d %4d   R %4d %4d\n",r[1],r[0],
               (int8_t)r[2],(int8_t)r[3],(int8_t)r[4],(int8_t)r[5]);
        fflush(stdout);
    }
}
int main(int argc,char **argv) {
    IOHIDManagerRef m=IOHIDManagerCreate(NULL,0);
    CFMutableDictionaryRef match=CFDictionaryCreateMutable(NULL,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    CFStringRef keys[]={CFSTR("VendorID"),CFSTR("ProductID"),CFSTR("PrimaryUsagePage"),CFSTR("PrimaryUsage")};
    int vals[]={0x49f,0x505a,1,5};
    for(int i=0;i<4;i++){
        CFNumberRef n=CFNumberCreate(NULL,kCFNumberIntType,&vals[i]);
        CFDictionarySetValue(match,keys[i],n); CFRelease(n);
    }
    IOHIDManagerSetDeviceMatching(m,match);
    CFRelease(match);
    IOHIDManagerRegisterInputReportCallback(m,input,NULL);
    IOHIDManagerScheduleWithRunLoop(m,CFRunLoopGetCurrent(),kCFRunLoopDefaultMode);
    IOReturn rc=IOHIDManagerOpen(m,0);
    if(rc){fprintf(stderr,"HID open failed %x\n",rc);return 1;}
    CFRunLoopRunInMode(kCFRunLoopDefaultMode,argc>1?atof(argv[1]):15,0);
    IOHIDManagerClose(m,0); CFRelease(m);
    printf("%u USB reports, %u states including initial\n",count,changes);
    return count?0:1;
}
