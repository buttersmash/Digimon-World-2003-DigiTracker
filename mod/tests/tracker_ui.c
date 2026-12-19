/* Runs the real tracker UI against a small fake engine to verify spoiler gates. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menus/evolution_tracker.h"

#define TASK_HEADER(Type) int state; void *children; void (*nextState)(struct Type *); void (*setState)(struct Type *, int); void (*update)()
typedef struct Task { TASK_HEADER(Task); } Task;
typedef struct TextWindow {
    void (*setString)(); void (*setPalette)(); void (*setVisible)(); void (*setRightAlign)();
    void (*setText)(); void (*setPos)(); int x, y;
    char text[512]; int named; int visible; int layerId;
} TextWindow;
#define PARTY_SIZE 3
#define PARTNER_COUNT 8
#define PARTNER_ENTRY_COUNT 44
typedef struct { int id, level; } PartnerEntry;
typedef struct { char name[24]; short stats[19]; PartnerEntry entries[PARTNER_ENTRY_COUNT]; } PartnerStats;
typedef struct { int id; int nameId; } TestDigimon;
typedef unsigned long u_long;
typedef struct { int x, y, w, h, r, g, b; } TILE;
typedef struct { int x, y, w, h; } RECT;
typedef struct Layer {
    u_long *(*getOtEntry)();
    void (*setBgColor)(); void (*setOffset)();
    int x, y, alive;
} Layer;
typedef struct { int frames[7]; } PartnerAnim;
typedef struct SpriteDrawer {
    void (*setClutRow)(int);
    void (*setTexture)(); void (*setAltClut)(); void (*setLayer)(); void (*setPivot)(); void (*setScale)(); void (*draw)();
} SpriteDrawer;
static struct { struct { PartnerStats *(*getPartnerStats)(); int (*getPartyMember)(); } funcs; } GAME;
static struct { void *(*load)(); void *(*getEntry)(); } FILE_CACHE;
static PartnerAnim STSTATUS_partnerAnims[8];
static struct { struct { int (*getTime)(void); Layer *(*getLayer)(); void *(*getPrim)(); void (*setPrim)(); Layer *(*createLayer)(); int (*destroyLayer)(); } funcs; } GFX;
static struct { void (*playSound)(); } SOUND;
static TestDigimon DIGIMON_DATA[55];
static unsigned int buttons;
#define PAD_UP 0
#define PAD_DOWN 1
#define PAD_LEFT 2
#define PAD_RIGHT 3
#define PAD_L1 4
#define PAD_R1 5
#define PAD_SQUARE 6
#define PAD_TRIANGLE 7
#define PAD_PRESSED(button) (buttons & (1U << (button)))
#define PAD_REPEATED(button) 0
#define TASK_INIT 0
#define TASK_RUN 1
#define TASK_KILL 3
#define FIRST_ENTRY_ID 3
#define SCREEN_LAYER 0
#define PALETTE_WHITE 0
#define PALETTE_YELLOW 1
#define PALETTE_GREEN 2
#define PALETTE_BLUE 3
#define FILE_LAB_SPRITES 0
#define FILE_STATUS_SPRITES 1
#define TEXT_DIGIMON_NAMES 1
#define TEXT_DIGI_LAB 2
#define TEXT_FILE(id) (id)
#define SOUND_MENU_CANCEL 0
#define SOUND_MENU_CONFIRM 1
#define SOUND_MENU_MOVE 2
#define SOUND_CARD_001 3
#define setRECT(rect,a,b,c,d) (*(rect) = (RECT){a,b,c,d})
#define setTile(t) ((void)(t))
#define setXY0(t,a,b) ((t)->x=(a),(t)->y=(b))
#define setWH(t,a,b) ((t)->w=(a),(t)->h=(b))
#define setRGB0(t,red,green,blue) ((t)->r=(red),(t)->g=(green),(t)->b=(blue))
#define addPrim(ot,t) ((void)(ot),(void)(t))
static char *CURSOR_FRAMES[] = {"\x81\x85", "\x81\x86", "\x81\x87", "\x81\x88", "\x81\x87"};
static int ticks, clutRow, lastPose, cursorWrites;
static int getTime(void) { return 1000 + ticks; }
static void setClutRow(int row) { clutRow = row; }
static int partnerIcons[2], shoulders[2];
static int questionMarks, statReads, lookups, strings, portraitLookups;
static int findDigimon(int id) { lookups++; return id >= 1000 && id < 1052 ? id - 1000 : -1; }

static void *createTask(void (*update)(), int size, int children);
static TextWindow *createTextWindow(int layer, int style, int x, int y);
static void initSpriteDrawer(SpriteDrawer *sprite);
static int trackerPortraitFrame(int id);
#include "menus/digimon_lab/tracker.inc.c"

static PartnerStats partnerStats[2];
static int party[] = {0, -1, 1};
static int drawnFrame, portraitDraws;
static int upArrows, downArrows;
static TILE primitives[2048];
static TILE *nextPrimitive = primitives;

static void nextState(Task *task) { task->state++; }
static void setState(Task *task, int state) { task->state = state; }
static void *createTask(void (*update)(), int size, int children) {
    Task *task = calloc(1, size);
    task->children = calloc(1, children);
    task->update = update;
    task->nextState = nextState;
    task->setState = setState;
    return task;
}
static void string(TextWindow *window, const unsigned char *data, int index) {
    int n = 0, c;
    strings++;
    window->visible = 1;
    window->named = index >= 0;
    if (index >= 0) { snprintf(window->text, sizeof(window->text), "FORM_%d", index); return; }
    while ((c = *data++) != 0) {
        if (c >= 4 && c <= 13) { c = '0' + c - 4; }
        else if (c >= 14 && c <= 39) { c = 'A' + c - 14; }
        else if (c >= 40 && c <= 65) { c = 'a' + c - 40; }
        else if (c == 230) { c = '?'; }
        else if (c == 231) { c = '!'; }
        else if (c == 1 || c == 2) {
            int code = *data++;
            c = c == 2 ? '\n' : code == 15 ? '/' : code == 26 ? '-' : code == 7 ? ':' : code == 5 ? '.' :
                code == 0x32 ? '#' : code == 0x34 ? '^' : ' ';
        }
        window->text[n++] = c;
    }
    window->text[n] = 0;
}
static void cursorText(TextWindow *window, char *text) {
    cursorWrites++;
    window->visible = 1;
    strcpy(window->text, text);
}
static void position(TextWindow *window, int x, int y) { window->x = x; window->y = y; }
static void palette(TextWindow *window, int value) { (void)window; (void)value; }
static void visible(TextWindow *window, int value) { window->visible = value; }
static TextWindow *createTextWindow(int layer, int style, int x, int y) {
    TextWindow *window = calloc(1, sizeof(*window));
    window->layerId = layer;
    position(window, x, y);
    assert(style == 1); /* smaller fonts lack spaces and palette rows */
    assert(x >= 0 && x < 312 && y >= 5 && y + 14 <= 233);
    window->setString = string; window->setPalette = palette; window->setVisible = visible;
    window->setText = cursorText; window->setPos = position;
    window->setRightAlign = palette;
    return window;
}
static PartnerStats *getStats(int partner) { statReads++; assert(partner == 0 || partner == 1); return &partnerStats[partner]; }
static int member(int index) { assert(index >= 0 && index < PARTY_SIZE); return party[index]; }
static int labSheets[3];
static void *load(int id) { return &labSheets[id == (FILE_STATUS_SPRITES << 16) ? 2 : id & 1]; }
static int trackerPortraitFrame(int id) { portraitLookups++; return id - 1000; }
static void texture(int x, int y) { (void)x; (void)y; }
static int spriteScale;
static void scale(int x, int y, int z) { assert(x == y && z == 4096); spriteScale = x; }
static void draw(void *sheet, int frame, int x, int y) {
    assert(x >= 0 && x < 320 && y >= 0 && y < 240);
    if (sheet == &labSheets[2]) {
        assert((frame >= 7 && frame <= 10) || (frame >= 14 && frame <= 16));
        lastPose = frame;
        partnerIcons[frame >= 14]++;
        return;
    }
    if (sheet == &labSheets[0]) {
        if (frame == 0x45 || frame == 0x46) {
            assert(x == (frame == 0x45 ? 18 : 266) && y == 13);
            assert(clutRow == (ticks / 8) % 4);
            shoulders[frame - 0x45]++;
            return;
        }
        assert(!clutRow && frame != 0x47);
        if (frame == 0x25 || frame == 0x26) { assert(y == 5); return; }
        if (frame == 0x49) {
            assert(x == 144 && y == 47 && spriteScale == 8192);
            questionMarks++;
            return;
        }
        assert(x == 64 && (frame == 0x34 || frame == 0x35));
        if (frame == 0x34) {
            assert(y + 8 <= TRACKER_LIST_TOP);
            upArrows++;
        } else {
            assert(y >= TRACKER_LIST_TOP + (TRACKER_ROWS - 1) * TRACKER_ROW_STEP + 16 && y + 8 <= 233);
            downArrows++;
        }
        return;
    }
    assert(sheet == &labSheets[1] && x == 144 && y == 47 && spriteScale == 8192);
    drawnFrame = frame; portraitDraws++;
}
static void spriteLayer(Layer *layer, int depth) { assert(layer->alive && (depth == 1 || depth == 4)); }
static void initSpriteDrawer(SpriteDrawer *out) {
    out->setClutRow = setClutRow;
    out->setTexture = texture; out->setAltClut = texture; out->setLayer = spriteLayer;
    out->setPivot = texture; out->setScale = scale; out->draw = draw;
}
static u_long *getOt(Layer *layer, int depth) { (void)layer; (void)depth; static u_long value; return &value; }
static Layer layers[3];
static Layer *getLayer(int id) { assert(id >= 0 && id < 3 && layers[id].alive); return &layers[id]; }
static void offset(Layer *layer, int x, int y) { layer->x = x; layer->y = y; }
static void background(Layer *layer, int r, int g, int b) { assert(layer->alive && !r && !g && !b); }
static Layer *createLayer(RECT *rect, int shift, int id) {
    assert(rect->w == 320 && rect->h == 240 && shift == 3 && id >= 0 && id < 3 && !layers[id].alive);
    layers[id] = (Layer){getOt, background, offset, 0, 0, 1};
    return &layers[id];
}
static int destroyLayer(int id) { getLayer(id)->alive = 0; return 1; }
static void *getPrim(void) { assert(nextPrimitive < primitives + 2048); return nextPrimitive; }
static void setPrim(void *next) { nextPrimitive = next; }
static int cues[4];
static void sound(int id) { assert(id >= 0 && id < 4); cues[id]++; }

