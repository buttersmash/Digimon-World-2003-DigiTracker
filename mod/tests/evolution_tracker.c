/* Compares the tracker with the actual game's STFGTREP_learnDigimon code. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "menus/evolution_tracker.h"

#define EVOLUTION_TABLE testEvolutionLists
#include "shared/evolution_data.inc.c"
#undef EVOLUTION_TABLE
#include "menus/digimon_lab/tracker_logic.inc.c"

typedef struct { int id; int level; } PartnerEntry;
typedef struct { short stats[19]; } PartnerStats;
typedef struct { int id; } TestDigimon;
static TestDigimon DIGIMON_DATA[55];
static TrackerSnapshot active;
static PartnerStats stats;
static Evolution *STFGTREP_evolutions[8];
#define STAT_LEVEL 0

static int getEntry(int partner, int id, PartnerEntry *entry) {
    int index = id - 1000;
    (void)partner;
    if (index < 0 || index >= 55 || active.levels[index] == 0) { return -1; }
    entry->id = id;
    entry->level = active.levels[index];
    return index;
}
static PartnerStats *getStats(int partner) {
    (void)partner;
    memcpy(stats.stats, active.stats, sizeof(stats.stats));
    return &stats;
}
static int addEntry(int partner, int id) { (void)partner; return id; }
static int getSlots(int partner, short *slots) {
    (void)partner; slots[0] = slots[1] = slots[2] = -1; return 0;
}
static void setSlots(int partner, short *slots) { (void)partner; (void)slots; }
static struct {
    struct {
        int (*getPartnerEntry)(int, int, PartnerEntry *);
        PartnerStats *(*getPartnerStats)(int);
        int (*addPartnerEntry)(int, int);
        int (*getPartnerSlots)(int, short *);
        void (*setPartnerSlots)(int, short *);
    } funcs;
} GAME = {{ getEntry, getStats, addEntry, getSlots, setSlots }};

/* This generated fixture is copied directly from growth.c, without edits. */
#include "unlock_reference.inc.c"

static unsigned int seed = 0xD12003;
static unsigned int nextRandom(void) {
    seed = seed * 1664525U + 1013904223U;
    return seed;
}

/* Independent reference: reject a row if another eligible, unearned recipe
 * has an intervening level on any of the same progression paths. */
static int showsRow(const TrackerProgress *rows, int index) {
    const TrackerProgress *row = &rows[index];
    if (!row->visible || row->unlocked) { return row->visible; }
    for (int a = 0; a < row->count; a++) {
        const TrackerRequirement *goal = &row->requirements[a];
        if (!goal->form && (goal->stat != 7 || row->count != 1)) { continue; }
        for (int j = 0; j < TRACKER_RECIPE_COUNT; j++) {
            if (!rows[j].visible || rows[j].unlocked) { continue; }
            for (int b = 0; b < rows[j].count; b++) {
                const TrackerRequirement *other = &rows[j].requirements[b];
                if (!other->form && rows[j].count != 1) { continue; }
                if (other->form == goal->form && other->stat == goal->stat &&
                    other->target < goal->target && (rows[j].ready || goal->current < other->target)) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static void checkMilestones(void) {
    TrackerProgress scratch;
    u8 indices[TRACKER_RECIPE_COUNT];
    s32 unlocked;
    for (int p = 0; p < 8; p++) {
        const Evolution *list = testEvolutionLists[p];
        memset(&active, 0, sizeof(active));
        for (int level = 1; level <= 41; level++) {
            active.stats[0] = level;
            int count = trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked);
            assert(unlocked == 0);
            /* Gaining levels, including overshooting 40, never earns a form. */
            assert(count == 1 && list[indices[0]].value == 5);
        }
        /* The special partner (4) has skills instead of standalone 20/40 rows. */
        active.levels[list[indices[0]].digimon - 1] = 1;
        int count = trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked);
        int level20 = 0;
        assert(unlocked == 1);
        for (int i = 0; i < count; i++) {
            const Evolution *result = &list[indices[i]];
            if (!result->needs[0].digimon && result->stat == 7) {
                assert(result->value != 40);
                if (result->value == 20) { level20 = result->digimon; }
            }
        }
        assert((level20 != 0) == (p != 4));
        if (level20) {
            active.levels[level20 - 1] = 1;
            count = trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked);
            int level40 = 0;
            assert(unlocked == 2);
            for (int i = 0; i < count; i++) {
                const Evolution *result = &list[indices[i]];
                if (!result->needs[0].digimon && result->stat == 7 && result->value == 40) { level40++; }
            }
            assert(level40 == 1);
        }
    }

    /* Deliberately unsorted skills, a tie, a missing second form, a stat
     * gate, and an earned form that should never block a future level. */
    const Evolution list[TRACKER_RECIPE_COUNT] = {
        { 9, {{1, 40}, {0, 0}}, 0, 0 },
        { 10, {{1, 20}, {0, 0}}, 1, 80 },
        { 11, {{1, 20}, {0, 0}}, 0, 0 },
        { 12, {{2, 50}, {0, 0}}, 0, 0 },
        { 13, {{1, 5}, {3, 5}}, 0, 0 },
        { 14, {{1, 10}, {0, 0}}, 0, 0 }
    };
    memset(&active, 0, sizeof(active));
    active.levels[0] = active.levels[1] = active.levels[13] = 1;
    assert(trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked) == 4);
    assert(unlocked == 1);
    assert(!memcmp(indices, (u8[]){1, 2, 3, 5}, 4));
    active.levels[2] = 1;
    assert(trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked) == 3);
    assert(unlocked == 1);
    assert(!memcmp(indices, (u8[]){3, 4, 5}, 3));
    active.levels[0] = 20;
    /* A ready row stops 40, but leaves its tied stat check and branch 2. */
    assert(trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked) == 5);
    assert(unlocked == 1 && !memcmp(indices, (u8[]){1, 2, 3, 4, 5}, 5));
    active.levels[10] = 1;
    assert(trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked) == 6);
    assert(unlocked == 2);
    active.stats[6] = 80;
    assert(trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked) == 5);
    assert(unlocked == 2 && !memcmp(indices, (u8[]){1, 2, 3, 4, 5}, 5));
    active.levels[9] = 1;
    assert(trackerVisibleRecipes(list, &active, indices, &scratch, &unlocked) == 6);
    assert(unlocked == 3);

    /* A pending joint award blocks higher targets on either skill, even
     * with surplus levels. Earned results and unrelated paths survive. */
    const Evolution joint[TRACKER_RECIPE_COUNT] = {
        { 9, {{1, 5}, {2, 5}}, 0, 0 },
        { 10, {{1, 10}, {0, 0}}, 0, 0 },
        { 11, {{2, 10}, {0, 0}}, 0, 0 },
        { 12, {{3, 20}, {0, 0}}, 0, 0 },
        { 13, {{2, 30}, {0, 0}}, 0, 0 },
        { 14, {{9, 25}, {0, 0}}, 0, 0 }
    };
    memset(&active, 0, sizeof(active));
    active.levels[0] = active.levels[1] = 15;
    active.levels[2] = active.levels[12] = 1;
    assert(trackerVisibleRecipes(joint, &active, indices, &scratch, &unlocked) == 3);
    assert(unlocked == 1 && !memcmp(indices, (u8[]){0, 3, 4}, 3));
    active.levels[8] = 1;
    assert(trackerVisibleRecipes(joint, &active, indices, &scratch, &unlocked) == 6);
    assert(unlocked == 2);
}

