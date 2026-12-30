#pragma once
#include <sys/time.h>
#include <cstdint>
struct input_event { struct timeval time; uint16_t type, code; int32_t value; };
struct input_absinfo { int value, minimum, maximum, fuzz, flat, resolution; };
#define EV_SYN 0
#define EV_KEY 1
#define EV_ABS 3
#define SYN_REPORT 0
#define SYN_DROPPED 3
#define ABS_X 0
#define ABS_Y 1
#define BTN_TOUCH 0x14a
#define KEY_MAX 0x2ff
#define KEY_ENTER 28
#define KEY_A 30
#define KEY_SPACE 57
#define EVIOCGABS(a) (0x5000 + (a))
#define EVIOCGRAB 0x6000
#define EVIOCGKEY(n) 0x6001
#define EVIOCGBIT(t, n) (0x7000 + (t))
struct input_id { uint16_t bustype, vendor, product, version; };
#define EVIOCGID 0x6002
