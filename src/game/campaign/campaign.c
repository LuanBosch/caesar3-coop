#include "game/campaign.h"

#include "core/dir.h"
#include "core/encoding.h"
#include "core/file.h"
#include "core/lang.h"
#include "core/log.h"
#include "city/emperor.h"
#include "game/campaign/file.h"
#include "game/campaign/mission.h"
#include "game/campaign/original.h"
#include "game/campaign/player_data.h"
#include "game/campaign/xml.h"
#include "game/file.h"
#include "scenario/property.h"
#include "translation/translation.h"

#include <stdlib.h>
#include <string.h>

#define RANK_INHERITED -1

static struct {
    int active;
    int is_custom;
    campaign_info campaign;
    char file_name[FILE_NAME_MAX];
    char suspended_filename[FILE_NAME_MAX];
    campaign_mission_info mission_info;
} data;

// Co-op: until release 13 every mission of the original campaign was open from the start. A player who
// has been through the first missions keeps them. The game writes a saved game at the start of every
// mission, named after the rank ("Citizen.svx", "Clerk.svx", ...): an unbroken row of those from the
// first mission on says how far the player came. A later one on its own says nothing, since any mission
// could be picked from the list.
static int missions_won_before_progress_was_kept(void)
{
    static const char *const RANK_NAMES[] = {
        "Citizen", "Clerk", "Engineer", "Architect", "Quaestor", "Procurator",
        "Aedile", "Praetor", "Consul", "Proconsul", "Caesar"
    };
    int missions_begun = 0;
    for (int rank = 0; rank < (int) (sizeof(RANK_NAMES) / sizeof(RANK_NAMES[0])); rank++) {
        char filename[FILE_NAME_MAX];
        snprintf(filename, FILE_NAME_MAX, "%s.svx", RANK_NAMES[rank]);
        if (!dir_get_file_at_location(filename, PATH_LOCATION_SAVEGAME)) {
            // The name of the rank in the language of the game
            encoding_to_utf8(lang_get_string(32, rank), filename, FILE_NAME_MAX - 5,
                encoding_system_uses_decomposed());
            strncat(filename, ".svx", FILE_NAME_MAX - strlen(filename) - 1);
            if (!dir_get_file_at_location(filename, PATH_LOCATION_SAVEGAME)) {
                break;
            }
        }
        missions_begun = rank + 1;
    }
    // The last mission that was begun is not won yet
    return missions_begun > 0 ? missions_begun - 1 : 0;
}

static void get_original_campaign_data(void)
{
    data.campaign.starting_rank = 0;
    // Co-op: the missions open up one at a time, as the player wins them, and the campaign goes on
    // after the last mission of the original game
    data.campaign.number_of_missions = campaign_original_total_missions();
    data.campaign.current_mission = campaign_player_data_get_current_mission(CAMPAIGN_ORIGINAL_NAME);
    if (data.campaign.current_mission <= 0 && !campaign_player_data_is_test()) {
        int won_before = missions_won_before_progress_was_kept();
        if (won_before > 0) {
            log_info("Campaign progress taken from the saved games of the mission starts: missions won", 0, won_before);
            campaign_player_data_update_current_mission(CAMPAIGN_ORIGINAL_NAME, won_before);
            data.campaign.current_mission = won_before;
        }
    }
    if (data.campaign.current_mission < 0) {
        data.campaign.current_mission = 0;
    } else if (data.campaign.current_mission > data.campaign.number_of_missions) {
        data.campaign.current_mission = data.campaign.number_of_missions;
    }
    data.campaign.name = lang_get_string(CUSTOM_TRANSLATION, TR_WINDOW_ORIGINAL_CAMPAIGN_NAME);
    data.campaign.author = 0;
    data.campaign.description = lang_get_string(CUSTOM_TRANSLATION, TR_WINDOW_ORIGINAL_CAMPAIGN_DESC);

    if (!campaign_original_setup()) {
        log_error("Error setting up original campaign data", 0, 0);
        game_campaign_clear();
        return;
    }
    data.active = 1;
}

static void get_custom_campaign_data(const char *filename)
{
    if (!campaign_file_open_zip()) {
        log_error("Error opening campaign file", 0, 0);
        game_campaign_clear();
        return;
    }
    log_info("Opening campaign settings file", 0, 0);

    size_t xml_size;
    char *xml_text = campaign_file_load("settings.xml", &xml_size);
    if (!xml_text) {
        log_error("Error loading campaign settings file", 0, 0);
        game_campaign_clear();
        return;
    }
    int result = campaign_xml_get_info(xml_text, xml_size, &data.campaign);
    campaign_file_close_zip();

    free(xml_text);

    if (!result) {
        game_campaign_clear();
    }

    data.campaign.current_mission = campaign_player_data_get_current_mission(filename);

    data.active = result;
}

