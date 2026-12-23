#pragma once
#include <stdint.h>

/* Logical RGB888. Each device driver translates into its own wire format. */
#define COLOR_RGB(r, g, b) (((uint32_t)(uint8_t)(r) << 16) | \
                          ((uint32_t)(uint8_t)(g) << 8) | (uint8_t)(b))
#define COLOR_BLACK   COLOR_RGB(  0,   0,   0)
#define COLOR_WHITE   COLOR_RGB(255, 255, 255)
#define COLOR_RED     COLOR_RGB(255,   0,   0)
#define COLOR_GREEN   COLOR_RGB(  0, 255,   0)
#define COLOR_BLUE    COLOR_RGB(  0,   0, 255)
#define COLOR_YELLOW  COLOR_RGB(255, 255,   0)
#define COLOR_CYAN    COLOR_RGB(  0, 255, 255)
#define COLOR_MAGENTA COLOR_RGB(255,   0, 255)
#define COLOR_PINK    COLOR_RGB(255, 105, 180)
#define COLOR_PURPLE  COLOR_RGB(128,   0, 128)
#define COLOR_VIOLET  COLOR_RGB(138,  43, 226)
#define COLOR_ORANGE  COLOR_RGB(255, 165,   0)
#define COLOR_AMBER   COLOR_RGB(255, 191,   0)
#define COLOR_GOLD    COLOR_RGB(255, 215,   0)
#define COLOR_TEAL    COLOR_RGB(  0, 128, 128)
#define COLOR_GRAY    COLOR_RGB(128, 128, 128)
