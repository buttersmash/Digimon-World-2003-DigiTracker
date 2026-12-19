/* Read-only DigiTracker screen in the Status overlay. */
#include "menus/chart_vram.h"
#include "tracker_logic.inc.c"

#define EVOLUTION_TABLE STGDGLAB_trackerEvolutionLists
#include "shared/evolution_data.inc.c"
#undef EVOLUTION_TABLE

#define TRACKER_ROWS 8
#define TRACKER_LIST_TOP 67
#define TRACKER_ROW_STEP 20
#define TRACKER_PORTRAIT_X 144
#define TRACKER_PORTRAIT_Y 47
#define TRACKER_NEED_Y(i) (143 + 29 * (i))
#define TRACKER_BAR_WIDTH 160
#define TRACKER_L1_X 18
#define TRACKER_ARROW_Y 13
#define TRACKER_R1_X (320 - TRACKER_L1_X - 36)
#define TRACKER_POSE_TICKS 13 /* Status / Items */
#define TRACKER_BACK_LAYER (SCREEN_LAYER + 1)
#define TRACKER_FRONT_LAYER (SCREEN_LAYER + 2)

/* The partner that is sliding underneath needs only its visible controls.
 * The old text remains in its own set of child windows until the slide ends. */
typedef struct TrackerCard {
    s32 selected;
    s32 count;
    TrackerProgress progress;
    s32 widths[TRACKER_REQUIREMENT_COUNT];
    s32 portrait;
    const PartnerAnim *anim;
    s32 poseCount;
    s32 cursorFrame;
} TrackerCard;

typedef struct TrackerTask {
    TASK_HEADER(TrackerTask);
    s32 member;
    s32 partner;
    u8 selection[PARTY_SIZE];
    u8 recipes[TRACKER_RECIPE_COUNT];
    u32 startTime;
    TrackerSnapshot snapshot;
    TrackerCard card;
    TrackerCard outgoing;
    s32 shuffleFrame;
    s32 direction;
    s32 queued;
    s32 active;
    Layer *back;
    Layer *front;
} TrackerTask;

/* All fields are child tasks, so the normal task destructor owns them. */
typedef struct TrackerWindows {
    TextWindow *title;
    TextWindow *partner;
    TextWindow *name;
    TextWindow *status;
    TextWindow *hint;
    TextWindow *unlockedLabel;
    TextWindow *requirements;
    TextWindow *list[TRACKER_ROWS];
    TextWindow *labels[TRACKER_REQUIREMENT_COUNT];
    TextWindow *values[TRACKER_REQUIREMENT_COUNT];
    TextWindow *unlockedCount;
    TextWindow *left;
    TextWindow *right;
    TextWindow *cursor;
} TrackerWindows;

/* setString(-1) copies these font codes immediately into its own buffer. */
static void STGDGLAB_trackerText(TextWindow *window, const char *ascii) {
    u8 encoded[80]; /* longest label is 20 characters, at most two bytes each */
    s32 n;
    u8 c;

    n = 0;
    while (*ascii && n < (s32)sizeof(encoded) - 3) {
        c = *ascii++;
        if (c >= '0' && c <= '9') {
            encoded[n++] = c - '0' + 4;
        } else if (c >= 'A' && c <= 'Z') {
            encoded[n++] = c - 'A' + 14;
        } else if (c >= 'a' && c <= 'z') {
            encoded[n++] = c - 'a' + 40;
        } else if (c == '?') {
            encoded[n++] = 230;
        } else if (c == '!') {
            encoded[n++] = 231;
        } else {
            encoded[n++] = c == '\n' ? 2 : 1;
            switch (c) {
            case '\n': encoded[n++] = 1; break;
            case '/': encoded[n++] = 15; break;
            case '-': encoded[n++] = 26; break;
            case ':': encoded[n++] = 7; break;
            case '.': encoded[n++] = 5; break;
            default: encoded[n++] = 1; break;
            }
        }
    }
    encoded[n] = 0;
    window->setString(window, encoded, -1);
}

static char *trackerNumber(char *out, s32 number) {
    char digits[12];
    s32 n;
    if (number < 0) {
        number = 0;
    }
    n = 0;
    do {
        digits[n++] = '0' + number % 10;
        number /= 10;
    } while (number != 0);
    while (n != 0) {
        *out++ = digits[--n];
    }
    return out;
}

