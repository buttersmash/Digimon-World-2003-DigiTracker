/* Use the pause menu's animation and party state. The Lab owns the chart. */
#include "menus/evolution_tracker.h"
#include "menus/digimon_lab/chart_resources.inc.c"
#include "menus/digimon_lab/tracker.inc.c"

typedef struct TrackerScreen {
    TASK_HEADER(TrackerScreen);
    PanelAnim panel;
} TrackerScreen;

static void updateTrackerScreen(TrackerScreen *screen, Task **tracker) {
    s32 width;
    switch (screen->state) {
    case TASK_INIT:
        if (STSTATUS_updateFade(&screen->panel)) {
            *tracker = createTracker();
            screen->nextState(screen);
            return;
        }
        break;
    case TASK_RUN:
        if (*tracker != NULL && (*tracker)->state != TASK_KILL) { return; }
        STSTATUS_startFade(&screen->panel, 0);
        screen->nextState(screen);
        break;
    case TASK_DONE:
        if (STSTATUS_updateFade(&screen->panel)) {
            screen->setState(screen, TASK_KILL);
            return;
        }
        break;
    case TASK_KILL:
        return;
    }
    /* Use the same horizontal expansion as the Items panel. Delay text
       and controller input until the full window is visible. */
    width = (304 * screen->panel.level) / ONE;
    if (width > 2) {
        trackerTile(GFX.funcs.getLayer(SCREEN_LAYER), 312 - width, 5, width, 231, 104, 104, 208, 6);
        trackerTile(GFX.funcs.getLayer(SCREEN_LAYER), 313 - width, 6, width - 2, 229, 0, 0, 32, 5);
    }
}

static Task *createTrackerScreen(void) {
    TrackerScreen *screen = createTask(updateTrackerScreen, sizeof(TrackerScreen), sizeof(Task *));
    screen->panel.duration = 10;
    STSTATUS_startFade(&screen->panel, 1);
    return (Task *)screen;
}
