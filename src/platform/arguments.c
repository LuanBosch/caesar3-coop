#include "arguments.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CURSOR_SCALE_ERROR_MESSAGE "Option --cursor-scale must be followed by a scale value of 1, 1.5 or 2"
#define DISPLAY_SCALE_ERROR_MESSAGE "Option --display-scale must be followed by a scale value between 0.5 and 5"
#define WINDOWED_AND_FULLSCREEN_ERROR_MESSAGE "Option --windowed and --fullscreen cannot both be specified"
#define DISPLAY_ID_ERROR_MESSAGE "Option --display must be followed by a number indicating the display, starting from 0"
#define UNKNOWN_OPTION_ERROR_MESSAGE "Option %s not recognized"

static void print_log(const char *message)
{
    printf("%s\n", message);
}

static void print_log_str(const char *format, const char *value)
{
    printf(format, value);
    printf("\n");
}

static int parse_decimal_as_percentage(const char *str)
{
    const char *start = str;
    char *end;
    long whole = strtol(start, &end, 10);
    int percentage = 100 * (int) whole;
    if (*end == ',' || *end == '.') {
        end++;
        start = end;
        long fraction = strtol(start, &end, 10);
        switch (end - start) {
            case 0:
                break;
            case 1:
                percentage += fraction * 10;
                break;
            case 2:
                percentage += fraction;
                break;
            default: {
                int fraction_digits = (int) (end - start);
                while (fraction_digits > 2) {
                    fraction = fraction / 10;
                    fraction_digits--;
                }
                percentage += fraction;
                break;
            }
        }
    }
    if (*end) {
        // still some characters left, print out warning
        print_log_str("Invalid decimal: %s", str);
        return -1;
    }
    return percentage;
}

