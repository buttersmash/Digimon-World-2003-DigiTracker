/* The field and status overlays share this extension to the stock menu.
   Keep the extra window outside options[6] so Card Folders keeps its slot. */
#include "menus/chart_assets.h"

/* isLoading queues any missing file. Check all three even if one is busy
   so the CD can read them while the normal menu panels animate. */
static s32 trackerAssetsReady(void) {
    s32 pending = FILE_CACHE.isLoading(FILE_LAB_SPRITES);
    pending |= FILE_CACHE.isLoading(FILE_LAB_SPRITES + 1);
    pending |= FILE_CACHE.isLoading(TEXT_FILE(TEXT_DIGI_LAB));
    return !pending;
}

typedef struct TrackerPauseWindows {
    FieldMenuWindows menu;
    TextWindow *tracker;
} TrackerPauseWindows;

/* The original five- and six-row frames use the same middle and bottom
   tiles. Repeat one middle row, moving the bottom edge down by 14 pixels.
   These are the offsets and part references of a single SpriteDrawer frame. */
static struct {
    s32 partsOffset, idsOffset, frameOffset;
    SpritePart parts[4];
    u8 ids[4];
    s16 count, palette, blend;
    s16 cells[8][3];
} trackerMenuEdge = {
    12, 68, 72,
    {
        {256, 107, 40, 14, 48, 154, 0}, {280, 121, 40, 14, 48, 154, 0},
        {256, 121, 40, 20, 48, 154, 0}, {280, 121, 40, 20, 48, 154, 0}
    },
    {0}, 8, 0, -1,
    {
        {0, 0, 0}, {1, 40, 0}, {1, 80, 0}, {1, 120, 0},
        {2, 0, 14}, {3, 40, 14}, {3, 80, 14}, {3, 120, 14}
    }
};

static void drawTrackerRow(FieldMenu *menu) {
    SpriteDrawer sprite;
    PanelAnim *panel = &menu->panels[1];
    s32 level = panel->level;
    /* updateFieldMenu advances this panel on its opening and closing frames.
       Match the next width without advancing the original animation twice. */
    if (panel->active && (menu->substate == 1 || menu->substate == 5)) {
        level += panel->step;
    }
    if (level <= 0) { return; }
    if (level > ONE) { level = ONE; }
    initSpriteDrawer(&sprite);
    sprite.setTexture(320, 0);
    sprite.setLayerId(menu->layerId, menu->depth);
    sprite.setFollowScroll(0);
    STRETCH_SPRITE(sprite, level, 320, 82);
    sprite.draw(&trackerMenuEdge, 0, 168, 34 + 14 * menu->count);
}

static void updateTrackerPause(FieldMenu *menu, TrackerPauseWindows *win) {
    /* Font 1 codes for "DIGITRACKER", matching the other list entries. */
    static u8 title[] = {17, 22, 20, 22, 33, 31, 14, 16, 24, 18, 31, 0};
    s32 choosing = menu->state == TASK_RUN && menu->substate == 3;

    /* The ordering table draws the first packet at a depth last. Submit the
       extension before the stock panel so it covers only its bottom border,
       behind every text window and the cursor at depth zero. */
    if (menu->state == TASK_RUN) {
        drawTrackerRow(menu);
    }
    /* Only the cursor code sees the additional row. The original option
       creation, labels and cleanup always use the stock count. */
    if (choosing) { menu->count++; }
    updateFieldMenu(menu, &win->menu);
    if (choosing) {
        menu->count--;
        /* The field wipe is long enough to read the chart before entering
           STSTATUS. In the blue menu all textures are already resident. */
        if (menu->substate == 4 && menu->step == 0 && PAD_PRESSED(PAD_CROSS)) {
            trackerAssetsReady();
        }
    }
    if (menu->state != TASK_RUN) { return; }
    if (menu->substate == 2 && !win->tracker) {
        win->tracker = createTextWindow(menu->layerId, 1, 189, 49 + menu->count * 14);
        win->tracker->setString(win->tracker, title, -1);
    } else if (menu->substate == 5 && win->tracker) {
        win->tracker->setVisible(win->tracker, 0);
    }
}

FieldMenu *OVL_NAME(createTrackerPause)(s32 layer, s32 cursor) {
    FieldMenu *menu;
    if (GAME.party[0] < 0 && GAME.party[1] < 0 && GAME.party[2] < 0) {
        return createFieldMenu(layer, cursor);
    }
    menu = createTask(updateTrackerPause, sizeof(FieldMenu), sizeof(TrackerPauseWindows));
    menu->layerId = layer;
    menu->depth = 1;
    menu->cursor = cursor;
    return menu;
}
