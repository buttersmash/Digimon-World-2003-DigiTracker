/* Reuse the original arrows, partner portraits and locked icon in Status. */
#include "menus/chart_vram.h"

static void loadChartTextures(void) {
    TimLoader loader;

    initTimLoader(&loader);
    loader.setImagePos(CHART_TILES_X, CHART_TILES_Y);
    loader.loadArchive(FILE_CACHE.getEntry((FILE_LAB_SPRITES + 1) << 16));
    loader.setImagePos(CHART_PORTRAITS_X, CHART_PORTRAITS_Y);
    loader.setClutPos(CHART_PALETTE_X, CHART_PALETTE_Y);
    loader.setBufferSize(0x10000);
    loader.loadArchive(FILE_CACHE.getEntry(((FILE_LAB_SPRITES + 1) << 16) + 2));
}

/* Only the ID to portrait mapping is needed. The build fills this table
 * from the pinned Lab source without linking its screens or recipes. */
static const struct { s16 id, frame; } trackerPortraits[] = {
#include "shared/tracker_portraits.inc.c"
};

static s32 trackerPortraitFrame(s32 id) {
    s32 i;
    for (i = 0; trackerPortraits[i].id; i++) {
        if (trackerPortraits[i].id == id) { return trackerPortraits[i].frame; }
    }
    return 0;
}
