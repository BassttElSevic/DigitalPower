#pragma once
#include "panel.h"

/* Panel_Apply, Panel_Color and Panel_Show use the existing panel interface. */
bool BoardTest_LCD(void);
typedef enum { ART_ERROR, ART_LAKE, ART_SCENE } ArtUpdate;
ArtUpdate BoardTest_Art(unsigned detent, uint32_t frame);
