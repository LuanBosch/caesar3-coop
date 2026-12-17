#ifndef CAMPAIGN_EXTRA_MISSIONS_H
#define CAMPAIGN_EXTRA_MISSIONS_H

/**
 * @file
 * Co-op: the missions that follow the eleven missions of the original campaign.
 *
 * They are scenarios made by the Augustus community (res/maps in the source), compiled into the
 * program by cmake/coop_missions.cmake. None of them uses a file of the original game.
 */

typedef struct {
    const char *name;
    const unsigned char *data;
    unsigned int size;
} extra_mission_file;

// Written by cmake/coop_missions.cmake
extern const extra_mission_file EXTRA_MISSION_FILES[];
extern const int EXTRA_MISSION_FILE_COUNT;

typedef struct {
    const char *file;     /**< Name of the scenario in EXTRA_MISSION_FILES */
    const char *city;     /**< Name of the city: its line in the mission list, after "Mission 12 - " */
    const char *summary;  /**< A line or two under the map in the mission list */
    const char *briefing; /**< Text of the briefing. "@P" starts a paragraph. */
} extra_mission;

/**
 * @return Number of missions that follow the original campaign
 */
int extra_missions_count(void);

/**
 * @param index 0 for the first mission after the original campaign
 * @return The mission, or 0 if there is no such mission
 */
const extra_mission *extra_missions_get(int index);

/**
 * @param index 0 for the first mission after the original campaign
 * @return The scenario file of the mission, or 0 if it is not in the program
 */
const extra_mission_file *extra_missions_file(int index);

/**
 * @param index 0 for the first mission after the original campaign
 * @return 1 if the mission starts from a saved game rather than from a scenario
 */
int extra_missions_is_saved_game(int index);

#endif // CAMPAIGN_EXTRA_MISSIONS_H
