#ifndef MULTIPLAYER_TEST_H
#define MULTIPLAYER_TEST_H

/**
 * @file
 * Determinism test: loads a saved game, runs the simulation without any user
 * interface and logs a checksum of every piece of the game state once per game day.
 *
 * Two runs with a different seed must produce identical logs. The seed only changes
 * things the simulation must not depend on: frame timing and the C library random generator.
 */

typedef struct {
    const char *save_file;  /**< Saved game to load, relative to the game directory */
    int ticks;              /**< Number of simulation ticks to run */
    const char *log_file;   /**< File to write the checksums to */
    int seed;               /**< Perturbs frame timing and the C library random generator */
    int dump_tick;          /**< If > 0: dump all state pieces after this many ticks */
    const char *dump_dir;   /**< Existing directory to dump the pieces to */
} multiplayer_test_options;

/**
 * Runs the determinism test
 * @return 0 on success, non-zero on failure
 */
int multiplayer_test_run(const multiplayer_test_options *options);

#endif // MULTIPLAYER_TEST_H