int game_campaign_load(const char *filename)
{
    if (!filename || !*filename) {
        game_campaign_clear();
        return 0;
    }

    if (strcmp(filename, data.file_name) == 0) {
        data.active = 1;
        return 1;
    }

    game_campaign_clear();
    if (strcmp(filename, CAMPAIGN_ORIGINAL_NAME) == 0) {
        data.is_custom = 0;
        get_original_campaign_data();
    } else {
        data.is_custom = 1;
        campaign_file_set_path(filename);
        get_custom_campaign_data(filename);
    }
    if (data.active) {
        snprintf(data.file_name, FILE_NAME_MAX, "%s", filename);
    }
    return data.active;
}

int game_campaign_is_active(void)
{
    return data.active;
}

int game_campaign_is_custom(void)
{
    return data.is_custom;
}

int game_campaign_is_original(void)
{
    // The missions that follow the original campaign are scenarios like those of a custom campaign:
    // no texts, pictures or sounds of the original game belong to them
    return data.active && !data.is_custom && !campaign_original_is_extra_scenario(scenario_campaign_mission());
}

int game_campaign_extra_mission(void)
{
    if (!data.active || data.is_custom) {
        return -1;
    }
    return campaign_original_extra_mission(scenario_campaign_mission());
}

int game_campaign_mission_number(int scenario_id)
{
    if (!data.active) {
        return 0;
    }
    const campaign_mission *mission = campaign_mission_current(scenario_id);
    return mission ? (int) mission->id + 1 : 0;
}

static void note_mission_reached(int mission_id)
{
    campaign_player_data_update_current_mission(data.file_name, mission_id);
    if (mission_id > data.campaign.current_mission) {
        data.campaign.current_mission = mission_id > data.campaign.number_of_missions ?
            data.campaign.number_of_missions : mission_id;
    }
}

void game_campaign_record_victory(void)
{
    if (!data.active) {
        return;
    }
    const campaign_mission *mission = campaign_mission_current(scenario_campaign_mission());
    if (mission) {
        note_mission_reached((int) mission->id + 1);
    }
}

const char *game_campaign_get_name(void)
{
    static char disabled_file_name;
    return data.active ? data.file_name : &disabled_file_name;
}

const campaign_info *game_campaign_get_info(void)
{
    return data.active ? &data.campaign : 0;
}

int game_campaign_has_file(const char *filename)
{
    if (!data.active) {
        return 0;
    }
    filename = campaign_file_remove_prefix(filename);
    if (!filename) {
        return 0;
    }
    return campaign_file_exists(filename);
}

uint8_t *game_campaign_load_file(const char *filename, size_t *length)
{
    *length = 0;
    if (!data.active) {
        return 0;
    }
    filename = campaign_file_remove_prefix(filename);
    if (!filename) {
        return 0;
    }
    return campaign_file_load(filename, length);
}

// Used to resolve inherited rank
static int resolve_rank(int rank)
{
    if (rank == RANK_INHERITED) {
        rank = city_emperor_rank();
    } else {
        /* rank is set to the starting rank on the mission list
            so here we have to set it right if the mission has a different fixed rank */
        city_emperor_set_rank(rank);
    }
    return rank;
}

static int fill_mission_info(const campaign_mission *mission)
{
    if (!mission) {
        data.mission_info.title = 0;
        data.mission_info.intro_video = 0;
        data.mission_info.background_image.id = 0;
        data.mission_info.background_image.path = 0;
        data.mission_info.first_scenario = 0;
        data.mission_info.total_scenarios = 0;
        data.mission_info.max_personal_savings = 0;
        data.mission_info.next_rank = CAMPAIGN_NO_RANK;
        return 0;
    } else {
        data.mission_info.title = mission->title;
        data.mission_info.intro_video = mission->intro_video;
        data.mission_info.background_image.id = mission->background_image.id;
        data.mission_info.background_image.path = mission->background_image.path;
        data.mission_info.max_personal_savings = mission->max_personal_savings;
        data.mission_info.next_rank = resolve_rank(mission->next_rank);
        data.mission_info.first_scenario = mission->first_scenario;
        data.mission_info.total_scenarios = mission->last_scenario - mission->first_scenario + 1;
        return 1;
    }
}

int game_campaign_choose_original_mission(int mission_number)
{
    if (!game_campaign_load(CAMPAIGN_ORIGINAL_NAME)) {
        return -1;
    }
    int rank = data.campaign.starting_rank;
    for (int i = 0; i + 1 < mission_number; i++) {
        const campaign_mission *earlier = campaign_mission_get(i);
        if (earlier && earlier->next_rank != RANK_INHERITED) {
            rank = earlier->next_rank;
        }
    }
    const campaign_mission *mission = mission_number > 0 ? campaign_mission_get(mission_number - 1) : 0;
    if (!mission) {
        return -1;
    }
    scenario_set_campaign_rank(rank);
    scenario_set_campaign_mission(mission->first_scenario);
    scenario_set_custom(game_campaign_is_original() ? 0 : 2);
    return mission->first_scenario;
}

