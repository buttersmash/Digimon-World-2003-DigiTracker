#ifndef DW3_CHART_VRAM_H
#define DW3_CHART_VRAM_H

/* SpriteDrawer and TimLoader must use the same texture and palette origins.
   Each sheet occupies three 64-word pages. The Lab keeps its original layout. */
/* STSTATUS leaves columns 448..639 free between the font and the map.
   Chart controls use the lower bank, portraits the upper. In the first
   two lower pages every chart part starts at row 89 or later. The map
   palette uses rows 0..2 there and the 54 portrait palettes use 4..57.
   The third lower page (x >= 576) is clear of both palette strips. */
#define CHART_TILES_X 448
#define CHART_TILES_Y 256
#define CHART_PORTRAITS_X 448
#define CHART_PORTRAITS_Y 0
#define CHART_PALETTE_X 320
#define CHART_PALETTE_Y 260

#endif