int platform_parse_arguments(int argc, char **argv, augustus_args *output_args)
{
    int ok = 1;
    int add_blank_line = 1;

    // Set sensible defaults
    output_args->data_directory = 0;
    output_args->display_scale_percentage = 0;
    output_args->cursor_scale_percentage = 0;
    output_args->force_windowed = 0;
    output_args->launch_asset_previewer = 0;
    output_args->enable_joysticks = 0;
    output_args->use_software_cursor = 0;
    output_args->force_fullscreen = 0;
    output_args->display_id = 0;
    memset(&output_args->multiplayer_test, 0, sizeof(output_args->multiplayer_test));
    memset(&output_args->multiplayer, 0, sizeof(output_args->multiplayer));
    memset(&output_args->coop_update, 0, sizeof(output_args->coop_update));
    memset(&output_args->coop_test_progress, 0, sizeof(output_args->coop_test_progress));
    output_args->argc = argc;
    output_args->argv = argv;

    for (int i = 1; i < argc; i++) {
        // we ignore "-psn" arguments, this is needed to launch the app
        // from the Finder on macOS.
        // https://hg.libsdl.org/SDL/file/c005c49beaa9/test/testdropfile.c#l47
        if (strncmp(argv[i], "-psn", 4) == 0) {
            continue;
        }
        if (strcmp(argv[i], "--display-scale") == 0) {
            if (i + 1 < argc) {
                int percentage = parse_decimal_as_percentage(argv[i + 1]);
                i++;
                if (percentage < 50 || percentage > 500) {
                    print_log(DISPLAY_SCALE_ERROR_MESSAGE);
                    ok = 0;
                } else {
                    output_args->display_scale_percentage = percentage;
                }
            } else {
                print_log(DISPLAY_SCALE_ERROR_MESSAGE);
                ok = 0;
            }
        } else if (strcmp(argv[i], "--cursor-scale") == 0) {
            if (i + 1 < argc) {
                int percentage = parse_decimal_as_percentage(argv[i + 1]);
                i++;
                if (percentage == 100 || percentage == 150 || percentage == 200) {
                    output_args->cursor_scale_percentage = percentage;
                } else {
                    print_log(CURSOR_SCALE_ERROR_MESSAGE);
                    ok = 0;
                }
            } else {
                print_log(CURSOR_SCALE_ERROR_MESSAGE);
                ok = 0;
            }
        } else if (strcmp(argv[i], "--display") == 0) {
            if (i + 1 < argc) {
                output_args->display_id = strtol(argv[i + 1], 0, 10);
                i++;
            } else {
                print_log(DISPLAY_ID_ERROR_MESSAGE);
                ok = 0;
            }
        } else if (strcmp(argv[i], "--windowed") == 0) {
            output_args->force_windowed = 1;
        } else if (strcmp(argv[i], "--asset-previewer") == 0) {
            output_args->launch_asset_previewer = 1;
        } else if (strcmp(argv[i], "--enable-joysticks") == 0) {
            output_args->enable_joysticks = 1;
        } else if (strcmp(argv[i], "--software-cursor") == 0) {
            output_args->use_software_cursor = 1;
        } else if (strcmp(argv[i], "--fullscreen") == 0) {
            output_args->force_fullscreen = 1;
        } else if (strcmp(argv[i], "--mp-test") == 0 && i + 3 < argc) {
            output_args->multiplayer_test.save_file = argv[i + 1];
            output_args->multiplayer_test.ticks = strtol(argv[i + 2], 0, 10);
            output_args->multiplayer_test.log_file = argv[i + 3];
            i += 3;
        } else if (strcmp(argv[i], "--mp-test-seed") == 0 && i + 1 < argc) {
            output_args->multiplayer_test.seed = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-dump") == 0 && i + 2 < argc) {
            output_args->multiplayer_test.dump_tick = strtol(argv[i + 1], 0, 10);
            output_args->multiplayer_test.dump_dir = argv[i + 2];
            i += 2;
        } else if (strcmp(argv[i], "--mp-host") == 0) {
            output_args->multiplayer.host = 1;
        } else if (strcmp(argv[i], "--mp-join") == 0 && i + 1 < argc) {
            output_args->multiplayer.join_address = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--mp-port") == 0 && i + 1 < argc) {
            output_args->multiplayer.port = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-name") == 0 && i + 1 < argc) {
            output_args->multiplayer.player_name = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--mp-load") == 0 && i + 1 < argc) {
            output_args->multiplayer.load_file = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--mp-load-after") == 0 && i + 1 < argc) {
            output_args->multiplayer.load_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-log") == 0 && i + 1 < argc) {
            output_args->multiplayer.log_file = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--mp-exit-after") == 0 && i + 1 < argc) {
            output_args->multiplayer.exit_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-commands") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_command_interval = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-dump-dir") == 0 && i + 3 < argc) {
            output_args->multiplayer.test_dump_dir = argv[i + 1];
            output_args->multiplayer.test_dump_from_tick = strtol(argv[i + 2], 0, 10);
            output_args->multiplayer.test_dump_count = strtol(argv[i + 3], 0, 10);
            i += 3;
        } else if (strcmp(argv[i], "--mp-test-verify") == 0) {
            output_args->multiplayer.test_verify_commands = 1;
        } else if (strcmp(argv[i], "--mp-test-mouse") == 0) {
            output_args->multiplayer.test_mouse_builds = 1;
        } else if (strcmp(argv[i], "--mp-test-clicks") == 0) {
            output_args->multiplayer.test_ui_clicks = 1;
        } else if (strcmp(argv[i], "--mp-test-shots") == 0) {
            output_args->multiplayer.test_shots = 1;
        } else if (strcmp(argv[i], "--mp-test-close-windows") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_close_windows_after_ms = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-speed") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_game_speed = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-desync") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_desync_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-drop") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_drop_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-split-city") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_split_city_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-rates") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_rates_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-split-bands") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_split_city_bands = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-cut-room") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_cut_room_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-drop-room") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_drop_room_after_seconds = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-room") == 0) {
            output_args->multiplayer.host_room = 1;
        } else if (strcmp(argv[i], "--mp-test-room-code") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_room_code = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--coop-relay-url") == 0 && i + 1 < argc) {
            output_args->multiplayer.relay_url = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--coop-relay-own-code") == 0) {
            output_args->multiplayer.relay_own_code = 1;
        } else if (strcmp(argv[i], "--mp-test-talk") == 0) {
            output_args->multiplayer.test_talk = 1;
        } else if (strcmp(argv[i], "--mp-test-win-at") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_win_at_tick = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-lose-at") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_lose_at_tick = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-after-mission") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_after_mission_end = strtol(argv[i + 1], 0, 10);
            i++;
        } else if (strcmp(argv[i], "--mp-test-next-save") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_next_file = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--mp-test-map-shot") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_map_shot = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "--mp-test-build-barracks") == 0 && i + 1 < argc) {
            output_args->multiplayer.test_build_barracks = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "--mp-test-build-fort") == 0) {
            output_args->multiplayer.test_build_fort = 1;
        } else if (strcmp(argv[i], "--mp-test-clear-at") == 0 && i + 2 < argc) {
            output_args->multiplayer.test_clear_x = atoi(argv[i + 1]);
            output_args->multiplayer.test_clear_y = atoi(argv[i + 2]);
            i += 2;
        } else if (strcmp(argv[i], "--coop-test-campaign-screens") == 0) {
            output_args->coop_test_progress.screens = 1;
        } else if (strcmp(argv[i], "--coop-test-progress") == 0 && i + 1 < argc) {
            output_args->coop_test_progress.given = 1;
            output_args->coop_test_progress.missions_won = atoi(argv[i + 1]);
            i++;
        } else if (strcmp(argv[i], "--coop-no-update") == 0) {
            output_args->coop_update.disabled = 1;
        } else if (strcmp(argv[i], "--coop-update-url") == 0 && i + 1 < argc) {
            output_args->coop_update.url = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "--coop-update-check") == 0) {
            output_args->coop_update.check_only = 1;
        } else if (strcmp(argv[i], "--coop-update-install") == 0) {
            output_args->coop_update.install_now = 1;
        } else if (strcmp(argv[i], "--coop-update-no-restart") == 0) {
            output_args->coop_update.no_restart = 1;
        } else if (strcmp(argv[i], "--coop-update-auto") == 0) {
            output_args->coop_update.automatic = 1;
        } else if (strcmp(argv[i], "--help") == 0) {
            add_blank_line = 0;
            ok = 0;
        } else if (strncmp(argv[i], "--", 2) == 0) {
            print_log_str(UNKNOWN_OPTION_ERROR_MESSAGE, argv[i]);
            ok = 0;
        } else {
            output_args->data_directory = argv[i];
        }
    }
    if (output_args->force_fullscreen && output_args->force_windowed) {
        print_log(WINDOWED_AND_FULLSCREEN_ERROR_MESSAGE);
        ok = 0;
    }

    if (!ok) {
        if (add_blank_line) {
            print_log("");
        }
        print_log("Usage: julius [ARGS] [DATA_DIR]");
        print_log("ARGS may be:");
        print_log("--display-scale NUMBER");
        print_log("          Scales the display by a factor of NUMBER. Number can be between 0.5 and 5");
        print_log("--cursor-scale NUMBER");
        print_log("          Scales the mouse cursor by a factor of NUMBER. Number can be 1, 1.5 or 2");
        print_log("--windowed");
        print_log("          Forces the game to start in windowed mode");
        print_log("--fullscreen");
        print_log("          Forces the game to start fullscreen");
        print_log("--display ID");
        print_log("          Forces the game to start on the specified display, numbered from 0");
        print_log("--asset-previewer");
        print_log("          Runs the extra asset previewer instead of the game");
        print_log("--enable-joysticks");
        print_log("          Enables joystick support");
        print_log("--software-cursor");
        print_log("          Uses a software cursor instead of the default hardware cursor");
        print_log("--mp-test SAVE TICKS LOG");
        print_log("          Multiplayer determinism test: runs SAVE for TICKS ticks, writes checksums to LOG and exits");
        print_log("--mp-test-seed NUMBER");
        print_log("          Varies frame timing and C library random numbers in the determinism test");
        print_log("--mp-test-dump TICK DIR");
        print_log("          Writes all state pieces to DIR after TICK ticks of the determinism test");
        print_log("--mp-host");
        print_log("          Hosts a co-op game: other players can join the city you open");
        print_log("--mp-join ADDRESS");
        print_log("          Joins the co-op game hosted at ADDRESS");
        print_log("--mp-port NUMBER");
        print_log("          Network port for co-op games, if not the default");
        print_log("--mp-name NAME");
        print_log("          Your name in co-op games");
        print_log("--mp-load SAVE");
        print_log("          Opens the saved game SAVE at startup");
        print_log("--mp-log FILE, --mp-exit-after SECONDS, --mp-test-commands FRAMES, --mp-test-desync SECONDS");
        print_log("          For automated tests of co-op games");
        print_log("--coop-no-update");
        print_log("          Does not look for a newer version of the co-op game when starting");
        print_log("--coop-update-check, --coop-update-install");
        print_log("          Looks for a newer version, or installs it, without opening the game");
        print_log("The last argument, if present, is interpreted as data directory for the Caesar 3 installation");
    }
    return ok;
}
