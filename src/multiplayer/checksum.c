#include "checksum.h"

#include "multiplayer/extra_state.h"

#include "game/time.h"
#include "map/property.h"
#include "map/road_network.h"
#include "map/routing_terrain.h"

#include <string.h>

// Pieces of the saved game that hold per-player view state rather than simulation state
static const char *LOCAL_PIECES[] = {
    "city_view_camera",
    "city_graph_order",
    "bookmarks",
    "messages",
    "message_extra",
    "population_messages",
    "message_counts",
    "message_delays",
    "empire",
    "sprite_grid",
    "sprite_backup_grid",
    "aqueduct_backup_grid", // scratch copy for previews and undo, like the other backup grids that are not saved
    "routing_counters", // statistics only: how many routes were calculated, previews of the local player included
};

int multiplayer_checksum_is_local_piece(const char *name)
{
    for (size_t i = 0; i < sizeof(LOCAL_PIECES) / sizeof(LOCAL_PIECES[0]); i++) {
        if (strcmp(name, LOCAL_PIECES[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

void multiplayer_checksum_prepare_state(void)
{
    // The construction ghost marks tiles while the player hovers over the map
    map_property_clear_constructing_and_deleted();
}

static uint32_t checksum_of(const void *bytes, int size)
{
    const uint8_t *p = bytes;
    uint32_t hash = 2166136261u;
    for (int i = 0; i < size; i++) {
        hash ^= p[i];
        hash *= 16777619u;
    }
    return hash;
}

static void add_piece(multiplayer_checksum *checksum, const char *name, const void *bytes, int size)
{
    if (!bytes || checksum->num_pieces >= MULTIPLAYER_CHECKSUM_MAX_PIECES) {
        return;
    }
    game_file_piece_checksum *piece = &checksum->pieces[checksum->num_pieces++];
    piece->name = name;
    piece->size = size;
    piece->checksum = checksum_of(bytes, size);
}

// What the game works out from the map and keeps in memory without saving it. Every computer rebuilds it when it
// receives the city, and from then on it has to stay the same everywhere, or the cities drift apart later.
static void add_unsaved_pieces(multiplayer_checksum *checksum)
{
    static const char *ROUTING_NAMES[] = {
        "unsaved_land_citizen", "unsaved_land_noncitizen", "unsaved_water", "unsaved_walls"
    };
    int size;
    for (int i = 0; i < 4; i++) {
        const void *grid = map_routing_terrain_grid_for_comparison(i, &size);
        add_piece(checksum, ROUTING_NAMES[i], grid, size);
    }
    const void *networks = map_road_network_grid_for_comparison(&size);
    add_piece(checksum, "unsaved_road_networks", networks, size);
    static int32_t extra[MULTIPLAYER_EXTRA_STATE_VALUES];
    multiplayer_extra_state_capture(extra);
    add_piece(checksum, "unsaved_games_and_tourism", extra, (int) sizeof(extra));
}

void multiplayer_checksum_compute(multiplayer_checksum *checksum)
{
    multiplayer_checksum_prepare_state();
    checksum->num_pieces = game_file_io_compute_checksums(checksum->pieces, MULTIPLAYER_CHECKSUM_MAX_PIECES);
    add_unsaved_pieces(checksum);
    uint32_t combined = 2166136261u;
    for (int i = 0; i < checksum->num_pieces; i++) {
        const game_file_piece_checksum *piece = &checksum->pieces[i];
        if (multiplayer_checksum_is_local_piece(piece->name)) {
            continue;
        }
        for (int shift = 0; shift < 32; shift += 8) {
            combined ^= (piece->checksum >> shift) & 0xff;
            combined *= 16777619u;
        }
    }
    checksum->combined = combined;
}

void multiplayer_checksum_write(FILE *fp, int tick, const multiplayer_checksum *checksum)
{
    fprintf(fp, "tick %d date %d-%02d-%02d combined %08x\n", tick,
        game_time_year(), game_time_month() + 1, game_time_day() + 1, checksum->combined);
    for (int i = 0; i < checksum->num_pieces; i++) {
        const game_file_piece_checksum *piece = &checksum->pieces[i];
        fprintf(fp, "tick %d %c %s %d %08x\n", tick,
            multiplayer_checksum_is_local_piece(piece->name) ? '~' : '=',
            piece->name, piece->size, piece->checksum);
    }
}