int main(void) {
    TrackerProgress progress;
    TrackerProgress rows[TRACKER_RECIPE_COUNT];
    u8 indices[TRACKER_RECIPE_COUNT];
    TrackerSnapshot other;
    Evolution recipe;
    int partner, trial, i, expected, actual, checks = 0;
    for (i = 0; i < 55; i++) { DIGIMON_DATA[i].id = 1000 + i; }
    for (partner = 0; partner < 8; partner++) { STFGTREP_evolutions[partner] = testEvolutionLists[partner]; }
    checkMilestones();

    /* Exact thresholds for every stat selector and for two simultaneous prerequisites. */
    for (i = 1; i <= 14; i++) {
        memset(&active, 0, sizeof(active));
        recipe = (Evolution){ 9, {{1, 20}, {2, 40}}, i, 200 };
        active.levels[0] = 20;
        active.levels[1] = 40;
        active.stats[i < 7 ? i + 5 : i == 7 ? 0 : i + 4] = 199;
        STGDGLAB_trackerEvaluate(&recipe, &active, &progress);
        assert(progress.visible && !progress.unlocked && !progress.ready && progress.count == 3);
        active.stats[i < 7 ? i + 5 : i == 7 ? 0 : i + 4]++;
        STGDGLAB_trackerEvaluate(&recipe, &active, &progress);
        assert(progress.ready);
        active.levels[1] = 39;
        STGDGLAB_trackerEvaluate(&recipe, &active, &progress);
        assert(!progress.ready);
        active.levels[1] = 0;
        STGDGLAB_trackerEvaluate(&recipe, &active, &progress);
        assert(!progress.visible && !progress.unlocked);
        active.levels[8] = 1;
        STGDGLAB_trackerEvaluate(&recipe, &active, &progress);
        assert(progress.visible && progress.unlocked);
        other = active;
        other.levels[8] = 0;
        STGDGLAB_trackerEvaluate(&recipe, &other, &progress);
        assert(!progress.unlocked); /* owning it on another partner never reveals it */
        checks += 7;
    }

    /* Exercise the real 352 recipes against the unmodified game's unlock function. */
    for (partner = 0; partner < 8; partner++) {
        for (trial = 0; trial < 2048; trial++) {
            for (i = 0; i < 55; i++) {
                active.levels[i] = nextRandom() % 3 == 0 ? 0 : 1 + nextRandom() % 99;
            }
            for (i = 0; i < 19; i++) { active.stats[i] = nextRandom() % 1000; }
            active.stats[0] %= 100;
            expected = 0;
            for (i = 0; i < 44; i++) {
                STGDGLAB_trackerEvaluate(&testEvolutionLists[partner][i], &active, &progress);
                rows[i] = progress;
                assert(!progress.unlocked || progress.visible);
                if (!expected && !progress.unlocked && progress.ready) {
                    expected = DIGIMON_DATA[testEvolutionLists[partner][i].digimon - 1].id;
                }
                checks++;
            }
            s32 unlocked;
            int count = trackerVisibleRecipes(testEvolutionLists[partner], &active, indices, &progress, &unlocked);
            int seen = 0;
            int earned = 0;
            for (i = 0; i < TRACKER_RECIPE_COUNT; i++) {
                if (showsRow(rows, i)) {
                    assert(seen < count && indices[seen] == i);
                    earned += active.levels[testEvolutionLists[partner][i].digimon - 1] > 0;
                    seen++;
                }
                checks++;
            }
            assert(seen == count);
            assert(earned == unlocked);
            checks++;
            actual = STFGTREP_learnDigimon(partner);
            assert(actual == expected);
            checks++;
        }
    }
    memset(&recipe, 0, sizeof(recipe));
    STGDGLAB_trackerEvaluate(&recipe, &active, &progress);
    assert(!progress.visible && !progress.ready && !progress.unlocked);
    printf("PASS: %d tracker checks, all 352 real recipes, 16384 visible-list and unlock comparisons.\n", checks);
    return 0;
}
