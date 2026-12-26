#import <Cocoa/Cocoa.h>
#import <IOKit/hid/IOHIDManager.h>
#include <assert.h>

enum { navy=0x000a32, ink=0x060e28, shell=0x18264a, rim=0x405579,
       paper=0xfff4db, mint=0x54f5b8, gold=0xffca28, dim=0xb4c6e3 };
static NSColor *color(int c) {
    return [NSColor colorWithSRGBRed:(c>>16)/255. green:((c>>8)&255)/255. blue:(c&255)/255. alpha:1];
}
static void box(float x,float y,float w,float h,float radius,int c) {
    [color(c) setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x-w/2,y-h/2,w,h)
                                    xRadius:radius yRadius:radius] fill];
}
static void label(NSString *s,float x,float y,int size,int c) {
    NSDictionary *style=@{NSFontAttributeName:[NSFont monospacedDigitSystemFontOfSize:size weight:NSFontWeightBold],
                          NSForegroundColorAttributeName:color(c)};
    NSSize d=[s sizeWithAttributes:style];
    [s drawAtPoint:NSMakePoint(round(x-d.width/2),round(y-d.height/2)) withAttributes:style];
}

@interface PadView : NSView {
@public
    IOHIDDeviceRef device;
    BOOL failed;
    unsigned down,seen;
    int8_t axes[4];
    NSImage *logo;
}
@end

