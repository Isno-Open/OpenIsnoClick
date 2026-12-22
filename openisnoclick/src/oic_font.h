#pragma once
/* La police des écrans (oic_font.c dit d'où elle vient, et sa licence). */
#include <stdint.h>

#define OIC_GLYPH_W     5
#define OIC_GLYPH_H     8                   /* 7, et le jambage de g, j, p, q, y */
#define OIC_CELL_W      (OIC_GLYPH_W + 1)   /* une colonne d'espace */
#define OIC_FONT_FIRST  0x20
#define OIC_FONT_DEGREE 0x7F                /* après l'ASCII imprimable */
#define OIC_FONT_EURO   0x80
#define OIC_FONT_LAST   OIC_FONT_EURO

extern const uint8_t OIC_FONT[OIC_FONT_LAST - OIC_FONT_FIRST + 1][OIC_GLYPH_W];
