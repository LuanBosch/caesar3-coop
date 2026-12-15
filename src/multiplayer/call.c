#include "call.h"

#include "multiplayer/command.h"
#include "multiplayer/session.h"

#include <stdarg.h>
#include <string.h>

void multiplayer_call(int call, int num_args, ...)
{
    int32_t params[MULTIPLAYER_COMMAND_MAX_PARAMS];
    if (num_args < 0) {
        num_args = 0;
    }
    if (num_args > MULTIPLAYER_CALL_MAX_ARGS) {
        num_args = MULTIPLAYER_CALL_MAX_ARGS;
    }
    params[0] = call;
    va_list args;
    va_start(args, num_args);
    for (int i = 0; i < num_args; i++) {
        params[1 + i] = (int32_t) va_arg(args, int);
    }
    va_end(args);
    multiplayer_command_issue(MULTIPLAYER_COMMAND_CALL, 1 + num_args, params);
}

int multiplayer_call_player(void)
{
    int player = multiplayer_command_current_player();
    return player < 0 ? 0 : player;
}

int multiplayer_call_is_mine(void)
{
    return multiplayer_call_player() == multiplayer_session_local_player();
}

static int money_is_shared;

void multiplayer_call_share_money(void)
{
    money_is_shared = 1;
}

int multiplayer_call_money_is_shared(void)
{
    return money_is_shared;
}

int multiplayer_call_is_well_formed(const int32_t *params, int num_params)
{
    if (num_params < 1 || num_params > 1 + MULTIPLAYER_CALL_MAX_ARGS) {
        return 0;
    }
    int call = params[0];
    if (call < MULTIPLAYER_CALL_CORE_FIRST || call >= MULTIPLAYER_CALL_END) {
        return 0;
    }
    // Only the host says that a player has gone
    return call != MP_CALL_PLAYER_LEFT;
}

void multiplayer_call_execute(const int32_t *params, int num_params)
{
    if (num_params < 1) {
        return;
    }
    int32_t args[MULTIPLAYER_CALL_MAX_ARGS];
    memset(args, 0, sizeof(args));
    int num_args = num_params - 1;
    if (num_args > MULTIPLAYER_CALL_MAX_ARGS) {
        num_args = MULTIPLAYER_CALL_MAX_ARGS;
    }
    for (int i = 0; i < num_args; i++) {
        args[i] = params[1 + i];
    }
    int call = params[0];
    money_is_shared = 0;
    if (call >= MULTIPLAYER_CALL_BUILDINGS_FIRST && call < MULTIPLAYER_CALL_END) {
        multiplayer_call_buildings_execute(call, args, num_args);
    } else if (call >= MULTIPLAYER_CALL_ADVISORS_FIRST) {
        multiplayer_call_advisors_execute(call, args, num_args);
    } else if (call >= MULTIPLAYER_CALL_CORE_FIRST) {
        multiplayer_call_core_execute(call, args, num_args);
    }
}
