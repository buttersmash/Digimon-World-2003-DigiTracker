/* Pure, read-only policy, also compiled by the native regression tests. */
void STGDGLAB_trackerEvaluate(const Evolution *recipe, const TrackerSnapshot *snapshot, TrackerProgress *out) {
    s32 i;
    s32 selector;
    TrackerRequirement *need;

    out->visible = 0;
    out->unlocked = 0;
    out->ready = 0;
    out->count = 0;
    if (recipe->digimon < 1 || recipe->digimon > TRACKER_FORM_COUNT) {
        return;
    }
    out->unlocked = snapshot->levels[recipe->digimon - 1] > 0;
    out->visible = 1;
    out->ready = 1;
    for (i = 0; i < 2; i++) {
        selector = recipe->needs[i].digimon;
        if (selector == 0) {
            continue;
        }
        if (selector < 1 || selector > TRACKER_FORM_COUNT) {
            out->visible = out->ready = 0;
            return;
        }
        need = &out->requirements[out->count++];
        need->form = selector;
        need->stat = 0;
        need->current = snapshot->levels[selector - 1];
        need->target = recipe->needs[i].level;
        if (need->current == 0 && !out->unlocked) {
            out->visible = 0; /* future branches stay hidden */
        }
        if (need->current < need->target) {
            out->ready = 0;
        }
    }
    selector = recipe->stat;
    if (selector != 0) {
        need = &out->requirements[out->count++];
        need->form = 0;
        need->stat = selector;
        need->target = recipe->value;
        if (selector >= 1 && selector <= 6) {
            need->current = snapshot->stats[selector + 5];
        } else if (selector == 7) {
            need->current = snapshot->stats[0];
        } else if (selector >= 8 && selector <= 14) {
            need->current = snapshot->stats[selector + 4];
        } else {
            out->visible = out->ready = 0;
            return;
        }
        if (need->current < need->target) {
            out->ready = 0;
        }
    }
}

/* Branch zero is the partner's own level progression. A level check on a
 * skill-based recipe is an extra condition, not a new partner milestone. */
static s32 trackerBranchTarget(const Evolution *recipe, s32 slot) {
    if (recipe->needs[slot].digimon) {
        return recipe->needs[slot].level;
    }
    if (slot == 0 && !recipe->needs[1].digimon && recipe->stat == 7) {
        return recipe->value;
    }
    return 0;
}

/* Rebuild only when loading a partner. Recipes are ordered by result ID,
 * so find the first pending award or future level on each owned branch. */
static s32 trackerVisibleRecipes(const Evolution *list, const TrackerSnapshot *snapshot,
                                 u8 *indices, TrackerProgress *progress, s32 *unlockedCount) {
    s16 next[TRACKER_FORM_COUNT + 1];
    const Evolution *recipe;
    s32 i, slot, form, level, target;
    s32 count = 0;
    s32 kept = 0;
    s32 unlocked = 0;

    for (i = 0; i <= TRACKER_FORM_COUNT; i++) {
        next[i] = 0;
    }
    for (i = 0; i < TRACKER_RECIPE_COUNT; i++) {
        recipe = &list[i];
        STGDGLAB_trackerEvaluate(recipe, snapshot, progress);
        if (!progress->visible) {
            continue;
        }
        indices[count++] = i;
        if (progress->unlocked) {
            /* Earned forms always survive the milestone filter. */
            unlocked++;
            continue;
        }
        for (slot = 0; slot < 2; slot++) {
            form = recipe->needs[slot].digimon;
            target = trackerBranchTarget(recipe, slot);
            if (!target) {
                continue;
            }
            level = form ? snapshot->levels[form - 1] : snapshot->stats[0];
            /* READY still awaits the battle report. Hold each contributing
             * branch here until this partner actually owns the result. */
            if ((progress->ready || target > level) && (!next[form] || target < next[form])) {
                next[form] = target;
            }
        }
    }

    /* Keep earned forms and ties. A later target must pass the limit on
     * both skills, even if the partner has already exceeded its level. */
    for (i = 0; i < count; i++) {
        recipe = &list[indices[i]];
        if (!snapshot->levels[recipe->digimon - 1]) {
            for (slot = 0; slot < 2; slot++) {
                form = recipe->needs[slot].digimon;
                if (next[form] && trackerBranchTarget(recipe, slot) > next[form]) {
                    break;
                }
            }
            if (slot < 2) {
                continue;
            }
        }
        indices[kept++] = indices[i];
    }
    *unlockedCount = unlocked;
    return kept;
}