static void trackerFraction(TextWindow *window, s32 current, s32 target, s32 level) {
    char buffer[32];
    char *p = buffer;
    if (level) { *p++ = 'L'; *p++ = 'V'; *p++ = ' '; }
    p = trackerNumber(p, current);
    *p++ = '/';
    p = trackerNumber(p, target);
    *p = 0;
    STGDGLAB_trackerText(window, buffer);
}

static void trackerSnapshot(TrackerSnapshot *snapshot, PartnerStats *stats) {
    PartnerEntry *entry;
    s32 i;
    s32 index;
    for (i = 0; i < TRACKER_STAT_COUNT; i++) {
        snapshot->stats[i] = stats->stats[i];
    }
    for (i = 0; i < TRACKER_FORM_COUNT; i++) {
        snapshot->levels[i] = 0;
    }
    /* Walk the save once. Only occupied slots need an ID lookup. */
    for (i = 0; i < PARTNER_ENTRY_COUNT; i++) {
        entry = &stats->entries[i];
        if (entry->id >= FIRST_ENTRY_ID) {
            index = findDigimon(entry->id);
            if ((u32)index < TRACKER_FORM_COUNT && !snapshot->levels[index]) {
                snapshot->levels[index] = entry->level > 0 ? entry->level : 1;
            }
        }
    }
}

static void trackerName(TextWindow *window, TrackerTask *tracker, s32 form) {
    if (form >= 1 && form <= TRACKER_FORM_COUNT && tracker->snapshot.levels[form - 1] > 0) {
        window->setString(window, FILE_CACHE.load(TEXT_FILE(TEXT_DIGIMON_NAMES)), DIGIMON_DATA[form - 1].nameId);
    } else {
        STGDGLAB_trackerText(window, "???");
    }
}

static const char *trackerStatName(s32 selector) {
    static const char *names[] = {
        "", "Strength", "Defense", "Spirit", "Wisdom", "Speed", "Charisma",
        "Partner level", "Fire resist.", "Water resist.", "Ice resist.", "Wind resist.",
        "Thunder resist.", "Machine resist.", "Dark resist.",
    };
    return selector >= 1 && selector <= 14 ? names[selector] : "Stat";
}

/* Rebuild the visible branch index only when entering or changing partner. */
static void trackerLoadPartner(TrackerTask *tracker, TrackerWindows *win) {
    PartnerStats *stats;
    s32 unlocked;

    tracker->partner = GAME.funcs.getPartyMember(tracker->member);
    tracker->card.anim = &STSTATUS_partnerAnims[tracker->partner];
    tracker->card.poseCount = 1;
    while (tracker->card.poseCount < 7 && tracker->card.anim->frames[tracker->card.poseCount] != -1) {
        tracker->card.poseCount++;
    }
    tracker->card.cursorFrame = -1;
    stats = GAME.funcs.getPartnerStats(tracker->partner);
    trackerSnapshot(&tracker->snapshot, stats);
    tracker->card.count = trackerVisibleRecipes(STGDGLAB_trackerEvolutionLists[tracker->partner],
                                           &tracker->snapshot, tracker->recipes, &tracker->card.progress, &unlocked);
    trackerFraction(win->unlockedCount, unlocked, tracker->card.count, 0);
    win->unlockedCount->setRightAlign(win->unlockedCount, 1);
    tracker->card.selected = tracker->selection[tracker->member];
    if (tracker->card.selected >= tracker->card.count) {
        tracker->card.selected = tracker->card.count > 0 ? tracker->card.count - 1 : 0;
    }
    win->partner->setString(win->partner, stats->name, -1);
}

