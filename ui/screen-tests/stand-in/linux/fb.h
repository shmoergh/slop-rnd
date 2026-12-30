#pragma once
struct fb_var_screeninfo { unsigned xres, yres, bits_per_pixel; }; struct fb_fix_screeninfo { unsigned line_length; };
#define FBIOGET_VSCREENINFO 0x4600
#define FBIOGET_FSCREENINFO 0x4602
