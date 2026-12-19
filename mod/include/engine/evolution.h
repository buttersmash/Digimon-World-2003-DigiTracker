#ifndef DW3_EVOLUTION_H
#define DW3_EVOLUTION_H

#include "common.h"

/* Shared by the actual post-battle unlock check and the lab tracker. */
typedef struct Evolution {
    s32 digimon; /* DIGIMON_DATA index + 1 */
    struct {
        s16 digimon;
        s16 level;
    } needs[2];
    s16 stat; /* 1-6 battle stats, 7 partner level, 8-14 resistances */
    s16 value;
} Evolution;

#endif
