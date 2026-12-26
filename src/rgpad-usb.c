// Adam 2.1 RG350M. One privileged process per session. The UI owns the
// write end of stdin. EOF (including UI death) triggers USB restoration.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdlib.h>

#define RUN "/run/rgpad"
#define FFS RUN "/ffs"
#define BASE "/sys/kernel/config/usb_gadget"
#define ECM BASE "/mtp"
#define XID BASE "/rgxid"
#define UDC "musb-hdrc.0.auto"
#define RULE "/etc/udev/rules.d/61-usb.rules"
#define USB "/usr/sbin/usb"
#define UDEV "/usr/bin/udevadm"
#define FN "functions/ffs.rgpad"
#define LINK "configs/c.1/ffs.rgpad"

static int masked,created,mounted,linked,changed,own_xid;
static volatile sig_atomic_t stopped;
static void stop(int sig){(void)sig;stopped=1;}

static int command(const char *exe,const char *a,const char *b){
    pid_t p=fork();
    if(p<0)return -1;
    if(!p){
        int fd=open("/dev/null",O_RDWR);
        if(fd<0 || dup2(fd,0)<0 || dup2(2,1)<0)_exit(126);
        char *const args[]={(char *)exe,(char *)a,(char *)b,NULL};
        char *const env[]={"PATH=/usr/sbin:/usr/bin:/sbin:/bin","HOME=/",NULL};
        execve(exe,args,env);
        _exit(127);
    }
    int status;
    while(waitpid(p,&status,0)<0)if(errno!=EINTR)return -1;
    return status==0?0:-1;
}
static int matches(const char *file,const char *value){
    char buf[64];
    int fd=open(file,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0)return 0;
    int n=read(fd,buf,sizeof buf);
    close(fd);
    return n==(int)strlen(value) && !memcmp(buf,value,n);
}
static int put(const char *file,const char *s){
    int fd=open(file,O_WRONLY|O_NOFOLLOW);
    if(fd<0)return -1;
    int n=strlen(s),ok=write(fd,s,n)==n;
    close(fd);
    return ok?0:-1;
}
static int bound(void){return matches(ECM "/UDC",UDC "\n");}
static int reload(void){return command(UDEV,"control","--reload");}
static int start_ecm(void){return command(USB,"start","cdc");}
static int notify(char c){return write(1,&c,1)==1?0:-1;}