/* A negative previous selection invalidates the whole page. */
static void trackerRefresh(TrackerTask *tracker, TrackerWindows *win, s32 previous) {
    Evolution *recipe;
    TrackerProgress *progress = &tracker->card.progress;
    TrackerRequirement *need;
    s32 i;
    s32 row;
    s32 first = tracker->card.selected / TRACKER_ROWS * TRACKER_ROWS;
    s32 met;

    if (previous < first || previous >= first + TRACKER_ROWS) {
        for (row = 0; row < TRACKER_ROWS; row++) {
            i = first + row;
            if (i < tracker->card.count) {
                recipe = &STGDGLAB_trackerEvolutionLists[tracker->partner][tracker->recipes[i]];
                trackerName(win->list[row], tracker, recipe->digimon);
            } else {
                win->list[row]->setVisible(win->list[row], 0);
            }
        }
    }
    win->cursor->setVisible(win->cursor, tracker->card.count != 0);
    win->hint->setVisible(win->hint, 0);
    for (i = 0; i < TRACKER_REQUIREMENT_COUNT; i++) {
        win->labels[i]->setVisible(win->labels[i], 0);
        win->values[i]->setVisible(win->values[i], 0);
    }
    if (tracker->card.count == 0) {
        STGDGLAB_trackerText(win->name, "No branches");
        STGDGLAB_trackerText(win->status, "Keep training!");
        win->status->setPalette(win->status, PALETTE_WHITE);
        return;
    }
    row = tracker->card.selected - first;
    win->cursor->setPos(win->cursor, 13, TRACKER_LIST_TOP + 2 + row * TRACKER_ROW_STEP);
    recipe = &STGDGLAB_trackerEvolutionLists[tracker->partner][tracker->recipes[tracker->card.selected]];
    STGDGLAB_trackerEvaluate(recipe, &tracker->snapshot, progress);
    if (progress->unlocked) {
        tracker->card.portrait = trackerPortraitFrame(DIGIMON_DATA[recipe->digimon - 1].id);
    }
    trackerName(win->name, tracker, recipe->digimon);
    STGDGLAB_trackerText(win->status, progress->unlocked ? "UNLOCKED" : progress->ready ? "READY" : "LOCKED");
    if (progress->ready && !progress->unlocked) {
        STGDGLAB_trackerText(win->hint, "Earn EXP");
    }
    win->status->setPalette(win->status, progress->unlocked || progress->ready ? PALETTE_GREEN : PALETTE_WHITE);
    for (i = 0; i < progress->count; i++) {
        need = &progress->requirements[i];
        if (need->form != 0) {
            trackerName(win->labels[i], tracker, need->form);
        } else {
            STGDGLAB_trackerText(win->labels[i], trackerStatName(need->stat));
        }
        /* Cap the readout only. The partner snapshot and unlock check use the real values. */
        met = need->current >= need->target;
        trackerFraction(win->values[i], met ? need->target : need->current, need->target, need->form != 0);
        win->values[i]->setRightAlign(win->values[i], 1);
        tracker->card.widths[i] = met ? TRACKER_BAR_WIDTH :
            need->current > 0 ? need->current * TRACKER_BAR_WIDTH / need->target : 0;
        win->values[i]->setPalette(win->values[i], met ? PALETTE_GREEN : PALETTE_WHITE);
    }
}

static void trackerTile(Layer *layer, s32 x, s32 y, s32 w, s32 h, s32 r, s32 g, s32 b, s32 depth) {
    TILE *tile = GFX.funcs.getPrim();
    setTile(tile);
    setXY0(tile, x, y);
    setWH(tile, w, h);
    setRGB0(tile, r, g, b);
    addPrim(layer->getOtEntry(layer, depth), tile);
    GFX.funcs.setPrim(tile + 1);
}

/* The Lab's 30px name windows have complementary open ends. Join them
 * on their plain navy section to make a strip as wide as the card. */
static void trackerHeader(SpriteDrawer *sprite, void *sheet) {
    sprite->draw(sheet, 0x25, 8, 5);
    sprite->draw(sheet, 0x26, 172, 5);
}

/* Match the menu window's clipped corners, one-pixel trim and low shadow
 * for the two panels which do not have a matching size on the Lab sheet. */
static void trackerPanel(Layer *layer, s32 x, s32 w) {
    s32 i;
    /* Draw only narrow strips at the ends, so each large interior fills once. */
    trackerTile(layer, x + 1, 40, w - 2, 190, 0, 0, 32, 5);
    trackerTile(layer, x, 40, 1, 190, 104, 104, 208, 6);
    trackerTile(layer, x + w - 1, 40, 1, 190, 104, 104, 208, 6);
    trackerTile(layer, x + 4, 36, w - 8, 1, 104, 104, 208, 6);
    trackerTile(layer, x + 4, 233, w - 8, 1, 104, 104, 208, 6);
    for (i = 1; i < 4; i++) {
        trackerTile(layer, x + i, 40 - i, w - 2 * i, 1, 104, 104, 208, 6);
        trackerTile(layer, x + i, 229 + i, w - 2 * i, 1, 104, 104, 208, 6);
        trackerTile(layer, x + i + 1, 40 - i, w - 2 * i - 2, 1, 0, 0, 32, 5);
        trackerTile(layer, x + i + 1, 229 + i, w - 2 * i - 2, 1, 0, 0, 32, 5);
    }
    trackerTile(layer, x + 4, 234, w - 8, 2, 0, 0, 8, 6);
}

