#ifndef BUILDING_FIGURE_H
#define BUILDING_FIGURE_H

void building_figure_generate(void);

/**
 * Puts back what this file keeps between ticks without saving it. Called when a city is loaded, so that
 * every computer in a co-op game continues from the same values.
 */
void building_figure_reset_unsaved_state(void);

#endif // BUILDING_FIGURE_H
