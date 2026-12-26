#define _GNU_SOURCE
#include <SDL.h>
#include <SDL_ttf.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <signal.h>
#ifdef __APPLE__
#define FONT "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
#include "report.h"
#else
#include "controls.h"
#include <SDL_image.h>
#include <poll.h>
#include <errno.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#define FONT "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf"
#endif

#define RUN "/run/rgpad/"
enum { PAPER=0xfff3db, BG=0x000a32, PANEL=0x142249, DIM=0xbac9e4,
       MINT=0x54f5b8, GOLD=0xffca28, LINE=0x384d79 };
static volatile sig_atomic_t quit;
static SDL_Surface *canvas;
#ifdef __APPLE__
static SDL_Window *window;
static void present(void){SDL_UpdateWindowSurface(window);}
#else
static SDL_Surface *screen;
static void present(void){
    if(SDL_BlitSurface(canvas,NULL,screen,NULL)<0 || SDL_Flip(screen)<0) {
        fprintf(stderr,"Display update: %s\n",SDL_GetError());quit=1;
    }
}
#endif
static TTF_Font *font[40];

static void stop(int sig){(void)sig; quit=1;}
static unsigned rgb(unsigned c){return SDL_MapRGB(canvas->format,c>>16,c>>8,c);}
static void rect(int x,int y,int w,int h,int color){
    SDL_Rect r={x,y,w,h}; SDL_FillRect(canvas,&r,rgb(color));
}
static void dot(int x,int y,int radius,int color){
    int w=radius;
    for(int i=0;i<=radius;i++){
        while(w*w+i*i>radius*radius) w--;
        rect(x-w,y+i,2*w+1,1,color);
        if(i)rect(x-w,y-i,2*w+1,1,color);
    }
}
static void text(int x,int y,int size,int color,const char *s,int centered){
    if(!font[size]){
        font[size]=TTF_OpenFont(FONT,size);
        if(font[size] && size>=24)TTF_SetFontStyle(font[size],TTF_STYLE_ITALIC);
    }
    if(!font[size]){fprintf(stderr,"Font: %s\n",TTF_GetError());exit(1);}
    SDL_Color c={color>>16,color>>8,color,255};
    SDL_Surface *a=TTF_RenderUTF8_Blended(font[size],s,c);
    if(!a)return;
    SDL_Rect r={x-(centered?a->w/2:0),y-a->h/2,0,0};
    SDL_BlitSurface(a,NULL,canvas,&r); SDL_FreeSurface(a);
}
static void tile(int x,int y,int w,int h,int bevel,int color){
    rect(x,y+bevel,w,h-2*bevel,color);
    for(int i=0;i<bevel;i++){
        rect(x+bevel-i,y+i,w-bevel+i,1,color);
        rect(x,y+h-1-i,w-bevel+i,1,color);
    }
}
static void sparkle(int x,int y,int size){
    for(int i=-size;i<=size;i++){
        int width=size/(1+abs(i)*2);
        rect(x-i/3-width,y+i,2*width+1,1,GOLD);
    }
}
static SDL_Surface *backdrop;
static void header(void){
    if(backdrop){SDL_BlitSurface(backdrop,NULL,canvas,NULL);return;}
    rect(0,0,640,480,BG);
#ifdef __APPLE__
    SDL_Surface *logo=SDL_LoadBMP("build/banner.bmp");
#else
    SDL_Surface *logo=IMG_Load("banner.png");
#endif
    if(logo){
        SDL_Rect dst={0,7,0,0};
        SDL_Rect title={0,0,564,logo->h};
        SDL_BlitSurface(logo,&title,canvas,&dst);
        SDL_FreeSurface(logo);
    }else text(320,54,36,MINT,"RGPAD",1);
    sparkle(65,75,21);sparkle(594,40,15);
    // Diagonal racing stripes behind the panels.
    for(int x=0;x<640;x++){
        int y=286-x/5;
        rect(x,y-9,1,3,MINT);rect(x,y,1,23,0x10d7d8);
        rect(x,y+28,1,19,0x00669d);rect(x,y+52,1,21,GOLD);
        rect(x,y+78,1,16,0x00669d);
    }
    rect(30,417,580,2,LINE);
    backdrop=SDL_ConvertSurface(canvas,canvas->format,SDL_SWSURFACE);
}
static void key(int x,int y,const char *s,int pressed,int accent){
    dot(x,y+2,21,BG);
    dot(x,y,20,accent);
    if(!pressed)dot(x,y,17,PANEL);
    text(x,y,17,pressed?BG:accent,s,1);
}
static void cross(int x,int y,int size,int color){
    rect(x-size,y-size*3,size*2,size*6,color);
    rect(x-size*3,y-size,size*6,size*2,color);
}
static void menu(int selected,const char *error){
    header();
    rect(65,130,158,2,LINE);rect(417,130,158,2,LINE);
    text(320,130,18,PAPER,"SELECT MODE",1);
    for(int i=0;i<2;i++){
        int y=160+117*i,on=i==selected,accent=i?GOLD:MINT;
        int ink=on?BG:PAPER,fill=on?accent:PANEL;
        tile(27,y+5,586,106,20,BG);
        tile(27,y,586,105,20,BG);
        tile(30,y+3,580,99,18,on?PAPER:LINE);
        tile(32,y+5,576,95,17,fill);
        int icon=on?BG:accent;
        if(i){
            dot(91,y+52,27,icon);
            text(91,y+51,32,fill,"X",1);
        }else{
            tile(62,y+28,58,38,5,icon);rect(67,y+33,48,28,fill);
            rect(87,y+65,8,9,icon);rect(75,y+73,32,4,icon);
        }
        text(146,y+36,26,ink,i?"ORIGINAL XBOX":"COMPUTER",0);
        text(147,y+71,16,on?BG:DIM,i?"Duke XID   /   Direct cable, no SSH":"USB HID   /   Ethernet and SSH",0);
        if(on)for(int j=-13;j<=13;j++){
            int x=560-abs(j);
            rect(x,y+52+j,8,1,BG);rect(x+13,y+52+j,8,1,BG);
        }
    }
    if(error)text(320,399,16,GOLD,error,1);
    cross(62,449,5,PAPER);text(91,449,17,PAPER,"Select",0);
    key(267,449,"A",1,MINT);text(297,449,17,PAPER,"Connect",0);
    key(515,449,"B",1,GOLD);text(545,449,17,PAPER,"Exit",0);
}
static void dashboard(int xbox,struct report r,int progress,int connected){
    int accent=xbox?GOLD:MINT;
    header();
    text(32,130,24,accent,xbox?"ORIGINAL XBOX":"COMPUTER",0);
    dot(438,131,6,connected?accent:DIM);
    text(454,130,16,connected?PAPER:DIM,connected?"USB connected":"Waiting for USB",0);
    tile(22,160,596,222,29,BG);
    tile(25,163,590,212,26,DIM);
    tile(28,166,584,206,24,PANEL);
    unsigned b=r.buttons;
    const char *shoulders[]={"L1","L2","R2","R1"};
    const int xs[]={80,160,480,560}, ids[]={4,6,7,5};
    for(int i=0;i<4;i++){
        int on=b&(1<<ids[i]);
        tile(xs[i]-35,181,70,31,7,on?accent:LINE);
        text(xs[i],196,15,on?BG:PAPER,shoulders[i],1);
    }
    for(int i=0;i<2;i++){
        int x=i?406:234;
        dot(x,301,49,LINE);dot(x,301,46,BG);
        rect(x-46,301,93,1,LINE);rect(x,255,1,93,LINE);
        dot(x+34*r.axis[i*2]/127,301+34*r.axis[i*2+1]/127,11,b&(1<<(10+i))?PAPER:accent);
    }
    cross(107,284,19,BG);cross(107,284,17,LINE);
    for(int i=0;i<4;i++){
        int dx[]={0,0,-34,34},dy[]={-34,34,0,0};
        if(b&(1<<(12+i)))rect(90+dx[i],267+dy[i],34,34,accent);
    }
    key(576,284,"A",b&1,GOLD);key(533,327,"B",b&2,MINT);
    key(533,241,"X",b&4,MINT);key(490,284,"Y",b&8,GOLD);
    for(int i=0;i<2;i++){
        int on=b&(1<<(8+i)),x=269+102*i;
        tile(x-45,206,90,28,7,on?accent:BG);
        text(x,220,13,on?BG:PAPER,i?"START":(xbox?"BACK":"SELECT"),1);
    }
    text(320,398,16,DIM,xbox?"L1 White    R1 Black    L2 / R2 Triggers":"USB HID    /    ECM and SSH enabled",1);
    if(progress)rect(30,416,580*progress/1200,5,accent);
    text(320,449,18,PAPER,"Hold SELECT + START to exit",1);
}
static void message(const char *s){
    header();
    tile(30,189,580,139,22,BG);
    tile(34,193,572,131,19,MINT);
    tile(36,195,568,127,18,PANEL);
    text(320,258,23,PAPER,s,1);present();
}

