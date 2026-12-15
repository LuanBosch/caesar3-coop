#ifndef MULTIPLAYER_CHECKSUM_H
#define MULTIPLAYER_CHECKSUM_H

#include "game/file_io.h"

#include <stdint.h>
#include <stdio.h>

#define MULTIPLAYER_CHECKSUM_MAX_PIECES 160

/**
 * @file
 * Checksum of the simulation state, used to detect when two computers
 * that should be running the same city have drifted apart.
 */

typedef struct {
    int num_pieces;
    game_file_piece_checksum pieces[MULTIPLAYER_CHECKSUM_MAX_PIECES];
    uint32_t combined; /**< Checksum over all pieces that are compared between players */
} multiplayer_checksum;

/**
 * Removes temporary marks that the user interface leaves in the simulation state,
 * so they do not end up in a checksum or a snapshot
 */
void multiplayer_checksum_prepare_state(void);

/**
 * Computes the checksum of the current simulation state
 */
void multiplayer_checksum_compute(multiplayer_checksum *checksum);

/**
 * Whether a piece holds data that legitimately differs between players
 * (camera position, which messages were read, ...) and must not be compared
 */
int multiplayer_checksum_is_local_piece(const char *name);

/**
 * Writes a checksum in text form, one line per piece
 */
void multiplayer_checksum_write(FILE *fp, int tick, const multiplayer_checksum *checksum);

#endif // MULTIPLAYER_CHECKSUM_H
