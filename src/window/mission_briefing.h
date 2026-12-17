#ifndef MISSION_BRIEFING_H
#define MISSION_BRIEFING_H

void window_mission_briefing_show(void);

void window_mission_briefing_show_review(void);

void window_mission_briefing_show_from_scenario_selection(void);

/**
 * Co-op: shows a player who joined the briefing of the mission the host has just started, over the
 * city. The button leads to the city, as when a player reads the briefing again.
 * @return 0 if this mission has no briefing (nothing is shown then)
 */
int window_mission_briefing_show_to_joined_player(void);

/**
 * For automated tests: what the "To the city" button of the briefing does
 */
void window_mission_briefing_test_start(void);

#endif // MISSION_BRIEFING_H
