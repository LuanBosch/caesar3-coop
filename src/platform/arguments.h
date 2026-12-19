#ifndef PLATFORM_ARGUMENTS_H
#define PLATFORM_ARGUMENTS_H

typedef struct {
    const char *data_directory;
    int display_scale_percentage;
    int cursor_scale_percentage;
    int force_windowed;
    int launch_asset_previewer;
    int enable_joysticks;
    int use_software_cursor;
    int force_fullscreen;
    int display_id;
    struct {
        const char *save_file;
        int ticks;
        const char *log_file;
        int seed;
        int dump_tick;
        const char *dump_dir;
    } multiplayer_test;
    struct {
        int host;
        const char *join_address;
        int port;
        const char *player_name;
        const char *load_file;
        const char *log_file;
        int exit_after_seconds;
        int test_command_interval;
        int test_desync_after_seconds;
        int test_drop_after_seconds;
        int test_talk;
        int test_split_city_after_seconds;
        int test_rates_after_seconds;
        int host_room;
        int test_drop_room_after_seconds;
        int test_cut_room_after_seconds;
        int test_split_city_bands;
        const char *test_room_code;
        const char *relay_url;
        int relay_own_code;
        const char *test_dump_dir;
        int test_dump_from_tick;
        int test_dump_count;
        int test_game_speed;
        int test_close_windows_after_ms;
        int test_verify_commands;
        int test_mouse_builds;
        int test_ui_clicks;
        int test_shots;
        int load_after_seconds;
        int test_win_at_tick;
        int test_lose_at_tick;
        int test_after_mission_end;
        const char *test_next_file;
        int test_map_shot;
        int test_build_barracks;
        int test_build_fort;
        int test_clear_x;
        int test_clear_y;
    } multiplayer;
    struct {
        int disabled;          // never look for a newer release of the co-op version
        const char *url;       // another download place than the built-in one
        int check_only;        // report whether there is a newer release, then exit
        int install_now;       // download and install a newer release without the game window, then exit
        int no_restart;        // do not start the game again after installing
        int automatic;         // choose "Update now" in the game window by itself and save pictures of it
    } coop_update;
    struct {
        int given;             // a test: the player's own campaign progress is neither read nor written
        int missions_won;      // this many missions of every campaign count as won
        int screens;           // save pictures of the campaign screens as that player sees them, then exit
    } coop_test_progress;
    int argc;                  // the arguments as they were given, for starting the program again
    char **argv;
} augustus_args;

int platform_parse_arguments(int argc, char **argv, augustus_args *output_args);

#endif // PLATFORM_ARGUMENTS_H