/* Both cards use the same menu clock during a shuffle. The cursor must
 * travel with its card's text layer, so play the engine's five glyphs on
 * that window with updateCursor's 32-tick rest and 6-tick swing frames. */
static void trackerDrawCard(TrackerCard *card, TextWindow *cursor, Layer *layer, u32 elapsed) {
    SpriteDrawer sprite;
    TrackerProgress *progress = &card->progress;
    void *sheet = FILE_CACHE.getEntry(FILE_LAB_SPRITES << 16);
    s32 first = card->selected / TRACKER_ROWS * TRACKER_ROWS;
    s32 frame;
    s32 width;
    s32 i;
    s32 line;
    s32 met;
    s32 phase = elapsed % (32 + 4 * 6);
    s32 cursorFrame = phase < 32 ? 0 : 1 + (phase - 32) / 6;
    s32 pose = card->anim->frames[(elapsed / TRACKER_POSE_TICKS) % card->poseCount];

    if (card->count && card->cursorFrame != cursorFrame) {
        cursor->setText(cursor, CURSOR_FRAMES[cursorFrame]);
        card->cursorFrame = cursorFrame;
    }
    initSpriteDrawer(&sprite);
    sprite.setTexture(CHART_TILES_X, CHART_TILES_Y);
    sprite.setLayer(layer, 4);
    trackerHeader(&sprite, sheet);
    trackerPanel(layer, 8, 122);
    trackerPanel(layer, 133, 179);
    trackerTile(layer, 149, 9, 1, 20, 40, 40, 112, 3);
    trackerTile(layer, 141, 136, TRACKER_BAR_WIDTH, 1, 104, 104, 208, 3);
    sprite.setLayer(layer, 1);
    /* The Digivolve Chart cycles just the arrows through four palettes. */
    sprite.setClutRow((elapsed / 8) & 3);
    sprite.draw(sheet, 0x45, TRACKER_L1_X, TRACKER_ARROW_Y);
    sprite.draw(sheet, 0x46, TRACKER_R1_X, TRACKER_ARROW_Y);
    sprite.setClutRow(0);
    sprite.setPivot(155, 6);
    sprite.setScale(3072, 3072, 4096);
    /* The map and portrait palettes overlap the Lab's small partner tiles
     * in this mode. Use the same sheet as the Items party list. */
    sprite.setTexture(0x280, 0x100);
    sprite.draw(FILE_CACHE.getEntry(FILE_STATUS_SPRITES << 16), pose, 155, 6);
    sprite.setTexture(CHART_TILES_X, CHART_TILES_Y);
    if (card->count == 0) {
        return;
    }
    sprite.setScale(4096, 4096, 4096);
    if (first > 0) {
        trackerTile(layer, 16, 60, 43, 1, 104, 104, 208, 3);
        trackerTile(layer, 81, 60, 41, 1, 104, 104, 208, 3);
        sprite.draw(sheet, 0x34, 64, 56);
    } else {
        trackerTile(layer, 16, 60, 106, 1, 104, 104, 208, 3);
    }
    if (first + TRACKER_ROWS < card->count) {
        sprite.draw(sheet, 0x35, 64, 225);
    }
    for (i = 1; i < TRACKER_ROWS && first + i < card->count; i++) {
        trackerTile(layer, 26, TRACKER_LIST_TOP + i * TRACKER_ROW_STEP - 3, 96, 1, 40, 40, 112, 3);
    }
    trackerTile(layer, TRACKER_PORTRAIT_X - 4, TRACKER_PORTRAIT_Y - 4, 72, 72, 104, 104, 208, 3);
    trackerTile(layer, TRACKER_PORTRAIT_X - 3, TRACKER_PORTRAIT_Y - 3, 70, 70, 8, 8, 8, 2);
    if (progress->unlocked) {
        sheet = FILE_CACHE.getEntry((FILE_LAB_SPRITES << 16) | 1);
        frame = card->portrait;
        sprite.setTexture(CHART_PORTRAITS_X, CHART_PORTRAITS_Y);
        sprite.setAltClut(CHART_PALETTE_X, CHART_PALETTE_Y);
    } else {
        frame = 0x49; /* Digivolve Chart question mark, including its original palette */
    }
    sprite.setPivot(TRACKER_PORTRAIT_X, TRACKER_PORTRAIT_Y);
    sprite.setScale(8192, 8192, 4096);
    sprite.draw(sheet, frame, TRACKER_PORTRAIT_X, TRACKER_PORTRAIT_Y);
    for (i = 0; i < progress->count; i++) {
        width = card->widths[i];
        line = TRACKER_NEED_Y(i) + 16;
        trackerTile(layer, 141, line, TRACKER_BAR_WIDTH, 5, 40, 40, 112, 3);
        if (width > 0) {
            met = width == TRACKER_BAR_WIDTH;
            trackerTile(layer, 141, line, width, 5, 0, met ? 176 : 112, met ? 96 : 216, 2);
            trackerTile(layer, 141, line, width, 1, 96, met ? 248 : 208, met ? 168 : 248, 1);
        }
    }
}

