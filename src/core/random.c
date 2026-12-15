#include "core/random.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define MAX_RANDOM 100

static struct {
    uint32_t iv1;
    uint32_t iv2;
    int8_t random1_7bit;
    int16_t random1_15bit;
    int8_t random2_7bit;
    int16_t random2_15bit;
    int pool_index;
    int32_t pool[MAX_RANDOM];
    time_t last_seed;
    uint32_t sim_state;
} data;

// The simulation generator restarts from the saved random state on every tick.
// That keeps it identical on every computer running the same city without
// having to store anything extra in the saved game.
static void reseed_sim(void)
{
    data.sim_state = (data.iv1 * 2654435761u) ^ (data.iv2 + 0x9e3779b9u);
    if (!data.sim_state) {
        data.sim_state = 0x6d2b79f5u;
    }
}

void random_init(void)
{
    memset(&data, 0, sizeof(data));
    data.iv1 = 0x54657687;
    data.iv2 = 0x72641663;
}

void random_generate_next(void)
{
    data.pool[data.pool_index++] = data.random1_7bit;
    if (data.pool_index >= MAX_RANDOM) {
        data.pool_index = 0;
    }
    for (int i = 0; i < 31; i++) {
        unsigned int r1 = (((data.iv1 & 0x10) >> 4) ^ data.iv1) & 1;
        unsigned int r2 = (((data.iv2 & 0x10) >> 4) ^ data.iv2) & 1;
        data.iv1 = data.iv1 >> 1;
        data.iv2 = data.iv2 >> 1;
        if (r1) {
            data.iv1 |= 0x40000000;
        }
        if (r2) {
            data.iv2 |= 0x40000000;
        }
    }
    data.random1_7bit = data.iv1 & 0x7f;
    data.random1_15bit = data.iv1 & 0x7fff;
    data.random2_7bit = data.iv2 & 0x7f;
    data.random2_15bit = data.iv2 & 0x7fff;
    reseed_sim();
}

void random_generate_pool(void)
{
    data.pool_index = 0;
    for (int i = 0; i < MAX_RANDOM; i++) {
        random_generate_next();
    }
}

int8_t random_byte(void)
{
    return data.random1_7bit;
}

int8_t random_byte_alt(void)
{
    return data.random2_7bit;
}

int16_t random_short(void)
{
    return data.random1_15bit;
}

int16_t random_short_alt(void)
{
    return data.random2_15bit;
}


int32_t random_from_pool(int index)
{
    return data.pool[(data.pool_index + index) % MAX_RANDOM];
}

// The pool is not stored in saved games. Rebuild it from the saved state, so that every
// computer that loads the same saved game carries on with the same pool. Without this the
// pool is whatever the program happened to generate before the load, which differs per player.
static void rebuild_pool_from_state(void)
{
    uint32_t iv1 = data.iv1;
    uint32_t iv2 = data.iv2;
    // Use a separate sequence, so the pool does not simply hold the upcoming random numbers
    data.iv1 = (iv1 ^ 0x2a5a5a5a) & 0x7fffffff;
    data.iv2 = (iv2 ^ 0x15a5a5a5) & 0x7fffffff;
    if (!data.iv1) {
        data.iv1 = 0x2a5a5a5a;
    }
    if (!data.iv2) {
        data.iv2 = 0x15a5a5a5;
    }
    random_generate_pool();
    data.iv1 = iv1;
    data.iv2 = iv2;
    data.pool_index = 0;
    data.random1_7bit = data.iv1 & 0x7f;
    data.random1_15bit = data.iv1 & 0x7fff;
    data.random2_7bit = data.iv2 & 0x7f;
    data.random2_15bit = data.iv2 & 0x7fff;
}

void random_load_state(buffer *buf)
{
    data.iv1 = buffer_read_u32(buf);
    data.iv2 = buffer_read_u32(buf);
    rebuild_pool_from_state();
    reseed_sim();
}

void random_save_state(buffer *buf)
{
    buffer_write_u32(buf, data.iv1);
    buffer_write_u32(buf, data.iv2);
}

int random_sim(void)
{
    // xorshift32
    uint32_t x = data.sim_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    data.sim_state = x;
    return (int) ((x >> 8) & 0x7fff);
}

int random_between_sim(int min, int max)
{
    int diff = max - min;
    int rnd = 0;
    if (diff > 0) {
        rnd = random_sim() % diff;
    }
    return min + rnd;
}

int random_from_stdlib(void) {
    time_t t;
    t = time(&t);
    if (data.last_seed != t) {
        srand((unsigned int) t);
        data.last_seed = t;
    }
    return rand();
}

int random_between_from_stdlib(int min, int max)
{
    int diff = max - min;
    int rnd = 0;
    if (diff > 0) {
        rnd = random_from_stdlib() % diff;
    }
    return min + rnd;
}

double random_fractional_from_stdlib(void)
{
    return (double) random_from_stdlib() / (double) RAND_MAX;
}
