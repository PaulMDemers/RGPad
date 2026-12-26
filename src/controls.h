#pragma once
#include <fcntl.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include "report.h"

static const unsigned keys[] = {
    KEY_LEFTCTRL,KEY_LEFTALT,KEY_SPACE,KEY_LEFTSHIFT,KEY_TAB,KEY_BACKSPACE,
    KEY_PAGEUP,KEY_PAGEDOWN,KEY_ESC,KEY_ENTER,KEY_KPSLASH,KEY_KPDOT,
    KEY_UP,KEY_DOWN,KEY_LEFT,KEY_RIGHT
};
static const unsigned axes[] = {ABS_X, ABS_Y, ABS_RX, ABS_RY};
static int buttons_fd = -1, sticks_fd = -1;

static void fail(const char *what) { perror(what); exit(1); }
static int bit(const uint8_t *bits, unsigned n) { return (bits[n/8] >> (n%8)) & 1; }

static void discover(void) {
    for (int i=0; i<32; ++i) {
        char path[64];
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        uint8_t k[KEY_CNT/8]={0}, a[ABS_CNT/8]={0};
        ioctl(fd, EVIOCGBIT(EV_KEY,sizeof k),k);
        ioctl(fd, EVIOCGBIT(EV_ABS,sizeof a),a);
        if (buttons_fd < 0 && bit(k,KEY_LEFTCTRL) && bit(k,KEY_UP) && bit(k,KEY_ENTER))
            buttons_fd=fd;
        if (sticks_fd < 0 && bit(a,ABS_X) && bit(a,ABS_Y) && bit(a,ABS_RX) && bit(a,ABS_RY))
            sticks_fd=fd;
        if (fd != buttons_fd && fd != sticks_fd) close(fd);
        else fprintf(stderr,"%s%s%s\n",path,fd==buttons_fd?" buttons":"",fd==sticks_fd?" sticks":"");
    }
    if (buttons_fd<0 || sticks_fd<0) { fputs("Missing game controls\n",stderr); exit(1); }
}

static struct report sample(void) {
    struct report r={0};
    uint8_t k[KEY_CNT/8]={0};
    if (ioctl(buttons_fd,EVIOCGKEY(sizeof k),k)<0) fail("buttons");
    for (int i=0;i<16;i++) r.buttons |= bit(k,keys[i])<<i;
    for (int i=0;i<4;i++) {
        struct input_absinfo a;
        if (ioctl(sticks_fd,EVIOCGABS(axes[i]),&a)<0) fail("sticks");
        r.axis[i]=scale_axis(a.value,a.minimum,a.maximum,a.flat);
    }
    return r;
}