int game_campaign_start_original_mission(int mission_number)
{
    int scenario_id = game_campaign_choose_original_mission(mission_number);
    return scenario_id >= 0 && game_campaign_load_scenario(scenario_id);
}

const campaign_mission_info *game_campaign_get_current_mission(int scenario_id)
{
    if (!data.active || !fill_mission_info(campaign_mission_current(scenario_id))) {
        return 0;
    }
    return &data.mission_info;
}

const campaign_mission_info *game_campaign_advance_mission(int last_scenario_id)
{
    if (!data.active) {
        return 0;
    }
    campaign_mission *mission = campaign_mission_next(last_scenario_id);
    if (!fill_mission_info(mission)) {
        mission = campaign_mission_current(last_scenario_id);
        if (mission) {
            note_mission_reached((int) mission->id + 1);
        }
        return 0;
    }
    note_mission_reached((int) mission->id);
    return &data.mission_info;
}

int game_campaign_load_scenario(int scenario_id)
{
    if (!data.active) {
        return 0;
    }
    const campaign_scenario *camp_scenario = campaign_mission_get_scenario(scenario_id);
    if (!camp_scenario || !camp_scenario->path) {
        return 0;
    }
    size_t length;
    uint8_t *scenario_data;
    int is_save_game;
    if (!data.is_custom) {
        scenario_data = campaign_original_load_scenario(scenario_id, &length);
        is_save_game = campaign_original_scenario_is_saved_game(scenario_id);
        log_info("Loading original campaign scenario", 0, camp_scenario->id);
    } else {
        scenario_data = game_campaign_load_file(camp_scenario->path, &length);
        is_save_game = file_has_extension(camp_scenario->path, "sav") || file_has_extension(camp_scenario->path, "svx");
        log_info("Loading custom campaign scenario", file_remove_path(camp_scenario->path), camp_scenario->id);
    }
    if (!scenario_data) {
        return 0;
    }
    int result = game_file_start_scenario_from_buffer(scenario_data, (int) length, is_save_game);
    free(scenario_data);
    return result;
}

int game_campaign_load_scenario_info(int scenario_id, saved_game_info *info)
{
    if (!data.active) {
        return 0;
    }
    const campaign_scenario *camp_scenario = campaign_mission_get_scenario(scenario_id);
    if (!camp_scenario || !camp_scenario->path) {
        return 0;
    }
    size_t length;
    uint8_t *scenario_data;
    int is_save_game;
    if (!data.is_custom) {
        scenario_data = campaign_original_load_scenario(scenario_id, &length);
        is_save_game = campaign_original_scenario_is_saved_game(scenario_id);
    } else {
        scenario_data = game_campaign_load_file(camp_scenario->path, &length);
        is_save_game = file_has_extension(camp_scenario->path, "sav") || file_has_extension(camp_scenario->path, "svx");
    }
    if (!scenario_data) {
        return 0;
    }
    buffer buf;
    buffer_init(&buf, scenario_data, (int) length);
    int result;

    if (is_save_game) {
        result = game_file_io_read_saved_game_info_from_buffer(&buf, info);
    } else {
        result = game_file_io_read_scenario_info_from_buffer(&buf, info);
    }
    free(scenario_data);
    return result;
}

const campaign_scenario *game_campaign_get_scenario(int scenario_id)
{
    if (!data.active) {
        return 0;
    }
    return campaign_mission_get_scenario(scenario_id);
}

void game_campaign_suspend(void)
{
    snprintf(data.suspended_filename, FILE_NAME_MAX, "%s", data.file_name);
    data.active = 0;
}

void game_campaign_restore(void)
{
    game_campaign_load(data.suspended_filename);
}

void game_campaign_clear(void)
{
    campaign_file_set_path(0);
    campaign_mission_clear();
    if (data.is_custom) {
        free((uint8_t *) data.campaign.name);
        free((uint8_t *) data.campaign.author);
        free((uint8_t *) data.campaign.description);
    }
    data.campaign.name = 0;
    data.campaign.author = 0;
    data.campaign.description = 0;
    data.campaign.number_of_missions = 0;
    data.mission_info.background_image.id = 0;
    data.mission_info.background_image.path = 0;
    data.mission_info.first_scenario = 0;
    data.mission_info.total_scenarios = 0;
    data.file_name[0] = 0;
    data.is_custom = 0;
    data.active = 0;
}