#ifndef __APPLE__
static int lease=-1,reply=-1;
static pid_t worker,helper;
static int is(const char *file,const char *expected){
    char buf[64]={0};
    FILE *f=fopen(file,"r");
    if(!f)return 0;
    int ok=fscanf(f,"%63s",buf)==1 && !strcmp(buf,expected);
    fclose(f); return ok;
}
static int alive(pid_t *pid){
    if(*pid<=0)return 0;
    int rc=waitpid(*pid,NULL,WNOHANG);
    if(rc==0 || (rc<0 && errno==EINTR))return 1;
    *pid=0;return 0;
}
static void restore(void){
    if(lease<0)return;
    if(alive(&worker)){
        kill(worker,SIGTERM);
        while(waitpid(worker,NULL,0)<0 && errno==EINTR){}
        worker=0;
    }
    close(lease);lease=-1;
    close(reply);reply=-1;
    if(helper>0){
        int status=0;
        while(waitpid(helper,&status,0)<0 && errno==EINTR){}
        if(status)fprintf(stderr,"USB helper failed, see " RUN "log\n");
        helper=0;
    }
}
static const char *connect_pad(int xid){
    int life[2],result[2];
    if(pipe(life))return "Cannot open USB session.";
    if(pipe(result)){close(life[0]);close(life[1]);return "Cannot open USB session.";}
    helper=fork();
    if(!helper){
        close(life[1]);close(result[0]);
        if(dup2(life[0],0)<0 || dup2(result[1],1)<0)_exit(1);
        close(life[0]);close(result[1]);close(buttons_fd);close(sticks_fd);
        execl("/run/rgpad-bin/rgpad-usb","rgpad-usb",xid?"xid":"hid",(char*)NULL);
        _exit(127);
    }
    close(life[0]);close(result[1]);
    lease=life[1];reply=result[0];
    if(helper<0)return "Cannot start USB helper.";
    struct pollfd p={.fd=reply,.events=POLLIN};
    for(int i=0;i<150&&!quit;i++){
        if(worker && !alive(&worker))break;
        int rc=poll(&p,1,100);
        if(rc<0 && errno!=EINTR)break;
        if(rc<=0)continue;
        char state;
        if(read(reply,&state,1)!=1)break;
        if(state=='A' && worker)return NULL;
        if(state!='R' || worker)break;
        pid_t parent=getpid();
        worker=fork();
        if(worker<0)break;
        if(!worker){
            if(prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=parent)_exit(1);
            close(lease);close(reply);close(buttons_fd);close(sticks_fd);
            execl("./pad","pad",xid?"--xid":"--ffs",RUN "ffs",(char*)NULL);
            _exit(127);
        }
    }
    return "USB setup failed. Check ECM and the helper log.";
}
#endif

