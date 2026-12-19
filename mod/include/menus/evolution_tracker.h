#ifndef DW3_EVOLUTION_TRACKER_H
#define DW3_EVOLUTION_TRACKER_H

#include "engine/evolution.h"

#define TRACKER_FORM_COUNT 55
#define TRACKER_RECIPE_COUNT 44
#define TRACKER_STAT_COUNT 19
#define TRACKER_REQUIREMENT_COUNT 3

typedef struct TrackerSnapshot {
    s16 levels[TRACKER_FORM_COUNT]; /* zero means this partner has not unlocked it */
    s16 stats[TRACKER_STAT_COUNT]; /* base stats, as the real unlock check uses */
} TrackerSnapshot;

typedef struct TrackerRequirement {
    s32 form; /* index + 1, or zero for a stat requirement */
    s32 stat; /* the Evolution stat selector, or zero for a form requirement */
    s32 current;
    s32 target;
} TrackerRequirement;

typedef struct TrackerProgress {
    s32 visible;
    s32 unlocked;
    s32 ready;
    s32 count;
    TrackerRequirement requirements[TRACKER_REQUIREMENT_COUNT];
} TrackerProgress;

void STGDGLAB_trackerEvaluate(const Evolution *recipe, const TrackerSnapshot *snapshot, TrackerProgress *out);
#endif
