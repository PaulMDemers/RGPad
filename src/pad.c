// RGPad USB worker for Computer (HID) and Original Xbox (XID) modes.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/usb/functionfs.h>
#include <linux/aio_abi.h>
#include <sys/syscall.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <sys/prctl.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <time.h>
#include <stdarg.h>
#include "controls.h"
#include "xid.h"
static const uint8_t descriptor[] = {
    0x05,1, 0x09,5, 0xa1,1, // Generic Desktop, Game Pad, Application
    0x05,9, 0x19,1, 0x29,16, 0x15,0, 0x25,1,
    0x75,1, 0x95,16, 0x81,2, // 16 digital buttons, including D-pad
    0x05,1, 0x09,0x30, 0x09,0x31, 0x09,0x33, 0x09,0x34,
    0x15,0x81, 0x25,127, 0x75,8, 0x95,4, 0x81,2, 0xc0
};
static void send_all(int fd, const void *p, size_t n) {
    if (write(fd,p,n)!=(ssize_t)n) fail("USB write");
}

#define HID_DESC 9,0x21,0x11,1,0,1,0x22,sizeof descriptor,0
#define INTERFACE(interval) 9,4,0,0,1,3,0,0,0, HID_DESC, 7,5,0x81,3,6,0,interval
static const struct {
    struct usb_functionfs_descs_head head;
    uint8_t fs[25],hs[25];
} __attribute__((packed)) descriptors = {
    {FUNCTIONFS_DESCRIPTORS_MAGIC,66,3,3}, {INTERFACE(8)}, {INTERFACE(7)}
};
static const struct usb_functionfs_strings_head strings = {FUNCTIONFS_STRINGS_MAGIC,16,0,0};

static void setup(int fd, struct usb_ctrlrequest q, struct report r) {
    static uint8_t idle;
    static const uint8_t hid[]={HID_DESC};
    const void *p=NULL;
    size_t n=0;
    if (q.bRequestType==0x81 && q.bRequest==6 && q.wValue==0x2200) {
        p=descriptor; n=sizeof descriptor;
    } else if (q.bRequestType==0x81 && q.bRequest==6 && q.wValue==0x2100) {
        p=hid; n=sizeof hid;
    } else if (q.bRequestType==0xa1 && q.bRequest==1 && q.wValue==0x0100) {
        p=&r; n=sizeof r;
    } else if (q.bRequestType==0xa1 && q.bRequest==2) {
        p=&idle; n=1;
    } else if (q.bRequestType==0x21 && q.bRequest==10 && !q.wLength) {
        idle=q.wValue>>8;
        if (read(fd,&idle,0)<0) fail("SET_IDLE");
        return;
    }
    if (p) send_all(fd,p,n<q.wLength?n:q.wLength);
    else { // Opposite direction stalls an unsupported control request.
        if (q.bRequestType & 0x80) (void)read(fd,&idle,0);
        else (void)write(fd,&idle,0);
    }
}

static const struct {
    struct usb_functionfs_descs_head head;
    uint8_t fs[23],hs[23];
} __attribute__((packed)) xbox_desc = {
    {FUNCTIONFS_DESCRIPTORS_MAGIC,62,3,3},
    {9,4,0,0,2,0x58,0x42,0,0, 7,5,0x81,3,32,0,4, 7,5,2,3,32,0,4},
    {9,4,0,0,2,0x58,0x42,0,0, 7,5,0x81,3,32,0,6, 7,5,2,3,32,0,6}
};