int main(int argc,char **argv){
    (void)argv;
    signal(SIGINT,stop);signal(SIGTERM,stop);signal(SIGHUP,stop);
#ifdef __APPLE__
    if(argc==2)SDL_setenv("SDL_VIDEODRIVER","dummy",1);
#else
    (void)argc;(void)argv;
    discover();
    if(ioctl(buttons_fd,EVIOCGRAB,1)<0||ioctl(sticks_fd,EVIOCGRAB,1)<0)fail("Control capture");
#endif
    if(SDL_Init(SDL_INIT_VIDEO)||TTF_Init()){fprintf(stderr,"SDL: %s\n",SDL_GetError());return 1;}
#ifdef __APPLE__
    window=SDL_CreateWindow("RGPad",0,0,640,480,0);
    if(!window || !(canvas=SDL_GetWindowSurface(window)) || canvas->w!=640 || canvas->h!=480){
        fprintf(stderr,"Display: %s\n",SDL_GetError());return 1;
    }
#else
    screen=SDL_SetVideoMode(640,480,16,SDL_HWSURFACE|SDL_DOUBLEBUF);
    if(!screen)screen=SDL_SetVideoMode(640,480,16,SDL_SWSURFACE);
    canvas=SDL_CreateRGBSurface(SDL_SWSURFACE,640,480,16,0xf800,0x07e0,0x001f,0);
    if(!screen||!canvas){fprintf(stderr,"Display: %s\n",SDL_GetError());return 1;}
#endif
    SDL_ShowCursor(SDL_DISABLE);
#ifdef __APPLE__
    if(argc==2){
        menu(0,NULL);SDL_SaveBMP(canvas,"build/menu.bmp");
        menu(1,NULL);SDL_SaveBMP(canvas,"build/xbox.bmp");
        dashboard(0,(struct report){0},0,0);SDL_SaveBMP(canvas,"build/waiting.bmp");
        dashboard(1,(struct report){.buttons=0x1011,.axis={82,-54,0,0}},400,1);
        SDL_SaveBMP(canvas,"build/active.bmp");return 0;
    }
#else
    atexit(restore);
#endif
    int mode=0,active=0,hold=0,prev=0xffff,lastConnected=-1,dirty=1;
    const char *error=NULL;
    struct report old={0};
    uint32_t started=0;
    uint32_t nextRefresh=0;
    while(!quit){
        if(SDL_GetTicks()>=nextRefresh){dirty=1;nextRefresh=SDL_GetTicks()+350;}
        SDL_Event e;
        while(SDL_PollEvent(&e))if(e.type==SDL_QUIT)quit=1;
#ifdef __APPLE__
        const Uint8 *k=SDL_GetKeyboardState(NULL);
        struct report r={.buttons=(k[SDL_SCANCODE_UP]<<12)|(k[SDL_SCANCODE_DOWN]<<13)|k[SDL_SCANCODE_RETURN]|(k[SDL_SCANCODE_ESCAPE]<<1)|(k[SDL_SCANCODE_SPACE]?768:0)};
        int connected=1;
#else
        struct report r=sample();
        int connected=active && is("/sys/class/udc/musb-hdrc.0.auto/state","configured");
        if(active && (!alive(&worker)||!alive(&helper))){quit=1;break;}
#endif
        int edge=r.buttons&~prev;prev=r.buttons;
        if(!active){
            if(edge&0xf000){mode^=1;dirty=1;error=NULL;}
            if(edge&2)break;
            if(edge&1){
                message("Setting up USB...");
#ifndef __APPLE__
                error=connect_pad(mode);
                if(error)restore();
#endif
                active=!error;dirty=1;
            }
            if(!active&&dirty)menu(mode,error);
        }
        if(active){
            if((r.buttons&768)==768){
                if(!started)started=SDL_GetTicks();
                hold=SDL_GetTicks()-started;dirty=1;
                if(hold>=1200)break;
            }else{if(hold)dirty=1;hold=0;started=0;}
            if(memcmp(&old,&r,sizeof r)||lastConnected!=connected)dirty=1;
            if(dirty)dashboard(mode,r,hold,connected);
            old=r;lastConnected=connected;
        }
        if(dirty){present();dirty=0;}
        SDL_Delay(active?32:16);
    }
#ifndef __APPLE__
    if(active){message("Restoring USB Ethernet...");restore();}
    for(int i=0;i<100 && sample().buttons;i++)SDL_Delay(20);
#endif
    for(int i=0;i<40;i++)if(font[i])TTF_CloseFont(font[i]);
    SDL_FreeSurface(backdrop);
    TTF_Quit();
#ifdef __APPLE__
    SDL_DestroyWindow(window);
#else
    SDL_FreeSurface(canvas);
#endif
    SDL_Quit();return 0;
}