static void trackerVisible(TrackerWindows *win, s32 visible) {
    TextWindow **windows = (TextWindow **)win;
    s32 i;
    for (i = 0; i < (s32)(sizeof(TrackerWindows) / sizeof(void *)); i++) {
        if (windows[i] != NULL) {
            windows[i]->setVisible(windows[i], visible);
        }
    }
}

static void trackerCreateWindows(TrackerWindows *win) {
    s32 i;
    /* Only font 1 has the full punctuation and all eight palette rows. */
    win->title = createTextWindow(SCREEN_LAYER, 1, 70, 13);
    win->partner = createTextWindow(SCREEN_LAYER, 1, 186, 13);
    win->cursor = createTextWindow(SCREEN_LAYER, 1, 13, TRACKER_LIST_TOP + 2);
    win->name = createTextWindow(SCREEN_LAYER, 1, 217, 53);
    win->status = createTextWindow(SCREEN_LAYER, 1, 217, 73);
    win->hint = createTextWindow(SCREEN_LAYER, 1, 217, 92);
    win->unlockedLabel = createTextWindow(SCREEN_LAYER, 1, 16, 43);
    win->requirements = createTextWindow(SCREEN_LAYER, 1, 141, 120);
    STGDGLAB_trackerText(win->unlockedLabel, "Unlocked");
    STGDGLAB_trackerText(win->requirements, "Requirements");
    win->name->setPalette(win->name, PALETTE_YELLOW);
    for (i = 0; i < TRACKER_ROWS; i++) {
        win->list[i] = createTextWindow(SCREEN_LAYER, 1, 26, TRACKER_LIST_TOP + 2 + i * TRACKER_ROW_STEP);
    }
    for (i = 0; i < TRACKER_REQUIREMENT_COUNT; i++) {
        win->labels[i] = createTextWindow(SCREEN_LAYER, 1, 141, TRACKER_NEED_Y(i));
        win->values[i] = createTextWindow(SCREEN_LAYER, 1, 301, TRACKER_NEED_Y(i));
    }
    win->unlockedCount = createTextWindow(SCREEN_LAYER, 1, 122, 43);
    win->unlockedCount->setPalette(win->unlockedCount, PALETTE_YELLOW);
    /* The chart draws its L1/R1 lettering five pixels above each arrow. */
    win->left = createTextWindow(SCREEN_LAYER, 1, TRACKER_L1_X + 16, TRACKER_ARROW_Y - 5);
    win->right = createTextWindow(SCREEN_LAYER, 1, TRACKER_R1_X + 5, TRACKER_ARROW_Y - 5);
    win->left->setString(win->left, FILE_CACHE.load(TEXT_FILE(TEXT_DIGI_LAB)), 0x29);
    win->right->setString(win->right, FILE_CACHE.load(TEXT_FILE(TEXT_DIGI_LAB)), 0x2A);
    STGDGLAB_trackerText(win->title, "DigiTracker");
}

/* Visit occupied slots without packing or writing to the player's party. */
static s32 trackerMember(s32 member, s32 direction) {
    s32 i;
    for (i = 0; i < PARTY_SIZE; i++) {
        if (member < 0) { member = PARTY_SIZE - 1; }
        if (member >= PARTY_SIZE) { member = 0; }
        if ((u32)GAME.funcs.getPartyMember(member) < PARTNER_COUNT) {
            return member;
        }
        member += direction;
    }
    return -1;
}

