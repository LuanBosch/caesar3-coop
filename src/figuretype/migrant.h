#ifndef FIGURETYPE_MIGRANT_H
#define FIGURETYPE_MIGRANT_H

#include "building/building.h"
#include "figure/figure.h"

void figure_create_immigrant(building *house, int num_people);

/**
 * Forgets the remembered result of the search for a house with room.
 * It is not part of a saved game: every computer in a co-op game has to start from the same value.
 */
void figure_migrant_reset_unsaved_state(void);

void figure_create_emigrant(building *house, int num_people);

figure *figure_create_homeless(building *house, int num_people, int is_clear_land);

void figure_immigrant_action(figure *f);

void figure_emigrant_action(figure *f);

void figure_homeless_action(figure *f);

#endif // FIGURETYPE_MIGRANT_H
