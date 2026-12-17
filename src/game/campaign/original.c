#include "original.h"

#include "core/io.h"
#include "core/image.h"
#include "core/image_group.h"
#include "core/lang.h"
#include "core/log.h"
#include "core/string.h"
#include "game/campaign.h"
#include "game/campaign/extra_missions.h"
#include "game/campaign/mission.h"
#include "translation/translation.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

#define MISSION_PACK_FILE "mission1.pak"
#define NUM_ORIGINAL_SCENARIOS CAMPAIGN_ORIGINAL_SCENARIOS
#define FIRST_RANK_WITH_MULTIPLE_SCENARIOS 2
#define SCENARIOS_PER_RANK 2
#define MAX_RANK 11

static struct {
    int x;
    int y;
} ORIGINAL_SCENARIO_MAP_POSITIONS[NUM_ORIGINAL_SCENARIOS] = {
    { 0, 0 }, { 0, 0 }, { 288, 178 }, { 349, 228 }, { 114, 198 }, { 320, 282 }, { 545, 281 }, { 220, 117 },
    { 169, 105 }, { 236, 288 }, { 572, 279 }, { 15, 312 }, { 93, 236 }, { 152, 55 }, { 123, 296 }, { 575, 323 },
    { 99, 31 }, { 406, 105 }, { 187, 149 }, { 82, 4 }
};

static uint8_t *copy_new_string(const uint8_t *str)
{
    int length = string_length(str) + 1;
    uint8_t *dst = malloc(sizeof(uint8_t) * length);
    if (!dst) {
        return 0;
    }
    string_copy(str, dst, length);
    return dst;
}

static uint8_t *find_in_string(uint8_t *text, uint8_t value)
{
    while (*text) {
        if (*text == value) {
            return text;
        }
        text++;
    }
    return 0;
}

static campaign_scenario *new_scenario(int rank)
{
    campaign_scenario *camp_scenario = campaign_mission_new_scenario();
    if (!camp_scenario) {
        log_error("Problem generating original campaign data - memory full", 0, 0);
        return 0;
    }

    uint8_t *name;
    if (rank < FIRST_RANK_WITH_MULTIPLE_SCENARIOS) {
        name = copy_new_string(lang_get_string(CUSTOM_TRANSLATION, TR_ORIGINAL_CAMPAIGN_FIRST_MISSION + rank));
    } else {
        name = copy_new_string(lang_get_string(144, 2 + 3 * rank + (camp_scenario->id % SCENARIOS_PER_RANK)));
    }
    if (!name) {
        log_error("Problem generating original campaign data - memory full", 0, 0);
        return 0;
    }
    uint8_t *description = find_in_string(name, ':');
    if (description) {
        *description = 0;
        // Get rid of the ":" and the proceeding whitespace
        description++;
        while (*description == ' ') {
            description++;
        }
        // Make first letter uppercase
        if (description[0] >= 'a' && description[0] <= 'z') {
            description[0] -= 32;
        }
        camp_scenario->description = description;
    }
    camp_scenario->name = name;
    camp_scenario->fanfare = camp_scenario->id % SCENARIOS_PER_RANK == 0 ? "wavs/fanfare_nu1.wav" : "wavs/fanfare_nu5.wav";
    if (rank >= FIRST_RANK_WITH_MULTIPLE_SCENARIOS) {
        camp_scenario->x = ORIGINAL_SCENARIO_MAP_POSITIONS[camp_scenario->id].x;
        camp_scenario->y = ORIGINAL_SCENARIO_MAP_POSITIONS[camp_scenario->id].y;
    }
    camp_scenario->path = MISSION_PACK_FILE;

    return camp_scenario;
}