static TrackerWindows *switchPartner(TrackerTask *tracker, int direction) {
    TrackerWindows *both = tracker->children;
    int from = tracker->active;
    int move = cues[SOUND_MENU_MOVE], card = cues[SOUND_CARD_001];
    buttons = 1U << (direction > 0 ? PAD_R1 : PAD_L1);
    for (int i = 1; i <= TRACKER_FRAMES + 1; i++) {
        nextPrimitive = primitives;
        trackerUpdate(tracker, both);
        buttons = 0;
        assert(tracker->active == 1 - from);
        if (i <= TRACKER_FRAMES) {
            assert(both[from].title->visible && both[1 - from].title->visible);
            int front = i < TRACKER_HALF ? from : 1 - from;
            assert(both[front].partner->layerId == TRACKER_FRONT_LAYER);
            assert(both[1 - front].partner->layerId == TRACKER_BACK_LAYER);
            assert(layers[TRACKER_FRONT_LAYER].x * direction * (front == from ? -1 : 1) > 0);
            assert(layers[TRACKER_BACK_LAYER].x * layers[TRACKER_FRONT_LAYER].x < 0);
        }
        assert(cues[SOUND_MENU_MOVE] == move + 1);
        assert(cues[SOUND_CARD_001] == card + (i >= TRACKER_HALF));
    }
    assert(!tracker->shuffleFrame && !both[from].title->visible);
    assert(both[1 - from].partner->layerId == SCREEN_LAYER);
    return &both[tracker->active];
}

