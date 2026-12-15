#include "test.h"

#include "core/log.h"
#include "core/time.h"
#include "game/file.h"
#include "game/file_io.h"
#include "game/system.h"
#include "game/tick.h"
#include "game/time.h"
#include "multiplayer/checksum.h"

#include <stdio.h>
#include <stdlib.h>

#define FRAME_MILLIS 16

// Small private generator, so the frame pattern does not consume the C library generator
static unsigned int next_pattern_value(unsigned int *state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state >> 16;
}

int multiplayer_test_run(const multiplayer_test_options *options)
{
    FILE *log = fopen(options->log_file, "w");
    if (!log) {
        log_error("Multiplayer test: unable to open log file", options->log_file, 0);
        return 1;
    }
    int result = game_file_load_saved_game(options->save_file);
    if (result != 1) {
        log_error("Multiplayer test: unable to load saved game", options->save_file, result);
        fprintf(log, "ERROR unable to load %s (%d)\n", options->save_file, result);
        fclose(log);
        return 2;
    }

    srand((unsigned int) options->seed);
    unsigned int pattern_state = (unsigned int) options->seed * 7919u + 17u;
    time_millis fake_time = 100000 + (time_millis) options->seed * 977;

    multiplayer_checksum checksum;
    multiplayer_checksum_compute(&checksum);
    multiplayer_checksum_write(log, 0, &checksum);

    uint64_t start = system_get_ticks();
    uint64_t checksum_millis = 0;
    int checksums_taken = 0;

    int ticks_done = 0;
    while (ticks_done < options->ticks) {
        // One "frame": the clock moves forward and one or more ticks run, as in the real game loop
        fake_time += FRAME_MILLIS + next_pattern_value(&pattern_state) % 40;
        time_set_millis(fake_time);
        int ticks_in_frame = 1 + next_pattern_value(&pattern_state) % 4;
        for (int i = 0; i < ticks_in_frame && ticks_done < options->ticks; i++) {
            game_tick_run();
            ticks_done++;
            if (game_time_tick() == 0) {
                uint64_t before = system_get_ticks();
                multiplayer_checksum_compute(&checksum);
                checksum_millis += system_get_ticks() - before;
                checksums_taken++;
                multiplayer_checksum_write(log, ticks_done, &checksum);
            }
            if (options->dump_tick > 0 && ticks_done == options->dump_tick && options->dump_dir) {
                multiplayer_checksum_prepare_state();
                game_file_io_dump_pieces(options->dump_dir, 0);
            }
        }
    }
    uint64_t total_millis = system_get_ticks() - start;
    fclose(log);

    // Timing goes to the regular log only: it differs between runs
    log_info("Multiplayer test: ticks run", 0, ticks_done);
    log_info("Multiplayer test: total milliseconds", 0, (int) total_millis);
    log_info("Multiplayer test: checksums taken", 0, checksums_taken);
    log_info("Multiplayer test: milliseconds spent on checksums", 0, (int) checksum_millis);
    return 0;
}