// Opt in by creating a private directory on Adam's internal ext4 partition.
// Rotate once per session. Avoid recording user input on persistent storage.
#define LOGDIR "/media/data/local/home/.rgpad"
#define LOGFILE LOGDIR "/xid.log"
static int tracefd=-1;
struct counts { volatile unsigned in,out,setup; };
static struct counts *stats;
static void trace_start(void) {
    struct stat st;
    if(lstat(LOGDIR,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=geteuid() ||
       (st.st_mode&077))return;
    if(rename(LOGFILE,LOGFILE ".prev") && errno!=ENOENT)return;
    tracefd=open(LOGFILE,O_WRONLY|O_APPEND|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
    if(tracefd<0)return;
    int dir=open(LOGDIR,O_RDONLY|O_DIRECTORY);
    if(dir>=0){fsync(dir);close(dir);}
    stats=mmap(NULL,sizeof *stats,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_SHARED,-1,0);
    if(stats==MAP_FAILED)stats=NULL;
}
static void trace(const char *fmt,...) {
    if(tracefd<0 || lseek(tracefd,0,SEEK_END)>=2*1024*1024)return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    char line[256];
    int n=snprintf(line,sizeof line,"%ld.%03ld ",(long)t.tv_sec,t.tv_nsec/1000000L);
    va_list ap;
    va_start(ap,fmt);
    vsnprintf(line+n,sizeof line-n,fmt,ap);
    va_end(ap);
    (void)write(tracefd,line,strlen(line));
}
static long read_number(const char *path,const char *key) {
    FILE *f=fopen(path,"r");
    if(!f)return -1;
    long value=-1;
    char line[192];
    size_t len=strlen(key);
    while(fgets(line,sizeof line,f)){
        if(!strncmp(line,key,len)){value=strtol(line+len,NULL,10);break;}
    }
    fclose(f);
    return value;
}
static long rss(pid_t pid) {
    if(pid<=0)return 0;
    char path[64];
    snprintf(path,sizeof path,"/proc/%d/status",pid);
    return read_number(path,"VmRSS:");
}
static void metrics(pid_t tx,pid_t rx) {
    trace("mem_kB avail=%ld slab=%ld ui=%ld pad=%ld tx=%ld rx=%ld aio=%ld in=%u out=%u setup=%u uV=%ld\n",
          read_number("/proc/meminfo","MemAvailable:"),read_number("/proc/meminfo","Slab:"),
          rss(getppid()),rss(getpid()),rss(tx),rss(rx),read_number("/proc/sys/fs/aio-nr",""),
          stats?stats->in:0,stats?stats->out:0,stats?stats->setup:0,
          read_number("/sys/class/power_supply/jz-battery/voltage_now",""));
    if(fdatasync(tracefd)<0)perror("sync XID log");
}
static volatile sig_atomic_t stopping;
static void stop_trace(int sig){(void)sig;stopping=1;}
static void xid_setup(int fd, struct usb_ctrlrequest q) {
    uint8_t buf[64];
    struct report r=sample();
    size_t n=xid_reply(q.bRequestType,q.bRequest,q.wValue,q.wLength,r,buf);
    if(stats)stats->setup++;
    if(n){
        int rc=write(fd,buf,n);
        if(rc!=(int)n)trace("control IN sent=%d error=%d\n",rc,rc<0?errno:0);
    }
    else if(q.bRequestType==0x21 && q.bRequest==9 && q.wValue==0x200 && q.wLength<=32) {
        // Consume motor commands. Physical vibration is not enabled.
        int rc=read(fd,buf,q.wLength);
        if(rc!=q.wLength)trace("control OUT received=%d error=%d\n",rc,rc<0?errno:0);
    } else if(q.bRequestType&0x80) (void)read(fd,buf,0);
    else (void)write(fd,buf,0);
}

// FunctionFS allocates a separate USB request for each native AIO submission.
// Wait for completion before reusing the report buffer, including after reset.
static int xid_io(aio_context_t ctx,int fd,int receive,uint8_t *buf,int size) {
    struct iocb job={.aio_fildes=fd,.aio_buf=(uintptr_t)buf,.aio_nbytes=size,
                     .aio_lio_opcode=receive?IOCB_CMD_PREAD:IOCB_CMD_PWRITE};
    struct iocb *jobs[]={&job};
    struct io_event done;
    if(syscall(SYS_io_submit,ctx,1,jobs)!=1)return -1;
    long n;
    do n=syscall(SYS_io_getevents,ctx,1,1,&done,NULL); while(n<0 && errno==EINTR);
    if(n!=1)return -1;
    if(done.res<0){errno=-done.res;return -1;}
    return done.res;
}

// FunctionFS interrupt transfers can block indefinitely without a polling host.
// Give each direction its own process so control requests and exit remain responsive.
static pid_t transfer(int fd, int xbox, int output) {
    pid_t parent=getpid(), child=fork();
    if(child<0) fail("fork");
    if(child) return child;
    if(prctl(PR_SET_PDEATHSIG,SIGKILL) || getppid()!=parent) _exit(1);
    aio_context_t ctx=0;
    if(xbox && syscall(SYS_io_setup,1,&ctx)<0){trace("AIO setup error=%d\n",errno);_exit(1);}
    uint8_t data[32];

    for(;;){
        if(output){
            int got=xid_io(ctx,fd,1,data,sizeof data);
            if(got<0){trace("OUT error=%d\n",errno);break;}
            if(got!=6)trace("OUT length=%d\n",got);
            if(stats)stats->out++;
        } else {
            struct report r=sample();
            if(xbox) xid_encode(r,data);
            else memcpy(data,&r,sizeof r);
            int n=xbox?20:6;
            int sent=xbox?xid_io(ctx,fd,0,data,n):write(fd,data,n);
            if(sent!=n){trace("IN sent=%d error=%d\n",sent,sent<0?errno:0);break;}
            if(stats)stats->in++;
        }
    }
    _exit(0);
}

static void finish(pid_t *p) {
    if(*p>0) { kill(*p,SIGKILL); waitpid(*p,NULL,0); *p=0; }
}

static void functionfs(const char *dir,int xbox) {
    if(xbox){
        trace_start();
        if(tracefd>=0){
            char boot[48]="unknown";
            FILE *f=fopen("/proc/sys/kernel/random/boot_id","r");
            if(f){if(!fgets(boot,sizeof boot,f))strcpy(boot,"unknown");fclose(f);}
            boot[strcspn(boot,"\n")]=0;
            trace("XID session boot=%s\n",boot);
            signal(SIGTERM,stop_trace);
        }
    }
    if (chdir(dir)) fail(dir);
    int ctrl=open("ep0",O_RDWR);
    if(ctrl<0) fail("ep0");
    if(xbox) send_all(ctrl,&xbox_desc,sizeof xbox_desc);
    else send_all(ctrl,&descriptors,sizeof descriptors);
    send_all(ctrl,&strings,sizeof strings);
    int in=open("ep1",O_WRONLY), out=xbox?open("ep2",O_RDONLY):-1;
    if(in<0 || (xbox && out<0)) fail("USB endpoint");
    fprintf(stderr,"FunctionFS ready\n");
    pid_t tx=0,rx=0;
    time_t next=0;
    while(!stopping){
        if(tracefd>=0){
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC,&now);
            if(now.tv_sec>=next){metrics(tx,rx);next=now.tv_sec+5;}
            struct pollfd p={.fd=ctrl,.events=POLLIN};
            int rc=poll(&p,1,(next-now.tv_sec)*1000);
            if(!rc || (rc<0 && errno==EINTR))continue;
            if(rc<0){trace("poll error=%d\n",errno);break;}
        }
        struct usb_functionfs_event e;
        if(read(ctrl,&e,sizeof e)!=sizeof e) {
            if(errno==EINTR || errno==EIDRM) continue;
            trace("ep0 error=%d\n",errno);
            fail("ep0 event");
        }
        if(e.type!=FUNCTIONFS_SETUP)trace("FunctionFS event=%d\n",e.type);
        switch(e.type) {
        case FUNCTIONFS_SETUP:
            if(xbox) xid_setup(ctrl,e.u.setup);
            else setup(ctrl,e.u.setup,sample());
            break;
        case FUNCTIONFS_ENABLE:
            finish(&tx); finish(&rx);
            tx=transfer(in,xbox,0);
            if(xbox) rx=transfer(out,1,1);
            break;
        case FUNCTIONFS_DISABLE: case FUNCTIONFS_UNBIND:
            finish(&tx); finish(&rx); break;
        }
    }
    finish(&tx);finish(&rx);
    if(tracefd>=0){trace("session closed\n");metrics(0,0);close(tracefd);}
}

int main(int argc,char **argv) {
    if(argc!=3 || (strcmp(argv[1],"--ffs") && strcmp(argv[1],"--xid")))return 2;
    discover();
    functionfs(argv[2],!strcmp(argv[1],"--xid"));
    return 0;
}
