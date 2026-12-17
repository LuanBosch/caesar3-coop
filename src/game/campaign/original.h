#ifndef CAMPAIGN_ORIGINAL_H
#define CAMPAIGN_ORIGINAL_H

#include "core/buffer.h"

// Scenarios of the original game: two tutorials and two cities to choose from for each of nine ranks
#define CAMPAIGN_ORIGINAL_SCENARIOS 20

int campaign_original_setup(void);
uint8_t *campaign_original_load_scenario(int scenario_id, size_t *length);

/**
 * Co-op: the campaign goes on after the eleven missions of the original game.
 * @return 1 if the scenario belongs to one of the missions that were added
 */
int campaign_original_is_extra_scenario(int scenario_id);

/**
 * @return The number of the added mission the scenario belongs to, from 0, or -1 for a scenario of the original game
 */
int campaign_original_extra_mission(int scenario_id);

/**
 * @return The missions of the original game and the added ones together
 */
int campaign_original_total_missions(void);

/**
 * @return 1 if the scenario is stored as a saved game (all of the original game are), 0 for a scenario file
 */
int campaign_original_scenario_is_saved_game(int scenario_id);

#endif // CAMPAIGN_ORIGINAL_H