int campaign_original_setup(void)
{
    if (!campaign_mission_init()) {
        log_error("Problem parsing campaign file - unable to allocate memory for campaigns", 0, 0);
        return 0;
    }

    for (int rank = 0; rank < MAX_RANK; rank++) {
        campaign_mission *mission = campaign_mission_new();
        if (!mission) {
            log_error("Problem generating original campaign data - memory full", 0, 0);
            return 0;
        }
        mission->title = lang_get_string(144, 1 + 3 * rank);
        // Co-op: the campaign goes on after the last mission of the original game, and Caesar stays Caesar
        mission->next_rank = rank + 1 < MAX_RANK ? rank + 1 : MAX_RANK - 1;
        mission->max_personal_savings = INT_MAX;

        campaign_scenario *camp_scenario = new_scenario(rank);
        if (!camp_scenario) {
            return 0;
        }
        mission->first_scenario = camp_scenario->id;

        if (rank >= FIRST_RANK_WITH_MULTIPLE_SCENARIOS) {
            camp_scenario = new_scenario(rank);
            if (!camp_scenario) {
                return 0;
            }
            mission->background_image.id = image_group(GROUP_SELECT_MISSION) + rank - FIRST_RANK_WITH_MULTIPLE_SCENARIOS;
        }

        mission->last_scenario = camp_scenario->id;
    }

    // Co-op: the missions that follow the original campaign, one scenario each
    for (int i = 0; i < extra_missions_count(); i++) {
        const extra_mission *extra = extra_missions_get(i);
        campaign_mission *mission = campaign_mission_new();
        if (!mission) {
            log_error("Problem generating original campaign data - memory full", 0, 0);
            return 0;
        }
        mission->title = (const uint8_t *) extra->city;
        mission->next_rank = MAX_RANK - 1;
        mission->max_personal_savings = INT_MAX;

        campaign_scenario *camp_scenario = campaign_mission_new_scenario();
        if (!camp_scenario) {
            log_error("Problem generating original campaign data - memory full", 0, 0);
            return 0;
        }
        // The name is freed with the campaign, as the names of the original scenarios are
        camp_scenario->name = copy_new_string((const uint8_t *) extra->city);
        if (!camp_scenario->name) {
            log_error("Problem generating original campaign data - memory full", 0, 0);
            return 0;
        }
        camp_scenario->description = (const uint8_t *) extra->summary;
        camp_scenario->fanfare = "wavs/fanfare_nu1.wav";
        camp_scenario->path = extra->file;
        mission->first_scenario = camp_scenario->id;
        mission->last_scenario = camp_scenario->id;
    }
    return 1;
}

int campaign_original_is_extra_scenario(int scenario_id)
{
    return scenario_id >= NUM_ORIGINAL_SCENARIOS && scenario_id < NUM_ORIGINAL_SCENARIOS + extra_missions_count();
}

int campaign_original_extra_mission(int scenario_id)
{
    return campaign_original_is_extra_scenario(scenario_id) ? scenario_id - NUM_ORIGINAL_SCENARIOS : -1;
}

int campaign_original_total_missions(void)
{
    return MAX_RANK + extra_missions_count();
}

int campaign_original_scenario_is_saved_game(int scenario_id)
{
    if (campaign_original_is_extra_scenario(scenario_id)) {
        return extra_missions_is_saved_game(scenario_id - NUM_ORIGINAL_SCENARIOS);
    }
    return 1;
}

static uint8_t *load_extra_scenario(int scenario_id, size_t *length)
{
    const extra_mission_file *file = extra_missions_file(scenario_id - NUM_ORIGINAL_SCENARIOS);
    if (!file || !file->size) {
        log_error("The scenario of this mission is not in the program", 0, scenario_id);
        return 0;
    }
    uint8_t *scenario_data = malloc(file->size);
    if (!scenario_data) {
        log_error("Problem getting scenario data - memory full", 0, 0);
        return 0;
    }
    memcpy(scenario_data, file->data, file->size);
    *length = file->size;
    return scenario_data;
}

static int get_scenario_offset(int scenario_id)
{
    uint8_t offset_data[4];
    buffer buf;
    buffer_init(&buf, offset_data, 4);
    if (!io_read_file_part_into_buffer(MISSION_PACK_FILE, NOT_LOCALIZED, offset_data, 4, 4 * scenario_id)) {
        return 0;
    }
    return buffer_read_i32(&buf);
}

static int get_scenario_size(int scenario_id)
{
    // Hack - we don't have an "end offset" for the last mission, so to be safe we use the second-to-last mission's size
    // multiplied by two.
    if (scenario_id == NUM_ORIGINAL_SCENARIOS - 1) {
        return get_scenario_size(scenario_id - 1) * 2;
    }
    return get_scenario_offset(scenario_id + 1) - get_scenario_offset(scenario_id);
}

uint8_t *campaign_original_load_scenario(int scenario_id, size_t *length)
{
    *length = 0;
    if (campaign_original_is_extra_scenario(scenario_id)) {
        return load_extra_scenario(scenario_id, length);
    }
    int offset = get_scenario_offset(scenario_id);
    int size = get_scenario_size(scenario_id);

    if (size <= 0) {
        return 0;
    }

    uint8_t *scenario_data = malloc(sizeof(uint8_t) * size);
    if (!scenario_data) {
        log_error("Problem getting scenario data - memory full", 0, 0);
        return 0;
    }
    buffer buf;
    buffer_init(&buf, scenario_data, size);
    size = io_read_file_part_into_buffer(MISSION_PACK_FILE, NOT_LOCALIZED, scenario_data, size, offset);
    if (size == 0) {
        free(scenario_data);
        return 0;
    }
    *length = size;
    return scenario_data;
}