#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"failed: %s (%d)\n",#x,errno);return -1;}}while(0)
static int session(int xbox){
    REQUIRE(matches("/usr/local/etc/usb.conf","USB_MODE=cdc\n"));
    REQUIRE(access(XID,F_OK)<0 && access(ECM "/" FN,F_OK)<0);
    if(access(ECM,F_OK)==0){
        REQUIRE(access(ECM "/configs/c.1/ecm.net",F_OK)==0);
        REQUIRE(access(ECM "/functions/ffs.pad",F_OK)<0);
    }
    REQUIRE(mount(RUN "/empty",RULE,NULL,MS_BIND,NULL)==0);
    masked=1;
    REQUIRE(reload()==0);
    if(xbox){
        REQUIRE(mkdir(XID,0755)==0);
        own_xid=1;
        REQUIRE(chdir(XID)==0);
        REQUIRE(!put("max_speed","high-speed\n") && !put("idVendor","0x045e\n") &&
                !put("idProduct","0x0202\n") && !put("bcdDevice","0x0121\n") &&
                !put("bcdUSB","0x0110\n"));
        REQUIRE(!mkdir("strings/0x409",0755) && !mkdir("configs/c.1",0755));
        REQUIRE(!put("strings/0x409/product","Xbox Controller\n") &&
                !put("configs/c.1/MaxPower","100\n"));
    }else{
        if(access(ECM,F_OK)<0)REQUIRE(start_ecm()==0);
        REQUIRE(chdir(ECM)==0);
    }
    REQUIRE(mkdir(FN,0755)==0);
    created=1;
    REQUIRE(mount("rgpad",FFS,"functionfs",0,"uid=1000,gid=100")==0);
    mounted=1;
    REQUIRE(!notify('R'));
    struct pollfd pipe={.fd=0,.events=POLLIN};
    // Only during setup, wait for the unprivileged worker to register descriptors.
    for(int i=0;access(FFS "/ep1",F_OK)<0;i++){
        REQUIRE(!stopped && i<100 && poll(&pipe,1,100)==0);
    }
    REQUIRE(!stopped && poll(&pipe,1,0)==0);
    changed=1;
    if(bound())REQUIRE(!put(ECM "/UDC","\n"));
    usleep(500000);
    REQUIRE(!symlink(xbox?XID "/" FN:ECM "/" FN,LINK));
    linked=1;
    REQUIRE(!put("UDC",UDC "\n"));
    REQUIRE(!notify('A'));
    char c;
    while(!stopped && read(0,&c,1)<0 && errno==EINTR){}
    return 0;
}
static int restore(void){
    int failed=0;
    if(linked){
        // FunctionFS may already have unbound the gadget on ep0 close.
        if(matches("UDC",UDC "\n") && put("UDC","\n") && matches("UDC",UDC "\n")){
            perror("unbind");failed=1;
        }
        if(unlink(LINK)){perror("restore unlink");failed=1;}
    }
    if(mounted && umount2(FFS,MNT_DETACH)){perror("restore umount2");failed=1;}
    if(created && rmdir(FN)){perror("restore rmdir");failed=1;}
    if(own_xid){
        chdir("/");
        rmdir(XID "/configs/c.1");
        rmdir(XID "/strings/0x409");
        if(rmdir(XID)){perror("restore rmdir");failed=1;}
    }
    if(changed && !bound() && !access(ECM "/configs/c.1/ecm.net",F_OK)){
        usleep(400000);
        if(put(ECM "/UDC",UDC "\n")){perror("restore put");failed=1;}
    }
    if(masked){
        if(umount(RULE) || reload()){perror("restore umount");failed=1;}
        if(matches("/sys/class/power_supply/usb-charger/online","1\n")){
            if(!bound() && start_ecm()){perror("restore start_ecm");failed=1;}
        }else if(!access(ECM,F_OK) && command(USB,"stop",NULL)){perror("restore command");failed=1;}
    }
    return failed;
}
int main(int argc,char **argv){
    if(argc!=2 || (strcmp(argv[1],"hid") && strcmp(argv[1],"xid")) ||
       getuid()!=1000 || geteuid()!=0)return 20;
    struct stat st;
    for(int fd=0;fd<2;fd++)if(fstat(fd,&st) || !S_ISFIFO(st.st_mode))return 21;
    if(chdir("/") || setgroups(0,NULL) || setgid(0) || setuid(0))return 22;
    umask(022);
    if(mkdir(RUN,0755) && errno!=EEXIST)return 23;
    if(lstat(RUN,&st) || !S_ISDIR(st.st_mode) || st.st_uid || (st.st_mode&022))return 24;
    int lock=open(RUN "/instance",O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0644);
    if(lock<0 || flock(lock,LOCK_EX|LOCK_NB))return 25;
    int log=open(RUN "/log",O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0644);
    if(log<0 || dup2(log,2)<0)return 26;
    if(log!=2)close(log);
    int empty=open(RUN "/empty",O_CREAT|O_RDONLY|O_NOFOLLOW,0644);
    if(empty<0 || (mkdir(FFS,0755) && errno!=EEXIST))return 27;
    close(empty);
    struct sigaction sa={.sa_handler=stop};
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM,&sa,NULL);sigaction(SIGINT,&sa,NULL);sigaction(SIGHUP,&sa,NULL);
    signal(SIGPIPE,SIG_IGN);
    int rc=session(!strcmp(argv[1],"xid"));
    if(restore()){fprintf(stderr,"USB cleanup failed\n");return 1;}
    return rc?1:0;
}
