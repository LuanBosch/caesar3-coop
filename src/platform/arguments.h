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
    } multiplayer;
} augustus_args;

int platform_parse_arguments(int argc, char **argv, augustus_args *output_args);

#endif // PLATFORM_ARGUMENTS_H
