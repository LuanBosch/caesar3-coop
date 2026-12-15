#ifndef GAME_FILE_IO_H
#define GAME_FILE_IO_H

#include "core/buffer.h"
#include "scenario/data.h"

typedef enum {
    SAVEGAME_FROM_CUSTOM_SCENARIO = 0,
    SAVEGAME_FROM_ORIGINAL_CAMPAIGN = 1,
    SAVEGAME_FROM_CUSTOM_CAMPAIGN = 2
} saved_game_origin;

typedef struct {
    struct {
        int mission;
        char scenario_name[MAX_SCENARIO_NAME];
        char campaign_name[FILE_NAME_MAX];
        saved_game_origin type;
    } origin;
    int treasury;
    int population;
    int month;
    int year;
    uint8_t description[MAX_BRIEF_DESCRIPTION];
    int image_id;
    int start_year;
    int climate;
    int map_size;
    int total_invasions;
    int player_rank;
    int is_open_play;
    int open_play_id;
    scenario_win_criteria win_criteria;
} saved_game_info;

int game_file_io_read_scenario(const char *filename);

int game_file_io_read_scenario_from_buffer(buffer *buf);

int game_file_io_read_scenario_info(const char *filename, saved_game_info *info);

int game_file_io_read_scenario_info_from_buffer(buffer *buf, saved_game_info *info);

int game_file_io_write_scenario(const char *filename);

int game_file_io_read_saved_game(const char *filename, int offset);

int game_file_io_read_save_game_from_buffer(buffer *buf);

int game_file_io_read_saved_game_info(const char *filename, int offset, saved_game_info *info);

int game_file_io_read_saved_game_info_from_buffer(buffer *buf, saved_game_info *info);

int game_file_io_write_saved_game(const char *filename);

int game_file_io_delete_saved_game(const char *filename);

/**
 * Multiplayer: writes the current game as a saved game into memory
 * @param data Receives the allocated data, to be released with free()
 * @param size Receives the size of the data
 * @return Boolean true on success, false on failure
 */
int game_file_io_write_saved_game_to_memory(uint8_t **data, size_t *size);

/**
 * Multiplayer: checksum of one piece (section) of the serialized game state
 */
typedef struct {
    const char *name;
    int size;
    uint32_t checksum;
} game_file_piece_checksum;

/**
 * Serializes the current game state and computes a checksum for each piece
 * @param checksums Array to fill
 * @param max_checksums Size of the array
 * @return Number of pieces written to the array
 */
int game_file_io_compute_checksums(game_file_piece_checksum *checksums, int max_checksums);

/**
 * Debug helper: writes every piece of the serialized game state to its own file
 * @param directory Existing directory to write to
 * @param prefix Text to start every file name with, may be 0
 * @return Number of files written
 */
int game_file_io_dump_pieces(const char *directory, const char *prefix);


/**
 * Multiplayer: whether the game state is being saved in order to compare it between players.
 * Saving then leaves out what legitimately differs from one computer to the next without changing the city:
 * animation frames the drawing code advances, texts a window worked out, unused entries at the end of a list.
 */
/**
 * Test: keeps a copy of every piece of the city as it is now
 */
void game_file_io_remember_pieces(void);

/**
 * Test: says which bytes of which pieces changed since game_file_io_remember_pieces()
 * @param text Receives the description: piece name, then offset:old/new for the first bytes that differ
 * @param skip_piece Pieces for which this returns 1 are left out; may be 0
 * @return Number of pieces that changed
 */
int game_file_io_describe_changed_pieces(char *text, int text_size, int (*skip_piece)(const char *name));

int game_file_io_is_comparing(void);
void game_file_io_set_comparing(int enabled);

#endif // GAME_FILE_IO_H