/* The pause menu uses SCREEN_LAYER. Give each card a drawing
 * offset so the engine moves its text, sprites and panels as one piece.
 * Keep the background on its original layer, scrolling uninterrupted. */
static Layer *trackerLayer(s32 id) {
    RECT rect;
    Layer *layer;
    setRECT(&rect, 0, 0, 320, 240);
    layer = GFX.funcs.createLayer(&rect, 3, id);
    if (layer) {
        layer->setBgColor(layer, 0, 0, 0);
    }
    return layer;
}

static void trackerWindowLayer(TrackerWindows *win, s32 id) {
    TextWindow **text = (TextWindow **)win;
    s32 i;
    for (i = 0; i < (s32)(sizeof(*win) / sizeof(void *)); i++) {
        text[i]->layerId = id;
    }
}

/* Part the cards until their inner edges meet, then bring the new one
 * forward. The front card leads on the way out and the back card trails
 * on the way in. Reversing the direction mirrors the whole movement. */
static const u8 trackerShuffle[][3] = {
    /* front x, back x, lift */
    {  5,   1, 1}, { 19,   8, 3}, { 42,  23, 5}, { 73,  49, 6},
    {108,  88, 5}, {139, 131, 3}, {152, 152, 0}
};
#define TRACKER_HALF ((s32)(sizeof(trackerShuffle) / sizeof(trackerShuffle[0])))
#define TRACKER_FRAMES (2 * TRACKER_HALF - 1)

static void trackerSettle(TrackerTask *tracker, TrackerWindows *windows) {
    if (tracker->shuffleFrame) {
        trackerVisible(&windows[1 - tracker->active], 0);
        trackerWindowLayer(&windows[tracker->active], SCREEN_LAYER);
        tracker->shuffleFrame = 0;
    }
}

static void trackerDraw(TrackerTask *tracker) {
    TrackerWindows *windows = tracker->children;
    s32 step = tracker->shuffleFrame;
    s32 sign = tracker->direction;
    u32 elapsed = (u32)GFX.funcs.getTime() - tracker->startTime;
    TextWindow *cursor = windows[tracker->active].cursor;
    TextWindow *oldCursor = windows[1 - tracker->active].cursor;
    s32 incoming;
    const u8 *pose;

    if (!step || step > TRACKER_FRAMES) {
        trackerSettle(tracker, windows);
        trackerDrawCard(&tracker->card, cursor, GFX.funcs.getLayer(SCREEN_LAYER), elapsed);
        return;
    }
    incoming = step >= TRACKER_HALF;
    /* A quick reversal can skip the exact midpoint. */
    if (step == 1 || windows[tracker->active].title->layerId !=
                     (incoming ? TRACKER_FRONT_LAYER : TRACKER_BACK_LAYER)) {
        trackerWindowLayer(&windows[tracker->active], incoming ? TRACKER_FRONT_LAYER : TRACKER_BACK_LAYER);
        trackerWindowLayer(&windows[1 - tracker->active], incoming ? TRACKER_BACK_LAYER : TRACKER_FRONT_LAYER);
    }
    if (step == TRACKER_HALF) {
        SOUND.playSound(SOUND_CARD_001);
    }
    if (!incoming) {
        sign = -sign;
    }
    pose = trackerShuffle[(incoming ? TRACKER_FRAMES - step : step - 1)];
    tracker->front->setOffset(tracker->front, sign * pose[0], -pose[2]);
    tracker->back->setOffset(tracker->back, -sign * pose[1], pose[2]);
    trackerDrawCard(incoming ? &tracker->outgoing : &tracker->card, incoming ? oldCursor : cursor,
                    tracker->back, elapsed);
    /* Mask the other card in the narrow gaps between windows. */
    trackerTile(tracker->front, 8, 5, 304, 231, 0, 0, 8, 7);
    trackerDrawCard(incoming ? &tracker->card : &tracker->outgoing, incoming ? cursor : oldCursor,
                    tracker->front, elapsed);
    tracker->shuffleFrame++;
    /* Shorten the tail when another press is waiting. */
    if (incoming && tracker->queued) { tracker->shuffleFrame++; }
}