// The manager delivers all three callbacks on the main run loop.
static void attached(void *ctx, IOReturn result, void *sender, IOHIDDeviceRef dev) {
    PadView *v=(__bridge PadView *)ctx;
    if(result || v->device)return;
    v->device=dev;
    v.needsDisplay=YES;
}
static void detached(void *ctx, IOReturn result, void *sender, IOHIDDeviceRef dev) {
    PadView *v=(__bridge PadView *)ctx;
    if(dev!=v->device)return;
    v->device=NULL; v->down=v->seen=0;
    memset(v->axes,0,4);
    v.needsDisplay=YES;
}
static void report(void *ctx, IOReturn result, void *sender, IOHIDReportType type,
                   uint32_t id, uint8_t *bytes, CFIndex len) {
    PadView *v=(__bridge PadView *)ctx;
    if(result || type!=kIOHIDReportTypeInput || len!=6 || !v->device)return;
    unsigned mask=bytes[0]|(bytes[1]<<8);
    if(mask==v->down && !memcmp(bytes+2,v->axes,4))return;
    v->down=mask; v->seen|=mask;
    memcpy(v->axes,bytes+2,4);
    v.needsDisplay=YES;
}
@implementation PadView
-(BOOL)isFlipped { return YES; }
-(BOOL)acceptsFirstResponder { return YES; }
-(void)keyDown:(NSEvent *)event {
    if([event.charactersIgnoringModifiers.lowercaseString isEqual:@"r"]){
        seen=down; self.needsDisplay=YES;
    } else [super keyDown:event];
}
-(void)button:(int)i at:(int)x y:(int)y width:(int)w height:(int)h {
    NSArray *names=@[@"A",@"B",@"X",@"Y",@"L1",@"R1",@"L2",@"R2",@"SELECT",@"START",
                     @"L3",@"R3",@"▲",@"▼",@"◀",@"▶"];
    int accent=(i==0 || i==3)?gold:mint;
    BOOL active=(down>>i)&1;
    int radius=i<4 || i==10 || i==11 ? h/2:9;
    box(x,y+3,w+4,h+4,radius+2,ink);
    box(x,y,w,h,radius,(seen>>i)&1?accent:rim);
    if(!active)box(x,y,w-4,h-4,radius-2,0x101c3b);
    label(names[i],x,y,i<4?21:i>=8?13:15,active?ink:i<4?accent:paper);
}
-(void)drawRect:(NSRect)dirty {
    [color(navy) setFill]; NSRectFill(self.bounds);
    [logo drawInRect:NSMakeRect(30,21,223,47) fromRect:NSMakeRect(104,0,456,94)
           operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
    label(@"INPUT TEST",320,46,16,dim);
    int tint=failed?0xff8585:device?mint:gold;
    box(663,45,202,38,19,shell);
    box(586,45,10,10,5,tint);
    label(failed?@"USB access error":device?@"USB connected":@"Waiting for RGPad",673,45,15,tint);
    [NSGraphicsContext saveGraphicsState];
    NSAffineTransform *t=[NSAffineTransform transform]; [t rotateByDegrees:-9]; [t concat];
    box(350,313,1000,5,0,mint); box(350,334,1000,26,0,0x13d7d5);
    box(350,366,1000,24,0,gold); box(350,389,1000,10,0,0x00669d);
    [NSGraphicsContext restoreGraphicsState];
    box(400,262,688,335,50,ink);
    box(400,255,678,326,46,dim);
    box(400,255,672,320,43,shell);
    for(int i=0;i<4;i++){
        int xs[]={135,665,219,581};
        [self button:4+i at:xs[i] y:134 width:74 height:34];
    }
    [self button:8 at:349 y:197 width:86 height:30];
    [self button:9 at:451 y:197 width:86 height:30];
    for(int i=0;i<4;i++){
        int dx[]={49,0,0,-49},dy[]={0,49,-49,0};
        [self button:i at:640+dx[i] y:240+dy[i] width:46 height:46];
        [self button:12+i at:160+(i==2?-49:i==3?49:0) y:240+(i==0?-49:i==1?49:0) width:46 height:46];
    }
    box(160,240,29,29,15,rim);
    for(int i=0;i<2;i++){
        int x=i?505:295, a=axes[i*2],b=axes[i*2+1];
        box(x,305,132,132,66,rim);box(x,305,128,128,64,ink);
        box(x,305,128,1,0,rim);box(x,305,1,128,0,rim);
        double scale=43/fmax(127,hypot(a,b));
        int px=x+round(a*scale),py=305+round(b*scale);
        box(px,py+2,49,49,25,mint);
        [self button:10+i at:px y:py width:40 height:40];
        label([NSString stringWithFormat:@"X %d     Y %d",a,b],x,391,14,dim);
    }
    int n=__builtin_popcount(seen);
    label([NSString stringWithFormat:@"%d / 16",n],400,296,21,n==16?mint:paper);
    label(@"TESTED",400,319,12,dim);
    label(failed?@"Couldn’t open the USB gamepad. Quit and reopen the demo.":
          !device?@"Connect via USB and choose Computer in RGPad.":
          n==16?@"All 16 buttons tested!     ·     Press R to reset":
          @"Press buttons and move both sticks.   Outlines mark tested buttons.   R resets.",400,463,15,paper);
}
@end

@interface Demo : NSObject <NSApplicationDelegate>
@property(strong) NSWindow *window;
@end
@implementation Demo
-(BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app { return YES; }
@end

int main(int argc,char **argv) {
    @autoreleasepool {
        NSApplication *app=[NSApplication sharedApplication];
        Demo *delegate=[Demo new]; app.delegate=delegate;
        NSRect frame=NSMakeRect(0,0,800,500);
        PadView *view=[[PadView alloc] initWithFrame:frame];
        view->logo=[[NSImage alloc] initWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"banner" ofType:@"png"]];
        if(argc==2 && !strcmp(argv[1],"--test")){
            assert(view->logo);
            IOHIDDeviceRef fake=(IOHIDDeviceRef)&frame;
            attached((__bridge void *)view,0,NULL,fake);
            uint8_t data[]={0x11,0x80,127,129,0,1};
            report((__bridge void *)view,0,fake,0,0,data,6);
            assert(view->down==0x8011 && view->axes[1]==-127);
            NSBitmapImageRep *rep=[view bitmapImageRepForCachingDisplayInRect:frame];
            [view cacheDisplayInRect:frame toBitmapImageRep:rep];
            assert([[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@"build/demo.png" atomically:YES]);
            memset(data,0,6);report((__bridge void *)view,0,fake,0,0,data,6);
            assert(!view->down && view->seen==0x8011);
            detached((__bridge void *)view,0,NULL,fake);
            assert(!view->seen && !view->device);
            return 0;
        }
        NSMenu *menu=[NSMenu new],*items=[NSMenu new];
        [items addItemWithTitle:@"Quit RGPad Demo" action:@selector(terminate:) keyEquivalent:@"q"];
        [menu addItem:[NSMenuItem new]]; [menu itemAtIndex:0].submenu=items; app.mainMenu=menu;
        delegate.window=[[NSWindow alloc] initWithContentRect:frame styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
        delegate.window.title=@"RGPad Demo";
        delegate.window.contentView=view;
        [delegate.window center]; [delegate.window makeKeyAndOrderFront:nil];
        [delegate.window makeFirstResponder:view];
        [app activateIgnoringOtherApps:YES];
        IOHIDManagerRef m=IOHIDManagerCreate(NULL,0);
        IOHIDManagerSetDeviceMatching(m,(__bridge CFDictionaryRef)@{@"VendorID":@0x49f,@"ProductID":@0x505a,@"PrimaryUsagePage":@1,@"PrimaryUsage":@5});
        void *ctx=(__bridge void *)view;
        IOHIDManagerRegisterDeviceMatchingCallback(m,attached,ctx);
        IOHIDManagerRegisterDeviceRemovalCallback(m,detached,ctx);
        IOHIDManagerRegisterInputReportCallback(m,report,ctx);
        IOHIDManagerScheduleWithRunLoop(m,CFRunLoopGetMain(),kCFRunLoopCommonModes);
        view->failed=IOHIDManagerOpen(m,0)!=0;
        [app run];
        IOHIDManagerClose(m,0); CFRelease(m);
    }
    return 0;
}
