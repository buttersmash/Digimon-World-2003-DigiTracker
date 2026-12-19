#ifndef DW3_CHART_ASSETS_H
#define DW3_CHART_ASSETS_H

/* The Lab sprite sheet is followed by its texture archive. The field
   menu can queue both without linking the Lab or changing game mode. */
#if VERSION_US || VERSION_JP
#define FILE_LAB_SPRITES 0x2B6
#elif VERSION_EU
#define FILE_LAB_SPRITES 0x2C5
#endif

#endif