static void trackerUpdate(TrackerTask *tracker, TrackerWindows *windows) {
    TrackerWindows *win = &windows[tracker->active];
    s32 selected;
    s32 member;
    s32 previous;
    s32 direction;
    if (tracker->state == TASK_KILL) {
        if (tracker->front) { GFX.funcs.destroyLayer(TRACKER_FRONT_LAYER); }
        if (tracker->back) { GFX.funcs.destroyLayer(TRACKER_BACK_LAYER); }
        return;
    }
    if (tracker->state == TASK_INIT) {
        member = trackerMember(0, 1);
        if (member < 0) {
            tracker->setState(tracker, TASK_KILL);
            return;
        }
        tracker->member = member;
        tracker->startTime = GFX.funcs.getTime();
        trackerCreateWindows(win);
        if (trackerMember(member + 1, 1) != member) {
            tracker->back = trackerLayer(TRACKER_BACK_LAYER);
            tracker->front = trackerLayer(TRACKER_FRONT_LAYER);
            if (tracker->front && tracker->back) {
                trackerCreateWindows(&windows[1]);
                trackerVisible(&windows[1], 0);
            }
        }
        trackerLoadPartner(tracker, win);
        trackerRefresh(tracker, win, -1);
        tracker->nextState(tracker);
    } else if (PAD_PRESSED(PAD_TRIANGLE)) {
        trackerSettle(tracker, windows);
        SOUND.playSound(SOUND_MENU_CANCEL);
        /* Child text windows still draw this frame. Keep their panel
           underneath until the parent starts closing it next frame. */
        trackerDraw(tracker);
        tracker->setState(tracker, TASK_KILL);
        return;
    } else {
        selected = tracker->card.selected;
        member = tracker->member;
        if (PAD_PRESSED(PAD_UP) || PAD_REPEATED(PAD_UP)) { selected--; }
        if (PAD_PRESSED(PAD_DOWN) || PAD_REPEATED(PAD_DOWN)) { selected++; }
        if (PAD_PRESSED(PAD_LEFT) || PAD_REPEATED(PAD_LEFT)) { selected -= TRACKER_ROWS; }
        if (PAD_PRESSED(PAD_RIGHT) || PAD_REPEATED(PAD_RIGHT)) { selected += TRACKER_ROWS; }
        if (selected < 0) { selected = 0; }
        if (selected >= tracker->card.count) { selected = tracker->card.count ? tracker->card.count - 1 : 0; }
        direction = (PAD_PRESSED(PAD_R1) != 0) - (PAD_PRESSED(PAD_L1) != 0);
        if (direction) {
            previous = trackerMember(member + direction, direction);
            if (previous >= 0 && previous != member && tracker->queued * direction < PARTY_SIZE - 1) {
                SOUND.playSound(SOUND_MENU_MOVE);
                tracker->queued += direction;
            }
        }
        /* A tap in the other direction retraces the current movement.
         * Repeated taps in the same direction chain the next shuffle. */
        if (tracker->queued && (!tracker->shuffleFrame || tracker->shuffleFrame > TRACKER_FRAMES ||
                                (tracker->queued > 0) != (tracker->direction > 0))) {
            direction = tracker->queued > 0 ? 1 : -1;
            tracker->queued -= direction;
            member = trackerMember(member + direction, direction);
        }
        if (member >= 0 && member != tracker->member) {
            if (tracker->front && tracker->back) {
                tracker->outgoing = tracker->card;
                tracker->active = 1 - tracker->active;
                win = &windows[tracker->active];
                trackerVisible(win, 1);
                if (tracker->shuffleFrame && tracker->shuffleFrame <= TRACKER_FRAMES) {
                    /* The counter already points one frame ahead. Mirror
                     * the last pose and take one step toward rest. */
                    tracker->shuffleFrame = TRACKER_FRAMES + 3 - tracker->shuffleFrame;
                } else {
                    tracker->shuffleFrame = 1;
                }
                tracker->direction = direction;
            }
            tracker->selection[tracker->member] = tracker->card.selected;
            tracker->member = member;
            trackerLoadPartner(tracker, win);
            trackerRefresh(tracker, win, -1);
        } else if (selected != tracker->card.selected) {
            previous = tracker->card.selected;
            tracker->card.selected = selected;
            trackerRefresh(tracker, win, previous);
            SOUND.playSound(SOUND_MENU_MOVE);
        }
    }
    trackerDraw(tracker);
}

static Task *createTracker(void) {
    return (Task *)createTask(trackerUpdate, sizeof(TrackerTask), 2 * sizeof(TrackerWindows));
}
