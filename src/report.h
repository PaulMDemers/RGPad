#pragma once
#include <stdint.h>
#include <stdlib.h>

struct report { uint16_t buttons; int8_t axis[4]; };
_Static_assert(sizeof(struct report) == 6, "HID report size");

static inline int scale_axis(int value,int minimum,int maximum,int flat) {
    // Stock linkdev declares descending limits for both left-stick axes.
    int mid=(maximum+minimum)/2, half=abs(maximum-minimum)/2;
    int v=value-mid, dead=flat>half/12 ? flat : half/12;
    if (half<=dead || abs(v)<=dead) return 0;
    int mag=(abs(v)-dead)*127/(half-dead);
    if (mag>127) mag=127;
    int sign=maximum<minimum ? -1 : 1;
    return sign*(v<0 ? -mag : mag);
}