static void tap(TrackerTask *tracker, unsigned int keys, int frames) {
    TrackerWindows *windows = tracker->children;
    buttons = keys;
    for (int i = 0; i < frames; i++) {
        nextPrimitive = primitives;
        trackerUpdate(tracker, windows);
        buttons = 0;
        if (tracker->shuffleFrame) {
            int incoming = tracker->shuffleFrame > TRACKER_HALF;
            assert(windows[tracker->active].title->layerId == (incoming ? TRACKER_FRONT_LAYER : TRACKER_BACK_LAYER));
            assert(windows[1 - tracker->active].title->layerId == (incoming ? TRACKER_BACK_LAYER : TRACKER_FRONT_LAYER));
        } else {
            assert(!windows[1 - tracker->active].title->visible);
            assert(windows[tracker->active].title->layerId == SCREEN_LAYER);
        }
    }
}

int main(void) {
    TrackerTask *tracker;
    TrackerWindows *win;
    int i, x, y, reads, before, writes, scans;
    STSTATUS_partnerAnims[0] = (PartnerAnim){{7, 8, 9, 10, 9, 8, -1}};
    STSTATUS_partnerAnims[1] = (PartnerAnim){{14, 15, 16, 15, -1, -1, -1}};
    GFX.funcs.getTime = getTime;
    GAME.funcs.getPartnerStats = getStats; GAME.funcs.getPartyMember = member;
    FILE_CACHE.load = load; FILE_CACHE.getEntry = load;
    GFX.funcs.getLayer = getLayer; GFX.funcs.getPrim = getPrim; GFX.funcs.setPrim = setPrim;
    GFX.funcs.createLayer = createLayer; GFX.funcs.destroyLayer = destroyLayer;
    createLayer(&(RECT){0, 0, 320, 240}, 3, SCREEN_LAYER);
    SOUND.playSound = sound;
    for (i = 0; i < 55; i++) { DIGIMON_DATA[i].id = 1000 + i; DIGIMON_DATA[i].nameId = i; }
    tracker = (TrackerTask *)createTracker();
    win = tracker->children;
    partnerStats[0].stats[0] = 1;
    trackerUpdate(tracker, win);
    assert(win->cursor->visible && !strcmp(win->cursor->text, CURSOR_FRAMES[0]));
    assert(win->cursor->y == TRACKER_LIST_TOP + 2);
    assert(shoulders[0] == 1 && shoulders[1] == 1 && partnerIcons[0] == 1 && !partnerIcons[1]);
    assert(!strcmp(win->title->text, "DigiTracker"));
    assert(!strcmp(win->left->text, "FORM_41") && !strcmp(win->right->text, "FORM_42"));
    assert(win->left->x == 34 && win->right->x == 271 && win->left->y == 8 && win->right->y == 8);
    assert(win->cursor->x == 13 && win->list[0]->x == 26 && win->list[7]->y == 209);
    assert(win->name->x == 217 && win->unlockedLabel->x == 16);
    assert(win->labels[0]->x == 141 && win->values[0]->x == 301);
    assert(win->values[TRACKER_REQUIREMENT_COUNT - 1]->y + 21 < 233);
    assert(strcmp(win->name->text, "???") == 0 && !win->name->named);
    assert(strcmp(win->status->text, "LOCKED") == 0);
    assert(portraitDraws == 0 && !win->hint->visible);
    assert(strcmp(win->values[0]->text, "1/5") == 0);
    assert(!strcmp(win->unlockedLabel->text, "Unlocked"));
    assert(tracker->card.count == 1 && !win->list[1]->visible && !strcmp(win->unlockedCount->text, "0/1"));
    assert(tracker->card.widths[0] == 32 && questionMarks == 1 && !portraitLookups);
    reads = statReads; writes = strings;
    before = nextPrimitive - primitives;
    assert(before > 0 && before <= 48);
    for (i = 1; i <= 120; i++) {
        int phase = i % 56;
        ticks = i;
        nextPrimitive = primitives;
        trackerUpdate(tracker, win);
        assert(!strcmp(win->cursor->text, CURSOR_FRAMES[phase < 32 ? 0 : 1 + (phase - 32) / 6]));
        assert(lastPose == STSTATUS_partnerAnims[0].frames[(i / 13) % 6]);
        assert(nextPrimitive - primitives == before);
    }
    assert(cursorWrites == 11 && shoulders[0] == 121 && shoulders[1] == 121);
    assert(questionMarks == 121 && statReads == reads && strings == writes && lookups == 0);
    assert(!upArrows && !downArrows);

    partnerStats[0].stats[0] = 5;
    trackerLoadPartner(tracker, win); trackerRefresh(tracker, win, -1); trackerDraw(tracker);
    assert(strcmp(win->name->text, "???") == 0);
    assert(strcmp(win->status->text, "READY") == 0);
    assert(win->hint->visible && strcmp(win->hint->text, "Earn EXP") == 0);
    assert(strcmp(win->values[0]->text, "5/5") == 0);
    assert(tracker->card.count == 1 && !win->list[1]->visible && !strcmp(win->unlockedCount->text, "0/1"));
    assert(portraitDraws == 0 && questionMarks == 122 && !portraitLookups);
    partnerStats[0].stats[0] = 42;
    partnerStats[0].entries[4] = (PartnerEntry){1008, 1};
    trackerLoadPartner(tracker, win); trackerRefresh(tracker, win, -1); trackerDraw(tracker);
    assert(strcmp(win->name->text, "FORM_8") == 0 && win->name->named);
    assert(strcmp(win->status->text, "UNLOCKED") == 0 && !win->hint->visible);
    assert(!strcmp(win->unlockedCount->text, "1/3"));
    assert(STGDGLAB_trackerEvolutionLists[0][tracker->recipes[2]].value == 20);
    assert(!win->list[3]->visible);
    assert(portraitDraws == 1 && drawnFrame == 8 && questionMarks == 122);
    assert(strcmp(win->values[0]->text, "5/5") == 0 && tracker->card.widths[0] == TRACKER_BAR_WIDTH);
    assert(tracker->card.progress.requirements[0].current == 42 && partnerStats[0].stats[0] == 42);

    /* The same target remains concealed on a different partner. */
    for (i = 1; i < 44; i++) { partnerStats[1].entries[i] = (PartnerEntry){1008 + i, 99}; }
    win = switchPartner(tracker, 1);
    assert(tracker->partner == 1 && tracker->member == 2 && party[1] == -1);
    assert(tracker->card.count == TRACKER_RECIPE_COUNT);
    assert(!strcmp(win->unlockedCount->text, "43/44"));
    assert(!upArrows && downArrows == TRACKER_FRAMES + 1);
    downArrows = 0;
    reads = statReads; scans = lookups;
    buttons = 1U << PAD_RIGHT; trackerUpdate(tracker, tracker->children);
    assert(upArrows == 1 && downArrows == 1);
    buttons = 1U << PAD_DOWN; trackerUpdate(tracker, tracker->children);
    assert(win->cursor->visible && win->cursor->y == TRACKER_LIST_TOP + TRACKER_ROW_STEP + 2);
    assert(partnerIcons[1] == TRACKER_FRAMES + 3);
    assert(tracker->card.selected == 9 && statReads == reads && lookups == scans);
    assert(!strcmp(win->unlockedCount->text, "43/44"));
    win = switchPartner(tracker, -1);
    assert(tracker->card.selected == 0 && tracker->partner == 0);
    assert(!strcmp(win->unlockedCount->text, "1/3"));
    win = switchPartner(tracker, 1);
    assert(tracker->card.selected == 9 && tracker->partner == 1);
    for (i = 0; i < tracker->card.count; i++) {
        if (STGDGLAB_trackerEvolutionLists[1][tracker->recipes[i]].digimon == 9) { tracker->card.selected = i; break; }
    }
    assert(i < tracker->card.count);
    portraitDraws = 0;
    trackerRefresh(tracker, win, -1); trackerDraw(tracker);
    assert(strcmp(win->name->text, "???") == 0 && !win->name->named);
    assert(portraitDraws == 0);
    before = questionMarks; reads = statReads;
    buttons = 1U << PAD_SQUARE; trackerUpdate(tracker, tracker->children); buttons = 0;
    assert(tracker->state == TASK_RUN && win->name->visible && !win->name->named);
    assert(!cues[SOUND_MENU_CONFIRM] && win->cursor->visible);
    assert(win->unlockedCount->visible && !strcmp(win->unlockedCount->text, "43/44"));
    assert(questionMarks == before + 1 && reads == statReads);

    /* Every position, including exact multiples of eight and short last pages. */
    for (x = 0; x <= TRACKER_RECIPE_COUNT; x++) {
        tracker->card.count = x;
        for (y = 0; y < (x ? x : 1); y++) {
            tracker->card.selected = y;
            nextPrimitive = primitives;
            upArrows = downArrows = 0;
            trackerDraw(tracker);
            assert(upArrows == (y >= 8));
            assert(downArrows == (x > 0 && y / 8 < (x - 1) / 8));
        }
    }

    /* Leave each form unowned in turn, with every prerequisite available. */
    before = portraitLookups;
    for (x = 0; x < TRACKER_STAT_COUNT; x++) { partnerStats[1].stats[x] = x == 0 ? 42 : 999; }
    for (i = 0; i < TRACKER_RECIPE_COUNT; i++) {
        for (x = 0; x < TRACKER_RECIPE_COUNT; x++) {
            partnerStats[1].entries[x] = x == i ? (PartnerEntry){0, 0} : (PartnerEntry){1008 + x, 99};
        }
        trackerLoadPartner(tracker, win);
        for (y = 0; y < tracker->card.count; y++) {
            if (STGDGLAB_trackerEvolutionLists[1][tracker->recipes[y]].digimon == i + 9) { break; }
        }
        assert(y < tracker->card.count);
        tracker->card.selected = y;
        nextPrimitive = primitives;
        questionMarks = 0;
        trackerRefresh(tracker, win, -1);
        trackerDraw(tracker);
        assert(!tracker->card.progress.unlocked && !win->name->named && strcmp(win->name->text, "???") == 0);
        assert(!win->list[y % TRACKER_ROWS]->named && strcmp(win->list[y % TRACKER_ROWS]->text, "???") == 0);
        assert(!portraitDraws && portraitLookups == before);
        assert(questionMarks == 1);
        for (x = 0; x < tracker->card.progress.count; x++) {
            const TrackerRequirement *need = &tracker->card.progress.requirements[x];
            char expected[32];
            int actual = need->form ? 99 : (need->stat == 7 ? 42 : 999);
            assert(need->current == actual);
            snprintf(expected, sizeof(expected), "%s%d/%d", need->form ? "LV " : "",
                     actual > need->target ? need->target : actual, need->target);
            assert(strcmp(win->values[x]->text, expected) == 0);
        }
    }
    partnerStats[1].entries[43] = (PartnerEntry){1051, 99};
    trackerLoadPartner(tracker, win);
    assert(!strcmp(win->unlockedCount->text, "44/44"));
    assert(portraitDraws == 0);
    party[0] = -1;
    buttons = 1U << PAD_R1; trackerUpdate(tracker, tracker->children);
    assert(!tracker->shuffleFrame && cues[SOUND_CARD_001] == 3);
    party[0] = 0;
    /* A reverse press on any pose must return to the original partner. */
    for (i = 1; i <= TRACKER_FRAMES; i++) {
        tap(tracker, 1U << PAD_L1, i);
        tap(tracker, 1U << PAD_R1, TRACKER_FRAMES + 1);
        assert(!tracker->shuffleFrame && tracker->partner == 1 && !tracker->queued);
    }
    tap(tracker, 1U << PAD_L1, 4);
    tap(tracker, 1U << PAD_L1, 2 * TRACKER_FRAMES + 2);
    assert(!tracker->shuffleFrame && tracker->partner == 1 && !tracker->queued);
    tap(tracker, 1U << PAD_L1, 3);
    tap(tracker, 1U << PAD_SQUARE, 1);
    assert(tracker->shuffleFrame && tracker->partner == 0 && !cues[SOUND_MENU_CONFIRM]);
    tap(tracker, 0, TRACKER_FRAMES);
    assert(!tracker->shuffleFrame && tracker->partner == 0);
    tap(tracker, 1U << PAD_R1, TRACKER_FRAMES + 1);
    buttons = 1U << PAD_L1; trackerUpdate(tracker, tracker->children);
    assert(tracker->shuffleFrame && tracker->partner == 0);
    buttons = 1U << PAD_TRIANGLE; trackerUpdate(tracker, tracker->children);
    assert(tracker->state == TASK_KILL);
    assert(!tracker->shuffleFrame);
    trackerUpdate(tracker, tracker->children);
    assert(layers[0].alive && !layers[1].alive && !layers[2].alive);
    party[0] = party[2] = -1;
    assert(trackerMember(0, 1) == -1 && trackerMember(2, -1) == -1);
    puts("PASS: animated cursor, shoulder palettes, partner poses, mirrored shuffles, both sound cues, rapid taps, Square ignored and Triangle exits mid-switch, layer cleanup, counters, arrows, spoiler gates, capped progress and cursor memory.");
    return 0;
}
