#include "session.h"

#include "building/building.h"
#include "building/construction.h"
#include "building/menu.h"
#include "building/rotation.h"
#include "building/state.h"
#include "city/finance.h"
#include "city/buildings.h"
#include "building/count.h"
#include "city/labor.h"
#include "city/migration.h"
#include "city/ratings.h"
#include "city/mission.h"
#include "city/sentiment.h"
#include "city/victory.h"
#include "city/view.h"
#include "city/warning.h"
#include "core/buffer.h"
#include "core/config.h"
#include "core/log.h"
#include "core/string.h"
#include "core/time.h"
#include "editor/editor.h"
#include "figure/action.h"
#include "figure/formation.h"
#include "game/campaign.h"
#include "core/encoding.h"
#include "empire/city.h"
#include "game/resource.h"
#include "scenario/invasion.h"
#include "scenario/request.h"
#include "city/population.h"
#include "game/time.h"
#include "scenario/criteria.h"
#include "scenario/map.h"
#include "scenario/property.h"
#include "game/file.h"
#include "game/file_io.h"
#include "game/settings.h"
#include "game/speed.h"
#include "game/state.h"
#include "game/system.h"
#include "game/tick.h"
#include "game/orientation.h"
#include "graphics/window.h"
#include "city/culture.h"
#include "city/gods.h"
#include "city/resource.h"
#include "window/advisor/ratings.h"
#include "window/advisors.h"
#include "figure/roamer_preview.h"
#include "city/constants.h"
#include "building/house_population.h"
#include "city/emperor.h"
#include "input/hotkey.h"
#include "input/mouse.h"
#include "map/aqueduct.h"
#include "map/building.h"
#include "map/grid.h"
#include "map/road_network.h"
#include "map/road_access.h"
#include "map/terrain.h"
#include "map/water_supply.h"
#include "multiplayer/call.h"
#include "multiplayer/call_advisors.h"
#include "multiplayer/checksum.h"
#include "multiplayer/extra_state.h"
#include "multiplayer/feed.h"
#include "multiplayer/players.h"
#include "multiplayer/relay.h"
#include "multiplayer/socket.h"
#include "sound/music.h"
#include "translation/translation.h"
#include "widget/minimap.h"
#include "window/building_info.h"
#include "window/multiplayer_chat.h"
#include "window/multiplayer_lobby.h"
#include "window/multiplayer_players.h"
#include "graphics/screenshot.h"
#include "building/properties.h"
#include "window/city.h"
#include "window/hotkey_config.h"
#include "window/empire.h"
#include "window/message_list.h"
#include "graphics/screen.h"
#include "window/plain_message_dialog.h"
#include "window/mission_briefing.h"
#include "window/mission_end.h"
#include "window/video.h"
#include "window/victory_dialog.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PROTOCOL_MAGIC 0x43334d50u // "C3MP"
#define PROTOCOL_VERSION 4
// The name of this version of the co-op game. Two copies only play together when they carry the same name,
// whatever computer they were built for (Windows, Mac). Give it a new name with every change that the
// other copies must have too. "coop 3" came with release 3 (money per player, lending legions, chat),
// "coop 4" with release 4 (a workforce of their own for every player), "coop 5" with release 5 (own goods),
// "coop 6" with release 6 (own taxes, wages, mood and migration), "coop 7" with release 7 (own ratings),
// "coop 11" with release 11 (shared goods, workers, trade and temples), "coop 13" with release 13 (the
// campaign goes on after mission 11: a copy without those missions would play them by other rules),
// "coop 14" with release 14 (players can clear each other's buildings; the city sent at the start of a
// mission says whether the briefing is shown), "coop 16" with release 16 (one barracks for every player).
#define COOP_VERSION "coop 16"

#define CHECKSUM_INTERVAL 50       // ticks: once per game day
#define ADVISOR_REFRESH_INTERVAL 50 // ticks: one game day
#define CHECKSUM_HISTORY 64
#define MAX_PENDING_REPORTS 32
#define NORMAL_TICKS_PER_FRAME 20
#define CATCH_UP_BUDGET_MS 12
#define CATCH_UP_THRESHOLD_TICKS 40
#define MAX_SCHEDULED_TICKS_PER_FRAME 20
#define TICK_HEARTBEAT_MS 250
#define MIN_RESYNC_INTERVAL_MS 1000
#define CONNECT_TIMEOUT_MS 5000
#define HELLO_TIMEOUT_MS 10000
#define VERSION_MAX 96
#define CONTROL_SETTLE_MS 700
#define HOST_SILENT_MS 6000
#define WAITING_NOTICE_INTERVAL_MS 8000
#define REJECT_LINGER_MS 1500
#define MAX_CLOSING_CONNECTIONS 8
#define MAX_WAITING_CONNECTIONS 4
#define CLIENT_ADDRESS_MAX 128
// A player whose connection dropped tries to get back in by itself for this long
#define REJOIN_GIVE_UP_MS 600000
#define REJOIN_FIRST_TRY_MS 1500
#define REJOIN_TRY_INTERVAL_MS 4000
#define REJOIN_CONNECT_TIMEOUT_MS 1200
// The relay for room codes is further away than a host on the same network
#define RELAY_CONNECT_TIMEOUT_MS 8000
#define ROOM_OPEN_TIMEOUT_MS 8000
#define ROOM_RETRY_INTERVAL_MS 6000
#define ROOM_RETRY_TIMEOUT_MS 4000
// What comes before a room code where an address is kept: "room:K7MQP"
#define ROOM_ADDRESS_PREFIX "room:"
// A host that says nothing at all for this long is gone, even if the connection still looks open
#define HOST_GONE_MS 20000
#define TALK_WINDOW_MS 5000
#define TALK_MAX_IN_WINDOW 8

enum {
    MSG_HELLO = 1,           // client to host: who am I, which version do I run
    MSG_WELCOME = 2,         // host to client: your player id
    MSG_REJECT = 3,          // host to client: you cannot join, and why
    MSG_SNAPSHOT = 4,        // host to client: the whole city plus the host's gameplay settings
    MSG_COMMAND = 5,         // host to client: a player command and the tick to apply it at
    MSG_COMMAND_REQUEST = 6, // client to host: the local player did something
    MSG_TICK = 7,            // host to client: the simulation may run up to this tick
    MSG_CHECKSUM = 8,        // client to host: checksum of my city at a tick
    MSG_HOST_AWAY = 9,       // host to client: the host left the city, wait for the next one
    MSG_MISSION_OVER = 10,   // both ways: on this computer the mission ended at this tick
    MSG_CONTROL = 11,        // client to host: the local player paused, unpaused or changed the game speed
    MSG_TALK = 12            // both ways: a chat line or a "look here" marker, see multiplayer/feed.h
};

enum {
    CONTROL_PAUSE = 1,
    CONTROL_SPEED = 2
};

// Why this computer is standing still, for the line that tells the player so
enum {
    WAITING_FOR_NOTHING = 0,
    WAITING_MISSION_WON = 1,
    WAITING_MISSION_LOST = 2,
    WAITING_HOST_AWAY = 3,
    WAITING_TO_REJOIN = 4
};

enum {
    REJECT_FULL = 1,
    REJECT_VERSION = 2,
    REJECT_BAD_HELLO = 3
};

typedef enum {
    PEER_FREE,
    PEER_CONNECTED, // connection made, waiting for the hello
    PEER_JOINING,   // hello accepted, waiting for the next snapshot
    PEER_ACTIVE     // has the city and follows the tick stream
} peer_state;

typedef struct {
    uint32_t tick;
    uint32_t combined;
    int num_pieces;
    uint32_t pieces[MULTIPLAYER_CHECKSUM_MAX_PIECES];
} checksum_report;

typedef struct {
    peer_state state;
    multiplayer_connection *connection;
    char name[MULTIPLAYER_PLAYER_NAME_MAX];
    time_millis connected_at;
    int mission_over_reported;    // this player's city says the mission is over...
    uint32_t mission_over_tick;   // ...since this tick
    int num_pending;
    checksum_report pending[MAX_PENDING_REPORTS];
    time_millis talk_window_at;   // chat lines and markers are counted per stretch of time...
    int talk_in_window;           // ...so that nobody can drown the others in them
} peer;

typedef struct {
    uint32_t exec_tick;
    multiplayer_command command;
} queued_command;

typedef struct {
    uint8_t *data;
    size_t size;
    size_t capacity;
} byte_writer;

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t position;
    int failed;
} byte_reader;

typedef struct {
    int camera_x;
    int camera_y;
    int scale;
    int orientation;
    int overlay;
    int speed;
    int paused;
    building_type construction_type;
    building_rotation_state construction_rotation;
    int selected_legion;
} local_view_state;

// Config values the simulation reads. The host's values apply to everybody.
static const config_key SYNCED_CONFIG_KEYS[] = {
    CONFIG_GP_FIX_IMMIGRATION_BUG,
    CONFIG_GP_FIX_100_YEAR_GHOSTS,
    CONFIG_GP_CH_MAX_GRAND_TEMPLES,
    CONFIG_GP_CH_JEALOUS_GODS,
    CONFIG_GP_CH_GLOBAL_LABOUR,
    CONFIG_GP_CH_RETIRE_AT_60,
    CONFIG_GP_CH_FIXED_WORKERS,
    CONFIG_GP_CH_WOLVES_BLOCK,
    CONFIG_GP_CH_NO_SUPPLIER_DISTRIBUTION,
    CONFIG_GP_CH_GETTING_GRANARIES_GO_OFFROAD,
    CONFIG_GP_CH_GRANARIES_GET_DOUBLE,
    CONFIG_GP_CH_ALLOW_EXPORTING_FROM_GRANARIES,
    CONFIG_GP_CH_TOWER_SENTRIES_GO_OFFROAD,
    CONFIG_GP_CH_FARMS_DELIVER_CLOSE,
    CONFIG_GP_CH_DELIVER_ONLY_TO_ACCEPTING_GRANARIES,
    CONFIG_GP_CH_ALL_HOUSES_MERGE,
    CONFIG_GP_CH_RANDOM_COLLAPSES_TAKE_MONEY,
    CONFIG_GP_CH_MULTIPLE_BARRACKS,
    CONFIG_GP_CH_WAREHOUSES_DONT_ACCEPT,
    CONFIG_GP_CH_MARKETS_DONT_ACCEPT,
    CONFIG_GP_CH_WAREHOUSES_GRANARIES_OVER_ROAD_PLACEMENT,
    CONFIG_GP_CH_HOUSES_DONT_EXPAND_INTO_GARDENS,
    CONFIG_GP_CH_MONUMENTS_BOOST_CULTURE_RATING,
    CONFIG_GP_CH_DISABLE_INFINITE_WOLVES_SPAWNING,
    CONFIG_GP_CH_ROAMERS_DONT_SKIP_CORNERS,
    CONFIG_GP_CH_AUTO_KILL_ANIMALS,
    CONFIG_GP_CH_GATES_DEFAULT_TO_PASS_ALL_WALKERS,
    CONFIG_GP_CH_ADVANCED_TAX_WAGE_SENTIMENT_CONTRIBUTION,
    CONFIG_GP_CARAVANS_MOVE_OFF_ROAD,
    CONFIG_GP_STORAGE_INCREMENT_4,
    CONFIG_GP_CH_PATRICIAN_DEVOLUTION_FIX,
    CONFIG_GP_CH_ENABLE_GETTING_WHILE_STOCKPILED,
    CONFIG_GP_CH_CART_DEPOT_ADVANCED,
    CONFIG_GP_CH_STORAGE_REQUESTS_RESPECT_MAINTAIN,
    CONFIG_GP_CH_MARKET_RANGE,
    CONFIG_GP_CH_HOUSING_PRE_MERGE_VACANT_LOTS,
    CONFIG_GP_CH_ALWAYS_DESTROY_BRIDGES,
    CONFIG_GP_CH_GRANARY_DEFAULT_TO_PASS_ALL_WALKERS,
    CONFIG_GP_CH_WAREHOUSE_DEFAULT_TO_PASS_ALL_WALKERS,
    CONFIG_GP_CH_HOUSING_DO_NOT_SPAWN_PLEBIANS,
    CONFIG_GP_CH_AUTO_CLEAR_TREES,
    CONFIG_GP_CH_HOUSING_DO_NOT_SPAWN_DOGS,
    CONFIG_GP_CH_ENEMIES_RETREAT_FAST,
    CONFIG_UI_PAVED_ROADS_NEAR_GRANNARIES,
    CONFIG_FIX_EMPIRE_MAP_DIMENSIONS
};
#define NUM_SYNCED_CONFIG_KEYS ((int) (sizeof(SYNCED_CONFIG_KEYS) / sizeof(SYNCED_CONFIG_KEYS[0])))

static struct {
    multiplayer_role role;
    int local_player;
    char player_name[MULTIPLAYER_PLAYER_NAME_MAX];
    int have_state;        // the shared city is loaded on this computer
    int generation_synced; // load counter of the city that belongs to the session
    uint32_t epoch;        // goes up with every snapshot
    uint32_t sim_tick;     // ticks executed
    uint32_t authorized;   // ticks that may be executed
    int catching_up;
    int num_resyncs;
    time_millis started_at;
    int mission_over;      // won or lost: nothing runs until the host has decided what comes next
    int mission_won;
    int mission_over_announced; // the other side was told
    int mission_start_save_due; // host: a mission was started from its briefing, its first tick writes the save
    int briefing_due;           // host: the same start: the first city sent tells the other players to show the briefing
    int briefing_generation;    // host: the city that start belongs to (game_file_load_generation)
    int waiting_reason;    // client: what to tell the player while the city stands still
    time_millis waiting_notice_at;
    struct {
        queued_command *items;
        int count;
        int capacity;
    } queue;
    struct {
        uint8_t *data;
        size_t size;
        uint32_t tick;
        uint32_t epoch;
        int briefing; // the host has just started this mission from its briefing
        int32_t extra[MULTIPLAYER_EXTRA_STATE_VALUES];
    } pending_snapshot;
    struct {
        multiplayer_listener *listener;
        // The room on the relay through which players join with a room code, 0 if there is none
        multiplayer_relay_room *room;
        int room_is_lost;
        time_millis room_next_try;
        peer peers[MULTIPLAYER_MAX_PLAYERS]; // index is the player id, entry 0 is not used
        struct {
            multiplayer_connection *connection;
            time_millis close_at;
        } closing[MAX_CLOSING_CONNECTIONS]; // refused connections, kept open until the reason was delivered
        struct {
            multiplayer_connection *connection;
            time_millis since;
        } waiting[MAX_WAITING_CONNECTIONS]; // connections that came while every seat was taken
        int city_active;
        uint32_t city_epoch; // first snapshot of the city that is open now: older orders are for another city
        int resync_needed;
        time_millis last_resync;
        time_millis last_schedule;
        time_millis last_tick_message;
        uint32_t settings_sent; // signature of the options the other players were given last
        uint32_t last_authorized_sent;
        int last_paused_sent;
        int last_speed_sent;
        multiplayer_checksum history[CHECKSUM_HISTORY];
        uint32_t history_tick[CHECKSUM_HISTORY];
        uint8_t history_valid[CHECKSUM_HISTORY];
    } host;
    struct {
        multiplayer_connection *connection;
        int welcomed;
        int host_paused;       // pause and speed as the host last gave them: a difference means
        int host_speed;        // the player at this computer changed them
        int control_valid;
        time_millis control_sent_at;
        time_millis last_message_at;
        char address[CLIENT_ADDRESS_MAX]; // where the host is, for joining again when the connection drops
        int port;
        int rejoining;                    // the connection dropped: trying to get back in
        time_millis rejoin_since;
        time_millis rejoin_next_try;
    } client;
    struct {
        multiplayer_session_test_options options;
        FILE *log;
        int frames;
        int desync_done;
        int drop_done;
        int split_done;
        int rates_done;
        int room_drop_done;
        int room_cut_done;
        int lends_sent;
        int lines_said;
        int dumps_written;
        int windows_closed;
        int builds_sent;
        int previews_changed_city;
        int edge_x; // the key test rests the mouse on an edge of the screen: -1, 0 or 1
        int edge_y;
        int owner_rule_broken;
        int cleared_of_others; // buildings of another player in the game that a clear order took away
        int windows_opened;
        int last_advisor;
        struct {
            int stage;
            int frames_left;
            int x_start, y_start, x_end, y_end;
            int builds;
            int dropped;
            int on_animals;
        } mouse;
        struct {
            int valid;
            uint32_t epoch;
            uint32_t tick;
            int window;
            int type;
            int mouse_stage;
        } idle;
        struct {
            int stage;
            int frames_left;
            int clicks_left;
            int sequences;
            int clicks;
            int last_x, last_y;
            int last_window;
            int last_opened; // what the sequence opened: 100 + advisor, 200 building window, 300 empire, 400 messages
            int pressed; // 1 left button, 2 right button
        } ui;
        int pauses;
        int unpauses;
        int gifts;
        time_millis paused_since;
        int window_before_valid;
        int evidence_frozen;
        int rotations_sent;
        uint32_t random_state;
        time_millis window_open_since;
        time_millis mission_over_since;
        time_millis briefing_open_since;
        int mission_choice_made;
        int map_shot_done;
        int clear_done;
        int barracks_orders;
        int fort_ordered;
        time_millis screens_step_at;
    } test;
} data;

static multiplayer_checksum scratch_checksum;
static int running_tick;

static int is_city_window(void);

// --- logging ---

static void session_log(const char *format, ...)
{
    char text[400];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    log_info("Multiplayer:", text, 0);
    if (data.test.log) {
        fprintf(data.test.log, "# %s\n", text);
        fflush(data.test.log);
    }
}

// --- telling the player ---

// Names come from the command line and from the other computers, and what is shown on screen
// here is plain text: any other character becomes a question mark
static void make_plain_text(char *text)
{
    for (char *c = text; *c; c++) {
        if ((unsigned char) *c < 0x20 || (unsigned char) *c > 0x7e) {
            *c = '?';
        }
    }
}

// A line at the top of the city screen. It fades after a few seconds. The game wipes these lines
// in every window but the plain city screen, so a line waits here until that screen is showing.
#define MAX_WAITING_LINES 4
#define LINE_LENGTH 120

static struct {
    char text[MAX_WAITING_LINES][LINE_LENGTH];
    int count;
} waiting_lines;

static void show_city_notice(const char *format, ...)
{
    if (waiting_lines.count == MAX_WAITING_LINES) {
        // The oldest one makes room
        memmove(waiting_lines.text[0], waiting_lines.text[1], (MAX_WAITING_LINES - 1) * LINE_LENGTH);
        waiting_lines.count--;
    }
    char *text = waiting_lines.text[waiting_lines.count++];
    va_list args;
    va_start(args, format);
    vsnprintf(text, LINE_LENGTH, format, args);
    va_end(args);
    make_plain_text(text);
}

void multiplayer_session_show_city_notice(const char *text)
{
    // A player who clicks the same thing again does not get the same line again
    for (int i = 0; i < waiting_lines.count; i++) {
        if (strncmp(waiting_lines.text[i], text, LINE_LENGTH - 1) == 0) {
            return;
        }
    }
    show_city_notice("%s", text);
}

static void post_city_notices(void)
{
    if (!waiting_lines.count || !(window_is(WINDOW_CITY) || window_is(WINDOW_BUILDING_INFO))) {
        return;
    }
    for (int i = 0; i < waiting_lines.count; i++) {
        city_warning_show_notice(string_from_ascii(waiting_lines.text[i]));
    }
    waiting_lines.count = 0;
}

// A message the player has to click away: for things that must not go unnoticed, such as no
// longer being in the shared game. It is kept until the player is on the main menu or in the
// city: opened on top of the start-up screens or of another dialog it would get lost.
static struct {
    int waiting;
    translation_key message;
    char detail[200];
} pending_notice;

static void show_notice_dialog(translation_key message, const char *detail)
{
    pending_notice.waiting = 1;
    pending_notice.message = message;
    snprintf(pending_notice.detail, sizeof(pending_notice.detail), "%s", detail ? detail : "");
    make_plain_text(pending_notice.detail);
}

void multiplayer_session_show_pending_notice(void)
{
    static uint8_t detail_text[200];
    if (data.role == MULTIPLAYER_ROLE_NONE && data.test.options.exit_after_seconds > 0 && data.started_at &&
        time_get_millis() - data.started_at > (time_millis) data.test.options.exit_after_seconds * 1000) {
        // Test: a player who is no longer in the session still closes the game when the time is up
        data.test.options.exit_after_seconds = 0;
        log_info("Multiplayer:", "TEST: time is up, and this player had left the session", 0);
        system_exit();
        return;
    }
    if (!pending_notice.waiting ||
        !(window_is(WINDOW_MAIN_MENU) || window_is(WINDOW_CITY) || window_is(WINDOW_CITY_MILITARY))) {
        return;
    }
    const mouse *m = mouse_get();
    if (m->left.is_down || m->middle.is_down || m->right.is_down) {
        // Letting go of a button that is held now would count as closing the dialog
        return;
    }
    pending_notice.waiting = 0;
    string_copy(string_from_ascii(pending_notice.detail), detail_text, sizeof(detail_text));
    window_plain_message_dialog_show_with_extra(TR_MULTIPLAYER_NOTICE_TITLE, pending_notice.message, detail_text, 0);
}

static void set_waiting_reason(int reason)
{
    data.waiting_reason = reason;
    data.waiting_notice_at = 0;
}

// Repeats the reason for as long as the city stands still, so a player who looks up from
// something else still finds out why nothing moves
static void show_waiting_notice(time_millis now)
{
    if (data.waiting_reason == WAITING_FOR_NOTHING) {
        return;
    }
    if (!window_is(WINDOW_CITY)) {
        // Any other window wipes the line: it is due again as soon as the city screen is back
        data.waiting_notice_at = 0;
        return;
    }
    if (data.waiting_notice_at && now - data.waiting_notice_at < WAITING_NOTICE_INTERVAL_MS) {
        return;
    }
    data.waiting_notice_at = now ? now : 1;
    switch (data.waiting_reason) {
        case WAITING_MISSION_WON:
            show_city_notice("Mission won! Waiting for the host to choose what comes next.");
            break;
        case WAITING_MISSION_LOST:
            show_city_notice("Mission lost. Waiting for the host to choose what comes next.");
            break;
        case WAITING_HOST_AWAY:
            show_city_notice("The host has left this city. Waiting for the host to open a city.");
            break;
        case WAITING_TO_REJOIN:
            show_city_notice("The connection to the host was lost. Trying to rejoin...");
            break;
        default:
            break;
    }
}

// --- message building and parsing ---

static void writer_reserve(byte_writer *writer, size_t extra)
{
    if (writer->size + extra <= writer->capacity) {
        return;
    }
    size_t capacity = writer->capacity ? writer->capacity : 256;
    while (capacity < writer->size + extra) {
        capacity *= 2;
    }
    uint8_t *bytes = realloc(writer->data, capacity);
    if (!bytes) {
        log_error("Multiplayer: out of memory", 0, 0);
        abort();
    }
    writer->data = bytes;
    writer->capacity = capacity;
}

static void write_u8(byte_writer *writer, uint32_t value)
{
    writer_reserve(writer, 1);
    writer->data[writer->size++] = (uint8_t) value;
}

static void write_u16(byte_writer *writer, uint32_t value)
{
    write_u8(writer, value & 0xff);
    write_u8(writer, (value >> 8) & 0xff);
}

static void write_u32(byte_writer *writer, uint32_t value)
{
    write_u16(writer, value & 0xffff);
    write_u16(writer, (value >> 16) & 0xffff);
}

static void write_bytes(byte_writer *writer, const void *bytes, size_t size)
{
    writer_reserve(writer, size);
    memcpy(writer->data + writer->size, bytes, size);
    writer->size += size;
}

static void write_text(byte_writer *writer, const char *text)
{
    size_t length = strlen(text);
    if (length > 255) {
        length = 255;
    }
    write_u8(writer, (uint32_t) length);
    write_bytes(writer, text, length);
}

static void reader_init(byte_reader *reader, const uint8_t *bytes, size_t size)
{
    reader->data = bytes;
    reader->size = size;
    reader->position = 0;
    reader->failed = 0;
}

static uint32_t read_u8(byte_reader *reader)
{
    if (reader->position + 1 > reader->size) {
        reader->failed = 1;
        return 0;
    }
    return reader->data[reader->position++];
}

static uint32_t read_u16(byte_reader *reader)
{
    uint32_t low = read_u8(reader);
    return low | (read_u8(reader) << 8);
}

static uint32_t read_u32(byte_reader *reader)
{
    uint32_t low = read_u16(reader);
    return low | (read_u16(reader) << 16);
}

static void read_text(byte_reader *reader, char *text, size_t max_size)
{
    size_t length = read_u8(reader);
    if (reader->position + length > reader->size) {
        reader->failed = 1;
        length = 0;
    }
    size_t copied = length < max_size - 1 ? length : max_size - 1;
    memcpy(text, reader->data + reader->position, copied);
    text[copied] = 0;
    reader->position += length;
}

static void send_writer(multiplayer_connection *connection, uint8_t type, byte_writer *writer)
{
    multiplayer_socket_send(connection, type, writer->data, writer->size);
    writer->size = 0;
}

// --- command queue ---

static void queue_push(uint32_t exec_tick, const multiplayer_command *command)
{
    if (data.queue.count == data.queue.capacity) {
        int capacity = data.queue.capacity ? data.queue.capacity * 2 : 64;
        queued_command *items = realloc(data.queue.items, capacity * sizeof(queued_command));
        if (!items) {
            log_error("Multiplayer: out of memory, command dropped", 0, 0);
            return;
        }
        data.queue.items = items;
        data.queue.capacity = capacity;
    }
    data.queue.items[data.queue.count].exec_tick = exec_tick;
    data.queue.items[data.queue.count].command = *command;
    data.queue.count++;
}

static void queue_clear(void)
{
    data.queue.count = 0;
}

static void write_command(byte_writer *writer, const multiplayer_command *command)
{
    write_u16(writer, (uint32_t) command->type);
    write_u8(writer, (uint32_t) command->num_params);
    for (int i = 0; i < command->num_params; i++) {
        write_u32(writer, (uint32_t) command->params[i]);
    }
}

static int read_command(byte_reader *reader, multiplayer_command *command)
{
    memset(command, 0, sizeof(multiplayer_command));
    command->type = (int) read_u16(reader);
    command->num_params = (int) read_u8(reader);
    if (command->num_params > MULTIPLAYER_COMMAND_MAX_PARAMS) {
        return 0;
    }
    for (int i = 0; i < command->num_params; i++) {
        command->params[i] = (int32_t) read_u32(reader);
    }
    return !reader->failed && command->type > MULTIPLAYER_COMMAND_NONE && command->type < MULTIPLAYER_COMMAND_TYPE_MAX;
}

static multiplayer_checksum command_checksum;

static void log_command_result(const multiplayer_command *command, uint32_t checksum_before)
{
    static uint32_t last_epoch, last_tick;
    static int index_in_tick;
    static int names_written;
    multiplayer_checksum_compute(&command_checksum);
    if (!names_written) {
        names_written = 1;
        fprintf(data.test.log, "XN");
        for (int i = 0; i < command_checksum.num_pieces; i++) {
            if (!multiplayer_checksum_is_local_piece(command_checksum.pieces[i].name)) {
                fprintf(data.test.log, " %s", command_checksum.pieces[i].name);
            }
        }
        fprintf(data.test.log, "\n");
    }
    if (last_epoch != data.epoch || last_tick != data.sim_tick) {
        last_epoch = data.epoch;
        last_tick = data.sim_tick;
        index_in_tick = 0;
    }
    fprintf(data.test.log, "X %u %u %d %08x %08x player %d type %d params", data.epoch, data.sim_tick,
        index_in_tick++, checksum_before, command_checksum.combined, command->player, command->type);
    for (int i = 0; i < command->num_params; i++) {
        fprintf(data.test.log, " %d", (int) command->params[i]);
    }
    fprintf(data.test.log, " pieces");
    for (int i = 0; i < command_checksum.num_pieces; i++) {
        if (!multiplayer_checksum_is_local_piece(command_checksum.pieces[i].name)) {
            fprintf(data.test.log, " %08x", command_checksum.pieces[i].checksum);
        }
    }
    fprintf(data.test.log, "\n");
}

static void execute_due_commands(void)
{
    int executed = 0;
    while (executed < data.queue.count && data.queue.items[executed].exec_tick <= data.sim_tick) {
        // Copy first: executing a command may add to the queue and move it in memory
        queued_command queued = data.queue.items[executed];
        executed++;
        if (queued.exec_tick < data.sim_tick) {
            session_log("command for tick %u arrived late, at tick %u", queued.exec_tick, data.sim_tick);
        }
        int verify = data.test.log && data.test.options.verify_commands;
        uint32_t checksum_before = 0;
        if (verify) {
            multiplayer_checksum_compute(&command_checksum);
            checksum_before = command_checksum.combined;
            fprintf(data.test.log, "XB %u %u %08x pieces", data.epoch, data.sim_tick, checksum_before);
            for (int i = 0; i < command_checksum.num_pieces; i++) {
                if (!multiplayer_checksum_is_local_piece(command_checksum.pieces[i].name)) {
                    fprintf(data.test.log, " %08x", command_checksum.pieces[i].checksum);
                }
            }
            fprintf(data.test.log, "\n");
        }
        // Test: the order of one player may never take a building away from another player who is in the game
        int buildings_before[MULTIPLAYER_SEATS];
        int people;
        if (data.test.log) {
            for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
                multiplayer_players_count_town(seat, &people, &buildings_before[seat]);
            }
        }
        multiplayer_command_execute(&queued.command);
        if (data.test.log) {
            for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
                int buildings;
                multiplayer_players_count_town(seat, &people, &buildings);
                if (seat != queued.command.player && multiplayer_players_get(seat)->present &&
                    buildings < buildings_before[seat]) {
                    if (MULTIPLAYER_SHARED_DEMOLITION && queued.command.type == MULTIPLAYER_COMMAND_BUILD &&
                        queued.command.params[0] == BUILDING_CLEAR_LAND) {
                        // Players may clear each other's buildings away
                        data.test.cleared_of_others += buildings_before[seat] - buildings;
                        continue;
                    }
                    data.test.owner_rule_broken++;
                    session_log("TEST: OWNER RULE BROKEN at tick %u: an order of player %d (type %d, first values %d %d %d) "
                        "took %d buildings from player %d", data.sim_tick, queued.command.player,
                        (int) queued.command.type, (int) queued.command.params[0], (int) queued.command.params[1],
                        (int) queued.command.params[2], buildings_before[seat] - buildings, seat);
                }
            }
        }
        if (verify) {
            log_command_result(&queued.command, checksum_before);
        }
    }
    if (executed) {
        data.queue.count -= executed;
        memmove(data.queue.items, data.queue.items + executed, data.queue.count * sizeof(queued_command));
    }
}

// --- local state ---

static int is_city_window(void)
{
    switch (window_get_id()) {
        case WINDOW_CITY:
        case WINDOW_CITY_MILITARY:
        case WINDOW_SLIDING_SIDEBAR:
        case WINDOW_OVERLAY_MENU:
        case WINDOW_MILITARY_MENU:
        case WINDOW_BUILD_MENU:
            return 1;
        default:
            return 0;
    }
}

// Windows a player opens over the city. In a game for one the city stands still while they are open.
// In a co-op game it runs on: the other players do not wait, and what the player orders in such a
// window is carried out a few frames later, while the window is still open.
static int is_window_over_city(void)
{
    switch (window_get_id()) {
        case WINDOW_TOP_MENU:
        case WINDOW_MESSAGE_DIALOG:
        case WINDOW_MESSAGE_LIST:
        case WINDOW_BUILDING_INFO:
        case WINDOW_CITY_MAIN_MENU:
        case WINDOW_HOLD_GAMES:
        case WINDOW_RACE_BET:
        case WINDOW_ADVISORS:
        case WINDOW_LABOR_PRIORITY:
        case WINDOW_SET_SALARY:
        case WINDOW_DONATE_TO_CITY:
        case WINDOW_GIFT_TO_EMPEROR:
        case WINDOW_TRADE_PRICES:
        case WINDOW_RESOURCE_SETTINGS:
        case WINDOW_HOLD_FESTIVAL:
        case WINDOW_EPITHETS:
        case WINDOW_EMPIRE:
        case WINDOW_TRADE_OPENED:
        case WINDOW_TRADE_LEDGER:
        case WINDOW_DIFFICULTY_OPTIONS:
        case WINDOW_DISPLAY_OPTIONS:
        case WINDOW_SOUND_OPTIONS:
        case WINDOW_SPEED_OPTIONS:
        case WINDOW_SELECT_LIST:
        case WINDOW_NUMERIC_INPUT:
        case WINDOW_POPUP_DIALOG:
        case WINDOW_PLAIN_MESSAGE_DIALOG:
        case WINDOW_CONFIG:
        case WINDOW_HOTKEY_CONFIG:
        case WINDOW_HOTKEY_EDITOR:
        case WINDOW_FILE_DIALOG:
        case WINDOW_CUSTOM_MESSAGE:
        case WINDOW_TEXT_INPUT:
        case WINDOW_MULTIPLAYER_PLAYERS:
        case WINDOW_MULTIPLAYER_CHAT:
            return 1;
        default:
            return 0;
    }
}

// The simulation and the orders of the players may touch the city while the local player looks at
// the map or at a window over it, and is not in the middle of dragging out a construction.
// Not during the screens between missions, videos and the like.
static int is_tick_safe(void)
{
    return (is_city_window() || is_window_over_city()) && !building_construction_in_progress();
}

static void save_local_view(local_view_state *view)
{
    city_view_get_camera(&view->camera_x, &view->camera_y);
    view->scale = city_view_get_scale();
    view->orientation = city_view_orientation();
    view->overlay = game_state_overlay();
    view->speed = setting_game_speed();
    view->paused = game_state_is_paused();
    view->construction_type = building_construction_type();
    building_rotation_get_state(&view->construction_rotation);
    view->selected_legion = (int) formation_get_selected();
}

static void restore_local_view(const local_view_state *view)
{
    city_view_set_scale(view->scale);
    if (view->orientation == city_view_orientation()) {
        city_view_set_camera(view->camera_x, view->camera_y);
    }
    game_state_set_overlay(view->overlay);
    setting_set_game_speed(view->speed);
    if (view->paused) {
        game_state_pause();
    }
    // The city may be another one than before, where the build menu does not offer this building
    if (view->construction_type != BUILDING_NONE && building_menu_is_enabled(view->construction_type)) {
        building_construction_set_type(view->construction_type, 0);
        if (building_construction_can_rotate() && !building_construction_type_can_cycle(view->construction_type)) {
            // The player had turned the building: loading the city must not turn it back.
            // Buildings that change into the next kind when turned start again from their first step.
            building_rotation_restore_state(&view->construction_rotation);
        }
    }
    // Loading a city forgets which legion was selected, while the screen for commanding it stays open
    if (view->selected_legion > 0 && view->selected_legion < formation_count() &&
        formation_get(view->selected_legion)->in_use && formation_get(view->selected_legion)->is_legion) {
        formation_set_selected(view->selected_legion);
    } else if (window_is(WINDOW_CITY_MILITARY)) {
        window_city_show();
    }
}

static int apply_snapshot(uint8_t *save, size_t size, uint32_t tick)
{
    local_view_state view;
    // A player who is looking at the city, or at a window over it, stays where they are
    int keep_view = data.have_state && (is_city_window() || is_window_over_city());
    if (building_construction_in_progress()) {
        // Only possible for a player who was building in a city of their own while waiting for the host:
        // the preview has to come out of that map before it is replaced
        building_construction_cancel();
    }
    if (keep_view) {
        save_local_view(&view);
    }
    if (game_file_load_saved_game_from_memory(save, size) != 1) {
        session_log("unable to load the city sent by the host");
        return 0;
    }
    if (keep_view) {
        restore_local_view(&view);
        window_invalidate();
    } else {
        sound_music_update(1);
        window_city_show();
    }
    widget_minimap_invalidate();
    data.sim_tick = tick;
    data.have_state = 1;
    data.generation_synced = game_file_load_generation();
    // If this city is one where the mission is over, its next tick says so again
    data.mission_over = 0;
    if (data.waiting_reason != WAITING_HOST_AWAY) {
        set_waiting_reason(WAITING_FOR_NOTHING);
    }
    return 1;
}

static void write_settings(byte_writer *writer)
{
    write_u16(writer, NUM_SYNCED_CONFIG_KEYS);
    for (int i = 0; i < NUM_SYNCED_CONFIG_KEYS; i++) {
        write_u16(writer, (uint32_t) SYNCED_CONFIG_KEYS[i]);
        write_u32(writer, (uint32_t) config_get(SYNCED_CONFIG_KEYS[i]));
    }
    write_u8(writer, (uint32_t) setting_difficulty());
    write_u8(writer, (uint32_t) setting_gods_enabled());
}

// Changes when the host changes an option that the simulation reads
static uint32_t settings_signature(void)
{
    uint32_t hash = 2166136261u;
    for (int i = 0; i < NUM_SYNCED_CONFIG_KEYS; i++) {
        hash = (hash ^ (uint32_t) config_get(SYNCED_CONFIG_KEYS[i])) * 16777619u;
    }
    hash = (hash ^ (uint32_t) setting_difficulty()) * 16777619u;
    hash = (hash ^ (uint32_t) setting_gods_enabled()) * 16777619u;
    return hash ? hash : 1;
}

static void read_and_apply_settings(byte_reader *reader)
{
    int count = (int) read_u16(reader);
    config_clear_overrides();
    for (int i = 0; i < count && !reader->failed; i++) {
        int key = (int) read_u16(reader);
        int value = (int) read_u32(reader);
        if (key >= 0 && key < CONFIG_MAX_ENTRIES) {
            config_set_override((config_key) key, value);
        }
    }
    int difficulty = (int) read_u8(reader);
    int gods_enabled = (int) read_u8(reader);
    if (!reader->failed) {
        setting_set_session_override(difficulty, gods_enabled);
    }
}

// --- host ---

static int host_num_peers(peer_state minimum_state)
{
    int count = 0;
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        if (data.host.peers[i].state >= minimum_state) {
            count++;
        }
    }
    return count;
}

static void host_drop_peer(int player, const char *reason)
{
    peer *p = &data.host.peers[player];
    if (p->state == PEER_FREE) {
        return;
    }
    session_log("player %d (%s) left: %s", player, p->name, reason);
    int had_seat = p->state == PEER_ACTIVE;
    if (p->state >= PEER_JOINING) {
        show_city_notice("%s has left the co-op game", p->name);
    }
    multiplayer_socket_close(p->connection);
    memset(p, 0, sizeof(peer));
    if (had_seat && data.have_state) {
        // Every computer notes at the same tick that this player no longer shares in the city's money
        multiplayer_call(MP_CALL_PLAYER_LEFT, 1, player);
    }
}

// Tells the other side why it cannot join. The connection stays open for a moment: closing it
// straight away can throw the reason away before the other side has read it.
static void host_reject(multiplayer_connection *connection, int reason)
{
    uint8_t payload = (uint8_t) reason;
    multiplayer_socket_send(connection, MSG_REJECT, &payload, 1);
    multiplayer_socket_update(connection);
    for (int i = 0; i < MAX_CLOSING_CONNECTIONS; i++) {
        if (!data.host.closing[i].connection) {
            data.host.closing[i].connection = connection;
            data.host.closing[i].close_at = time_get_millis() + REJECT_LINGER_MS;
            return;
        }
    }
    multiplayer_socket_close(connection);
}

static void host_close_refused_connections(time_millis now, int close_all)
{
    for (int i = 0; i < MAX_CLOSING_CONNECTIONS; i++) {
        multiplayer_connection *connection = data.host.closing[i].connection;
        if (!connection) {
            continue;
        }
        // Reading what the other side still sends lets the connection end cleanly
        uint8_t type;
        const uint8_t *payload;
        size_t size;
        int open = multiplayer_socket_update(connection);
        while (multiplayer_socket_receive(connection, &type, &payload, &size)) {
        }
        if (close_all || !open || now >= data.host.closing[i].close_at) {
            multiplayer_socket_close(connection);
            data.host.closing[i].connection = 0;
        }
    }
}

static void host_take_connection(multiplayer_connection *connection, time_millis now)
{
    int slot = 0;
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        if (data.host.peers[i].state == PEER_FREE) {
            slot = i;
            break;
        }
    }
    if (!slot) {
        // Every seat is taken. But this can be one of the players, who comes back on a new connection
        // while the host has not noticed yet that the old one is dead: a connection that died on the way
        // tells nobody. Who it is shows when it says hello, so it waits for that.
        for (int i = 0; i < MAX_WAITING_CONNECTIONS; i++) {
            if (!data.host.waiting[i].connection) {
                data.host.waiting[i].connection = connection;
                data.host.waiting[i].since = now;
                return;
            }
        }
        session_log("refused %s: the game is full", multiplayer_socket_remote_address(connection));
        host_reject(connection, REJECT_FULL);
        return;
    }
    peer *p = &data.host.peers[slot];
    memset(p, 0, sizeof(peer));
    p->state = PEER_CONNECTED;
    p->connection = connection;
    p->connected_at = now;
    session_log("connection from %s", multiplayer_socket_remote_address(connection));
}

// A host whose connection to the relay dropped goes back to its room, so that the room code stays good.
// The players who were in the room come back by themselves once the host is there again.
static void host_look_after_room(time_millis now)
{
    if (!data.host.room) {
        return;
    }
    if (multiplayer_relay_room_is_open(data.host.room)) {
        data.host.room_is_lost = 0;
        return;
    }
    if (!data.host.room_is_lost) {
        // The first try to get the room back follows at once
        data.host.room_is_lost = 1;
        data.host.room_next_try = now;
        session_log("lost the connection to the relay (%s), room %s waits",
            multiplayer_relay_room_end_reason(data.host.room), multiplayer_relay_room_code(data.host.room));
        return;
    }
    if (now < data.host.room_next_try) {
        return;
    }
    int back = multiplayer_relay_resume_room(data.host.room, ROOM_RETRY_TIMEOUT_MS);
    if (back == 2) {
        return; // the try runs beside the game: asked again in the next frame
    }
    if (back > 0) {
        data.host.room_is_lost = 0;
        session_log("back in room %s", multiplayer_relay_room_code(data.host.room));
    } else if (back < 0) {
        // The relay gave the room up: a new one, with a new code
        multiplayer_relay_room *room = multiplayer_relay_open_room(ROOM_RETRY_TIMEOUT_MS, 0, 0);
        if (room) {
            session_log("room %s is gone, the new room code is %s", multiplayer_relay_room_code(data.host.room),
                multiplayer_relay_room_code(room));
            multiplayer_relay_close_room(data.host.room);
            data.host.room = room;
            data.host.room_is_lost = 0;
        }
    }
    data.host.room_next_try = time_get_millis() + ROOM_RETRY_INTERVAL_MS;
}

static void host_accept_connections(time_millis now)
{
    multiplayer_connection *connection;
    while ((connection = multiplayer_socket_accept(data.host.listener)) != 0) {
        host_take_connection(connection, now);
    }
    host_look_after_room(now);
    while ((connection = multiplayer_relay_accept(data.host.room)) != 0) {
        host_take_connection(connection, now);
    }
}

static void host_send_command(peer *p, uint32_t exec_tick, const multiplayer_command *command)
{
    static byte_writer writer;
    write_u32(&writer, exec_tick);
    write_u8(&writer, (uint32_t) command->player);
    write_command(&writer, command);
    send_writer(p->connection, MSG_COMMAND, &writer);
}

static void host_send_tick(peer *p)
{
    static byte_writer writer;
    write_u32(&writer, data.authorized);
    write_u8(&writer, game_state_is_paused() ? 1 : 0);
    write_u16(&writer, (uint32_t) setting_game_speed());
    send_writer(p->connection, MSG_TICK, &writer);
}

// Gives a command its place in the shared timeline and tells everybody
static void host_log_command(const multiplayer_command *command)
{
    queue_push(data.authorized, command);
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        if (data.host.peers[i].state == PEER_ACTIVE) {
            host_send_command(&data.host.peers[i], data.authorized, command);
        }
    }
}

static void host_report_mismatch(int player, const checksum_report *report, const multiplayer_checksum *own)
{
    data.test.evidence_frozen = 1;
    char pieces[300];
    size_t length = 0;
    pieces[0] = 0;
    for (int i = 0; i < own->num_pieces && i < report->num_pieces; i++) {
        if (own->pieces[i].checksum != report->pieces[i] &&
            !multiplayer_checksum_is_local_piece(own->pieces[i].name)) {
            int written = snprintf(pieces + length, sizeof(pieces) - length, " %s", own->pieces[i].name);
            if (written < 0 || (size_t) written >= sizeof(pieces) - length) {
                break;
            }
            length += (size_t) written;
        }
    }
    session_log("player %d differs from the host at tick %u, re-syncing. Differing parts:%s",
        player, report->tick, pieces);
    data.host.resync_needed = 1;
}

static const multiplayer_checksum *host_history_get(uint32_t tick)
{
    int index = (int) ((tick / CHECKSUM_INTERVAL) % CHECKSUM_HISTORY);
    if (data.host.history_valid[index] && data.host.history_tick[index] == tick) {
        return &data.host.history[index];
    }
    return 0;
}

static void host_handle_checksum(int player, byte_reader *reader)
{
    peer *p = &data.host.peers[player];
    uint32_t epoch = read_u32(reader);
    checksum_report report;
    report.tick = read_u32(reader);
    report.combined = read_u32(reader);
    report.num_pieces = (int) read_u16(reader);
    if (reader->failed || report.num_pieces > MULTIPLAYER_CHECKSUM_MAX_PIECES) {
        return;
    }
    for (int i = 0; i < report.num_pieces; i++) {
        report.pieces[i] = read_u32(reader);
    }
    if (reader->failed || epoch != data.epoch || data.host.resync_needed) {
        return; // from before the last snapshot, or about to be replaced by one
    }
    const multiplayer_checksum *own = host_history_get(report.tick);
    if (own) {
        if (own->combined != report.combined) {
            host_report_mismatch(player, &report, own);
        }
    } else if (report.tick > data.sim_tick) {
        // The host has not got that far yet: keep the report until it has
        if (p->num_pending == MAX_PENDING_REPORTS) {
            memmove(&p->pending[0], &p->pending[1], sizeof(checksum_report) * (MAX_PENDING_REPORTS - 1));
            p->num_pending--;
        }
        p->pending[p->num_pending++] = report;
    }
}

static const char *build_version(void)
{
    static char version[VERSION_MAX];
    snprintf(version, sizeof(version), "%s", COOP_VERSION);
    return version;
}

// A player whose connection dropped joins again while the host may still think the old connection is
// alive. The old one makes way, so that the player gets the same seat and the same money back.
static int host_close_old_connection_of(const char *name, int except)
{
    int found = 0;
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *other = &data.host.peers[i];
        if (i != except && other->state >= PEER_JOINING && strcmp(other->name, name) == 0) {
            session_log("%s joined again: the old connection is closed", name);
            multiplayer_socket_close(other->connection);
            int had_seat = other->state == PEER_ACTIVE;
            memset(other, 0, sizeof(peer));
            if (had_seat && data.have_state) {
                multiplayer_call(MP_CALL_PLAYER_LEFT, 1, i);
            }
            found = 1;
        }
    }
    return found;
}

static void host_handle_hello(int player, byte_reader *reader, int came_back)
{
    peer *p = &data.host.peers[player];
    char version[VERSION_MAX];
    uint32_t magic = read_u32(reader);
    uint32_t protocol = read_u16(reader);
    read_text(reader, version, sizeof(version));
    read_text(reader, p->name, sizeof(p->name));
    make_plain_text(version);
    make_plain_text(p->name);
    if (!p->name[0]) {
        snprintf(p->name, sizeof(p->name), "Player");
    }
    if (reader->failed || magic != PROTOCOL_MAGIC) {
        session_log("refused %s: not a co-op player", multiplayer_socket_remote_address(p->connection));
        host_reject(p->connection, REJECT_BAD_HELLO);
        memset(p, 0, sizeof(peer));
        return;
    }
    if (protocol != PROTOCOL_VERSION || strcmp(version, build_version()) != 0) {
        session_log("refused %s: runs version %s, the host runs %s", p->name, version, build_version());
        host_reject(p->connection, REJECT_VERSION);
        memset(p, 0, sizeof(peer));
        return;
    }
    int rejoined = host_close_old_connection_of(p->name, player) || came_back;
    uint8_t payload = (uint8_t) player;
    multiplayer_socket_send(p->connection, MSG_WELCOME, &payload, 1);
    p->state = PEER_JOINING;
    data.host.resync_needed = 1;
    session_log("%s joined as player %d", p->name, player);
    show_city_notice(rejoined ? "%s is back in the co-op game" : "%s has joined the co-op game", p->name);
}

// Connections that came while every seat was taken. One that says hello with the name of a player in
// the game is that player coming back: the old connection makes way and the new one gets a seat.
// Anybody else is told that the game is full.
static void host_look_at_waiting_connections(time_millis now)
{
    for (int i = 0; i < MAX_WAITING_CONNECTIONS; i++) {
        multiplayer_connection *connection = data.host.waiting[i].connection;
        if (!connection) {
            continue;
        }
        int open = multiplayer_socket_update(connection);
        uint8_t type;
        const uint8_t *payload;
        size_t size;
        if (!multiplayer_socket_receive(connection, &type, &payload, &size)) {
            if (!open || now - data.host.waiting[i].since > HELLO_TIMEOUT_MS) {
                multiplayer_socket_close(connection);
                data.host.waiting[i].connection = 0;
            }
            continue;
        }
        data.host.waiting[i].connection = 0;
        if (type != MSG_HELLO) {
            host_reject(connection, REJECT_BAD_HELLO);
            continue;
        }
        byte_reader reader;
        reader_init(&reader, payload, size);
        char version[VERSION_MAX];
        char name[sizeof(((peer *) 0)->name)];
        read_u32(&reader);
        read_u16(&reader);
        read_text(&reader, version, sizeof(version));
        read_text(&reader, name, sizeof(name));
        make_plain_text(name);
        if (!name[0]) {
            snprintf(name, sizeof(name), "Player");
        }
        int came_back = !reader.failed && host_close_old_connection_of(name, 0);
        int slot = 0;
        for (int s = 1; s < MULTIPLAYER_MAX_PLAYERS; s++) {
            if (data.host.peers[s].state == PEER_FREE) {
                slot = s;
                break;
            }
        }
        if (!slot) {
            session_log("refused %s: the game is full", multiplayer_socket_remote_address(connection));
            host_reject(connection, REJECT_FULL);
            continue;
        }
        peer *p = &data.host.peers[slot];
        memset(p, 0, sizeof(peer));
        p->state = PEER_CONNECTED;
        p->connection = connection;
        p->connected_at = now;
        session_log("connection from %s", multiplayer_socket_remote_address(connection));
        reader_init(&reader, payload, size);
        host_handle_hello(slot, &reader, came_back);
    }
}

// --- chat lines and markers ---

static int talk_is_valid(int kind, int grid_offset)
{
    if (kind == MULTIPLAYER_FEED_CHAT) {
        return 1;
    }
    return kind == MULTIPLAYER_FEED_MARKER && grid_offset > 0 && map_grid_is_valid_offset(grid_offset);
}

static void talk_to_feed(int player, int kind, int grid_offset, char *text)
{
    make_plain_text(text);
    if (kind == MULTIPLAYER_FEED_MARKER) {
        multiplayer_feed_add(MULTIPLAYER_FEED_MARKER, player, grid_offset, translation_for(TR_MULTIPLAYER_FEED_MARKER));
    } else if (*text) {
        multiplayer_feed_add(MULTIPLAYER_FEED_CHAT, player, 0, string_from_ascii(text));
    }
}

static void host_pass_on_talk(int from_player, int kind, int grid_offset, const char *text)
{
    static byte_writer writer;
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *p = &data.host.peers[i];
        if (i == from_player || p->state < PEER_JOINING) {
            continue;
        }
        write_u8(&writer, (uint32_t) from_player);
        write_u8(&writer, (uint32_t) kind);
        write_u32(&writer, (uint32_t) grid_offset);
        write_text(&writer, text);
        send_writer(p->connection, MSG_TALK, &writer);
    }
}

static void say_or_mark(int kind, int grid_offset, const char *words)
{
    if (data.role == MULTIPLAYER_ROLE_NONE || !talk_is_valid(kind, grid_offset)) {
        return;
    }
    char text[MULTIPLAYER_FEED_TEXT_MAX];
    snprintf(text, sizeof(text), "%s", words ? words : "");
    talk_to_feed(data.local_player, kind, grid_offset, text);
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        host_pass_on_talk(0, kind, grid_offset, text);
    } else {
        static byte_writer writer;
        write_u8(&writer, (uint32_t) kind);
        write_u32(&writer, (uint32_t) grid_offset);
        write_text(&writer, text);
        send_writer(data.client.connection, MSG_TALK, &writer);
    }
}

void multiplayer_session_say(const uint8_t *text)
{
    say_or_mark(MULTIPLAYER_FEED_CHAT, 0, (const char *) text);
}

void multiplayer_session_mark_place(int grid_offset)
{
    say_or_mark(MULTIPLAYER_FEED_MARKER, grid_offset, "");
}

static void host_handle_messages(int player)
{
    peer *p = &data.host.peers[player];
    uint8_t type;
    const uint8_t *payload;
    size_t size;
    while (p->state != PEER_FREE && multiplayer_socket_receive(p->connection, &type, &payload, &size)) {
        byte_reader reader;
        reader_init(&reader, payload, size);
        if (p->state == PEER_CONNECTED) {
            if (type == MSG_HELLO) {
                host_handle_hello(player, &reader, 0);
            } else {
                host_reject(p->connection, REJECT_BAD_HELLO);
                memset(p, 0, sizeof(peer));
            }
            continue;
        }
        switch (type) {
            case MSG_COMMAND_REQUEST: {
                // An order only counts for the city it was given in. One that was sent before the player
                // received the city that is open now (another mission, another saved game) is dropped.
                uint32_t epoch = read_u32(&reader);
                multiplayer_command command;
                if (p->state == PEER_ACTIVE && data.host.city_active && epoch >= data.host.city_epoch &&
                    game_file_load_generation() == data.generation_synced && read_command(&reader, &command)) {
                    command.player = player;
                    if (multiplayer_command_is_acceptable_from_player(&command,
                        data.test.options.command_interval_frames > 0)) {
                        host_log_command(&command);
                    } else {
                        session_log("refused an order of type %d from player %d", command.type, player);
                    }
                }
                break;
            }
            case MSG_CHECKSUM:
                if (p->state == PEER_ACTIVE) {
                    host_handle_checksum(player, &reader);
                }
                break;
            case MSG_MISSION_OVER: {
                uint32_t epoch = read_u32(&reader);
                uint32_t tick = read_u32(&reader);
                if (!reader.failed && p->state == PEER_ACTIVE && epoch == data.epoch) {
                    p->mission_over_reported = 1;
                    p->mission_over_tick = tick;
                }
                break;
            }
            case MSG_TALK: {
                int kind = (int) read_u8(&reader);
                int grid_offset = (int) read_u32(&reader);
                char text[MULTIPLAYER_FEED_TEXT_MAX];
                read_text(&reader, text, sizeof(text));
                time_millis now = time_get_millis();
                if (now - p->talk_window_at > TALK_WINDOW_MS) {
                    p->talk_window_at = now;
                    p->talk_in_window = 0;
                }
                if (reader.failed || p->state < PEER_JOINING || !talk_is_valid(kind, grid_offset) ||
                    ++p->talk_in_window > TALK_MAX_IN_WINDOW) {
                    break;
                }
                talk_to_feed(player, kind, grid_offset, text);
                host_pass_on_talk(player, kind, grid_offset, text);
                break;
            }
            case MSG_CONTROL: {
                // Pause and speed are the host's to keep, and anybody's to change
                int kind = (int) read_u8(&reader);
                int value = (int) read_u16(&reader);
                if (reader.failed || p->state != PEER_ACTIVE || !data.have_state) {
                    break;
                }
                session_log("player %d asks for %s %d", player, kind == CONTROL_PAUSE ? "pause" : "speed", value);
                if (kind == CONTROL_PAUSE) {
                    if (value && !game_state_is_paused()) {
                        game_state_pause();
                        show_city_notice("%s paused the game", p->name);
                    } else if (!value && game_state_is_paused()) {
                        game_state_unpause();
                        show_city_notice("%s continued the game", p->name);
                    }
                    window_invalidate();
                } else if (kind == CONTROL_SPEED && value >= 10 && value <= 1000) {
                    if (value != setting_game_speed()) {
                        setting_set_game_speed(value);
                        show_city_notice("%s set the game speed to %d%%", p->name, value);
                        window_invalidate();
                    }
                }
                break;
            }
            default:
                break;
        }
    }
}

// Everybody, the host included, reloads the host's city as it is right now.
// The host reloads as well because loading rebuilds data that is not stored in a saved game,
// and only a city that went through the same load is guaranteed to be identical.
// Gives every player the seat that goes with their name in the city that is open, and notes in that
// city who is at the table. A seat holds a player's money, so somebody who comes back gets it back.
static void host_seat_players(int is_new_city)
{
    peer seated[MULTIPLAYER_MAX_PLAYERS];
    int taken[MULTIPLAYER_MAX_PLAYERS] = { 1, 0, 0, 0 };
    int placed[MULTIPLAYER_MAX_PLAYERS] = { 1, 0, 0, 0 };
    memset(seated, 0, sizeof(seated));
    // Players who are in this city already stay where they are
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        if (data.host.peers[i].state == PEER_ACTIVE && !is_new_city) {
            seated[i] = data.host.peers[i];
            taken[i] = 1;
            placed[i] = 1;
        }
    }
    // Players who are about to get it
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *p = &data.host.peers[i];
        if (placed[i] || p->state < PEER_JOINING) {
            continue;
        }
        int seat = multiplayer_players_host_choose_seat(p->name, taken);
        if (!seat) {
            continue; // cannot happen: there are as many seats as connections
        }
        seated[seat] = *p;
        taken[seat] = 1;
        placed[i] = 1;
        if (seat != i) {
            uint8_t payload = (uint8_t) seat;
            multiplayer_socket_send(p->connection, MSG_WELCOME, &payload, 1);
            session_log("%s moves from place %d to place %d", p->name, i, seat);
        }
    }
    // Connections that have not said who they are yet take what is left
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        if (placed[i] || data.host.peers[i].state == PEER_FREE) {
            continue;
        }
        for (int seat = 1; seat < MULTIPLAYER_MAX_PLAYERS; seat++) {
            if (!taken[seat]) {
                seated[seat] = data.host.peers[i];
                taken[seat] = 1;
                break;
            }
        }
    }
    const char *names[MULTIPLAYER_MAX_PLAYERS];
    names[0] = data.player_name;
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        data.host.peers[i] = seated[i];
        names[i] = seated[i].state >= PEER_JOINING ? data.host.peers[i].name : 0;
    }
    multiplayer_players_host_set_seats(names);
}

static void host_resync(time_millis now)
{
    data.host.last_resync = now;
    host_seat_players(game_file_load_generation() != data.generation_synced);
    if (game_file_load_generation() != data.generation_synced) {
        // The host opened another city: commands for the old one no longer apply,
        // and neither does the time that went by while the host was on its way here
        queue_clear();
        data.authorized = data.sim_tick;
        data.mission_over = 0;
        data.host.city_epoch = data.epoch + 1;
        data.host.last_schedule = now;
    }
    data.generation_synced = game_file_load_generation();
    data.host.settings_sent = settings_signature();
    if (!host_num_peers(PEER_JOINING)) {
        data.host.resync_needed = 0;
        return;
    }
    multiplayer_checksum_prepare_state();
    uint8_t *save = 0;
    size_t save_size = 0;
    if (!game_file_io_write_saved_game_to_memory(&save, &save_size)) {
        // Still needed: tried again after the usual pause between two snapshots
        session_log("unable to take a snapshot of the city");
        return;
    }
    data.host.resync_needed = 0;
    data.epoch++;
    data.num_resyncs++;
    int32_t extra[MULTIPLAYER_EXTRA_STATE_VALUES];
    multiplayer_extra_state_capture(extra);

    // The host read the briefing before starting this mission; the players who get its city now
    // are shown the briefing too. Not for a city the host opened later in another way.
    int with_briefing = data.briefing_due && data.briefing_generation == game_file_load_generation();
    data.briefing_due = 0;

    static byte_writer writer;
    write_u32(&writer, data.epoch);
    write_u32(&writer, data.sim_tick);
    write_u16(&writer, with_briefing ? 1 : 0);
    write_settings(&writer);
    for (int i = 0; i < MULTIPLAYER_EXTRA_STATE_VALUES; i++) {
        write_u32(&writer, (uint32_t) extra[i]);
    }
    write_bytes(&writer, save, save_size);
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *p = &data.host.peers[i];
        if (p->state < PEER_JOINING) {
            continue;
        }
        if (!multiplayer_socket_send(p->connection, MSG_SNAPSHOT, writer.data, writer.size)) {
            // Without the city this player cannot follow anything that comes after it
            host_drop_peer(i, "the city could not be sent");
            continue;
        }
        for (int c = 0; c < data.queue.count; c++) {
            host_send_command(p, data.queue.items[c].exec_tick, &data.queue.items[c].command);
        }
        host_send_tick(p);
        p->state = PEER_ACTIVE;
        p->num_pending = 0;
        p->mission_over_reported = 0;
    }
    writer.size = 0;
    memset(data.host.history_valid, 0, sizeof(data.host.history_valid));

    session_log("snapshot %u sent at tick %u (%d KB)", data.epoch, data.sim_tick, (int) (save_size / 1024));
    if (!apply_snapshot(save, save_size, data.sim_tick)) {
        session_log("the host could not reload its own snapshot");
    } else {
        multiplayer_extra_state_apply(extra);
    }
    free(save);
    data.host.last_schedule = now;
}

static void host_schedule_ticks(time_millis now)
{
    int millis_per_tick = game_speed_get_millis_per_tick();
    if (!data.have_state || game_state_is_paused() || millis_per_tick <= 0 || data.mission_over ||
        game_file_load_generation() != data.generation_synced) {
        data.host.last_schedule = now;
        return;
    }
    time_millis elapsed = now - data.host.last_schedule;
    int ticks = (int) (elapsed / (time_millis) millis_per_tick);
    if (ticks > MAX_SCHEDULED_TICKS_PER_FRAME) {
        ticks = MAX_SCHEDULED_TICKS_PER_FRAME;
        data.host.last_schedule = now;
    } else {
        data.host.last_schedule += (time_millis) (ticks * millis_per_tick);
    }
    data.authorized += (uint32_t) ticks;
}

static void host_broadcast_tick(time_millis now)
{
    int paused = game_state_is_paused() ? 1 : 0;
    int speed = setting_game_speed();
    if (data.authorized == data.host.last_authorized_sent && paused == data.host.last_paused_sent &&
        speed == data.host.last_speed_sent && now - data.host.last_tick_message < TICK_HEARTBEAT_MS) {
        return;
    }
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        if (data.host.peers[i].state == PEER_ACTIVE) {
            host_send_tick(&data.host.peers[i]);
        }
    }
    data.host.last_authorized_sent = data.authorized;
    data.host.last_paused_sent = paused;
    data.host.last_speed_sent = speed;
    data.host.last_tick_message = now;
}

static void host_flush(void)
{
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *p = &data.host.peers[i];
        if (p->state != PEER_FREE && !multiplayer_socket_update(p->connection)) {
            host_drop_peer(i, "connection closed");
        }
    }
}

// A player's city says the mission is over. If the host's city got to that tick without saying the
// same, the two differ, and that player would wait for a choice the host is never asked to make:
// everybody gets the host's city again. While the host's own mission is over nothing is needed,
// whatever the host chooses then ends in a city for everybody.
static void host_check_mission_over_reports(void)
{
    if (data.mission_over || !data.have_state) {
        return;
    }
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *p = &data.host.peers[i];
        if (p->state == PEER_ACTIVE && p->mission_over_reported && data.sim_tick >= p->mission_over_tick) {
            session_log("player %d's mission ended at tick %u and the host's did not, re-syncing",
                i, p->mission_over_tick);
            p->mission_over_reported = 0;
            data.host.resync_needed = 1;
        }
    }
}

// Tells the other side once that the mission is over on this computer
static void announce_mission_over(void)
{
    if (!data.mission_over) {
        data.mission_over_announced = 0;
        return;
    }
    if (data.mission_over_announced || !data.have_state) {
        return;
    }
    data.mission_over_announced = 1;
    static byte_writer writer;
    write_u32(&writer, data.epoch);
    write_u32(&writer, data.sim_tick);
    write_u8(&writer, (uint8_t) (data.mission_won ? 1 : 0));
    if (data.role == MULTIPLAYER_ROLE_CLIENT) {
        send_writer(data.client.connection, MSG_MISSION_OVER, &writer);
        return;
    }
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        if (data.host.peers[i].state == PEER_ACTIVE) {
            multiplayer_socket_send(data.host.peers[i].connection, MSG_MISSION_OVER, writer.data, writer.size);
        }
    }
    writer.size = 0;
}

static void host_update(time_millis now)
{
    host_accept_connections(now);
    host_look_at_waiting_connections(now);
    host_close_refused_connections(now, 0);
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *p = &data.host.peers[i];
        if (p->state == PEER_FREE) {
            continue;
        }
        if (!multiplayer_socket_update(p->connection)) {
            host_drop_peer(i, "connection closed");
            continue;
        }
        host_handle_messages(i);
        if (p->state == PEER_CONNECTED && now - p->connected_at > HELLO_TIMEOUT_MS) {
            host_drop_peer(i, "did not introduce itself");
        }
    }

    if (is_city_window()) {
        data.host.city_active = 1;
    }
    data.have_state = data.host.city_active;
    if (data.host.city_active && game_file_load_generation() != data.generation_synced) {
        data.host.resync_needed = 1;
    }
    if (data.host.city_active && host_num_peers(PEER_ACTIVE) && settings_signature() != data.host.settings_sent) {
        // The host changed an option of the game: the others get it together with the city
        data.host.resync_needed = 1;
    }
    host_check_mission_over_reports();
    if (data.host.resync_needed && data.host.city_active && is_tick_safe() &&
        (now - data.host.last_resync >= MIN_RESYNC_INTERVAL_MS || !data.host.last_resync)) {
        host_resync(now);
    }
    host_schedule_ticks(now);
    host_broadcast_tick(now);
}

static void host_store_checksum(const multiplayer_checksum *checksum)
{
    int index = (int) ((data.sim_tick / CHECKSUM_INTERVAL) % CHECKSUM_HISTORY);
    data.host.history[index] = *checksum;
    data.host.history_tick[index] = data.sim_tick;
    data.host.history_valid[index] = 1;

    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        peer *p = &data.host.peers[i];
        if (p->state != PEER_ACTIVE) {
            continue;
        }
        int kept = 0;
        for (int r = 0; r < p->num_pending; r++) {
            if (p->pending[r].tick == data.sim_tick) {
                if (p->pending[r].combined != checksum->combined && !data.host.resync_needed) {
                    host_report_mismatch(i, &p->pending[r], checksum);
                }
            } else if (p->pending[r].tick > data.sim_tick) {
                if (kept != r) {
                    p->pending[kept] = p->pending[r];
                }
                kept++;
            }
        }
        p->num_pending = kept;
    }
}

// --- client ---

// tell_player: the player did not choose to leave and has to know that they are on their own now
static void client_leave(const char *reason, int tell_player)
{
    int had_city = data.have_state;
    session_log("left the co-op game: %s", reason);
    if (had_city && data.mission_over && data.mission_won &&
        game_file_load_generation() == data.generation_synced) {
        city_victory_show_dialog_again();
    }
    multiplayer_session_stop();
    if (tell_player) {
        char detail[160];
        snprintf(detail, sizeof(detail), "Reason: %s.", reason);
        show_notice_dialog(had_city ? TR_MULTIPLAYER_NOTICE_LEFT_GAME : TR_MULTIPLAYER_NOTICE_NOT_JOINED, detail);
    }
}

static void client_send_checksum(const multiplayer_checksum *checksum)
{
    static byte_writer writer;
    write_u32(&writer, data.epoch);
    write_u32(&writer, data.sim_tick);
    write_u32(&writer, checksum->combined);
    write_u16(&writer, (uint32_t) checksum->num_pieces);
    for (int i = 0; i < checksum->num_pieces; i++) {
        write_u32(&writer, checksum->pieces[i].checksum);
    }
    send_writer(data.client.connection, MSG_CHECKSUM, &writer);
}

static void client_handle_snapshot(byte_reader *reader)
{
    uint32_t epoch = read_u32(reader);
    uint32_t tick = read_u32(reader);
    int briefing = read_u16(reader) ? 1 : 0;
    if (data.epoch > 0 && time_get_millis() - data.started_at > 15000) {
        // Test: a snapshot this late is not someone joining, it means the cities differed
        data.test.evidence_frozen = 1;
    }
    read_and_apply_settings(reader);
    for (int i = 0; i < MULTIPLAYER_EXTRA_STATE_VALUES; i++) {
        data.pending_snapshot.extra[i] = (int32_t) read_u32(reader);
    }
    if (reader->failed) {
        client_leave("the host sent a damaged city", 1);
        return;
    }
    // Whatever this computer was waiting for, here it is
    set_waiting_reason(WAITING_FOR_NOTHING);
    size_t save_size = reader->size - reader->position;
    uint8_t *save = malloc(save_size ? save_size : 1);
    if (!save) {
        client_leave("out of memory", 1);
        return;
    }
    memcpy(save, reader->data + reader->position, save_size);
    free(data.pending_snapshot.data);
    data.pending_snapshot.data = save;
    data.pending_snapshot.size = save_size;
    data.pending_snapshot.tick = tick;
    data.pending_snapshot.epoch = epoch;
    data.pending_snapshot.briefing = briefing;
    // Everything received so far belonged to the city that is about to be replaced
    queue_clear();
    data.authorized = tick;
}

static void client_handle_messages(void)
{
    uint8_t type;
    const uint8_t *payload;
    size_t size;
    while (data.role == MULTIPLAYER_ROLE_CLIENT &&
        multiplayer_socket_receive(data.client.connection, &type, &payload, &size)) {
        byte_reader reader;
        reader_init(&reader, payload, size);
        data.client.last_message_at = time_get_millis();
        switch (type) {
            case MSG_WELCOME:
                data.local_player = (int) read_u8(&reader);
                data.client.welcomed = 1;
                session_log("joined as player %d", data.local_player);
                break;
            case MSG_REJECT: {
                int reason = (int) read_u8(&reader);
                client_leave(reason == REJECT_FULL ? "the game is full" :
                    reason == REJECT_VERSION ? "the host runs a different version of the game" :
                    "the host refused the connection", 1);
                return;
            }
            case MSG_HOST_AWAY:
                if (data.have_state || data.pending_snapshot.data) {
                    set_waiting_reason(WAITING_HOST_AWAY);
                }
                break;
            case MSG_MISSION_OVER: {
                // The host's city says the mission is over. If this one does not, it differs from the
                // host's and simply runs out of ticks: the player is told why it stands still.
                read_u32(&reader);
                uint32_t tick = read_u32(&reader);
                int won = (int) read_u8(&reader);
                if (!reader.failed && data.have_state && !data.mission_over &&
                    data.waiting_reason == WAITING_FOR_NOTHING) {
                    session_log("the host's mission was %s at tick %u", won ? "won" : "lost", tick);
                    set_waiting_reason(won ? WAITING_MISSION_WON : WAITING_MISSION_LOST);
                }
                break;
            }
            case MSG_SNAPSHOT:
                client_handle_snapshot(&reader);
                break;
            case MSG_TALK: {
                int player = (int) read_u8(&reader);
                int kind = (int) read_u8(&reader);
                int grid_offset = (int) read_u32(&reader);
                char text[MULTIPLAYER_FEED_TEXT_MAX];
                read_text(&reader, text, sizeof(text));
                if (!reader.failed && player >= 0 && player < MULTIPLAYER_MAX_PLAYERS &&
                    talk_is_valid(kind, grid_offset)) {
                    talk_to_feed(player, kind, grid_offset, text);
                }
                break;
            }
            case MSG_COMMAND: {
                uint32_t exec_tick = read_u32(&reader);
                int player = (int) read_u8(&reader);
                multiplayer_command command;
                if (read_command(&reader, &command)) {
                    command.player = player;
                    queue_push(exec_tick, &command);
                }
                break;
            }
            case MSG_TICK: {
                uint32_t authorized = read_u32(&reader);
                int paused = (int) read_u8(&reader);
                int speed = (int) read_u16(&reader);
                if (reader.failed) {
                    break;
                }
                if (authorized > data.authorized) {
                    data.authorized = authorized;
                }
                // Show the host's pause and speed, which are the ones that count. Right after the player
                // here changed them, what arrives is still from before the host heard of it.
                if (data.have_state && !(data.client.control_sent_at &&
                    time_get_millis() - data.client.control_sent_at < CONTROL_SETTLE_MS)) {
                    if (paused && !game_state_is_paused()) {
                        game_state_pause();
                        window_invalidate();
                    } else if (!paused && game_state_is_paused()) {
                        game_state_unpause();
                        window_invalidate();
                    }
                    if (speed != setting_game_speed()) {
                        setting_set_game_speed(speed);
                        window_invalidate();
                    }
                    data.client.host_paused = paused;
                    data.client.host_speed = speed;
                    data.client.control_valid = 1;
                    data.client.control_sent_at = 0;
                }
                break;
            }
            default:
                break;
        }
    }
}

// Pause and speed belong to the whole group. When the player at this computer changes them,
// the host is asked to do the same, and everybody follows the host.
static void client_send_control_changes(time_millis now)
{
    if (!data.have_state || !data.client.control_valid) {
        return;
    }
    static byte_writer writer;
    int paused = game_state_is_paused() ? 1 : 0;
    int speed = setting_game_speed();
    if (paused != data.client.host_paused) {
        write_u8(&writer, CONTROL_PAUSE);
        write_u16(&writer, (uint32_t) paused);
        send_writer(data.client.connection, MSG_CONTROL, &writer);
        data.client.host_paused = paused;
        data.client.control_sent_at = now ? now : 1;
    }
    if (speed != data.client.host_speed) {
        write_u8(&writer, CONTROL_SPEED);
        write_u16(&writer, (uint32_t) speed);
        send_writer(data.client.connection, MSG_CONTROL, &writer);
        data.client.host_speed = speed;
        data.client.control_sent_at = now ? now : 1;
    }
}

static multiplayer_relay_error last_join_error;

// For the tests: how long the game stood still between two frames while the city was open. Getting a
// connection back must not hold the game up.
static struct {
    time_millis last_frame;
    int longest_ms;
    int over_a_second;
} frame_gaps;

static void note_frame_gap(time_millis now)
{
    if (data.have_state && frame_gaps.last_frame) {
        int gap = (int) (now - frame_gaps.last_frame);
        if (gap > frame_gaps.longest_ms) {
            frame_gaps.longest_ms = gap;
        }
        if (gap > 1000) {
            frame_gaps.over_a_second++;
        }
    }
    frame_gaps.last_frame = data.have_state ? now : 0;
}

// Reaches the host: at its address, or through the relay when the address holds a room code
static multiplayer_connection *connect_to_host(const char *address, int port, int timeout_ms)
{
    last_join_error = MULTIPLAYER_RELAY_OK;
    size_t prefix = strlen(ROOM_ADDRESS_PREFIX);
    if (strncmp(address, ROOM_ADDRESS_PREFIX, prefix) == 0) {
        return multiplayer_relay_join(address + prefix,
            timeout_ms < 2000 ? RELAY_CONNECT_TIMEOUT_MS / 2 : RELAY_CONNECT_TIMEOUT_MS, &last_join_error);
    }
    return multiplayer_socket_connect(address, port, timeout_ms);
}

static void client_send_hello(void)
{
    static byte_writer writer;
    write_u32(&writer, PROTOCOL_MAGIC);
    write_u16(&writer, PROTOCOL_VERSION);
    write_text(&writer, build_version());
    write_text(&writer, data.player_name);
    send_writer(data.client.connection, MSG_HELLO, &writer);
}

// The connection dropped in the middle of a game. The city stays on screen, standing still, while this
// computer keeps trying to reach the host again. Getting back in works like joining: the host sends its city.
static void client_start_rejoining(time_millis now)
{
    session_log("the connection to the host was lost: trying to rejoin");
    multiplayer_socket_close(data.client.connection);
    data.client.connection = 0;
    data.client.welcomed = 0;
    data.client.control_valid = 0;
    data.client.rejoining = 1;
    data.client.rejoin_since = now;
    data.client.rejoin_next_try = now + REJOIN_FIRST_TRY_MS;
    queue_clear();
    set_waiting_reason(WAITING_TO_REJOIN);
}

static void client_try_to_rejoin(time_millis now)
{
    if (now - data.client.rejoin_since > REJOIN_GIVE_UP_MS) {
        client_leave("the connection to the host was lost", 1);
        return;
    }
    show_waiting_notice(now);
    if (now < data.client.rejoin_next_try) {
        return;
    }
    multiplayer_connection *connection = 0;
    size_t prefix = strlen(ROOM_ADDRESS_PREFIX);
    if (strncmp(data.client.address, ROOM_ADDRESS_PREFIX, prefix) == 0) {
        // Through the relay a try can take seconds when the line does not answer: it runs beside the
        // game, so that the window stays alive meanwhile
        if (!multiplayer_relay_join_beside_game(data.client.address + prefix, RELAY_CONNECT_TIMEOUT_MS / 2,
            &connection, &last_join_error)) {
            return;
        }
    } else {
        connection = connect_to_host(data.client.address, data.client.port, REJOIN_CONNECT_TIMEOUT_MS);
    }
    if (!connection) {
        data.client.rejoin_next_try = time_get_millis() + REJOIN_TRY_INTERVAL_MS;
        return;
    }
    data.client.connection = connection;
    data.client.rejoining = 0;
    data.client.last_message_at = time_get_millis();
    client_send_hello();
    session_log("reached the host again, waiting for its city");
    // The line about rejoining stays until the host's city has arrived
}

void multiplayer_session_stop_rejoining(void)
{
    if (data.role == MULTIPLAYER_ROLE_CLIENT && data.client.rejoining) {
        client_leave("the connection to the host was lost", 0);
    }
}

int multiplayer_session_is_rejoining(void)
{
    return data.role == MULTIPLAYER_ROLE_CLIENT && data.client.rejoining;
}

static void client_update(time_millis now)
{
    if (data.client.rejoining) {
        client_try_to_rejoin(now);
        return;
    }
    // First what the player at this computer did since the last frame, then what the host says:
    // the other way round the host's pause and speed would wipe out the player's change
    client_send_control_changes(now);
    // What arrived is read before a closed connection is acted on: the last thing the host
    // sends before it closes is the reason, such as "the game is full"
    int open = multiplayer_socket_update(data.client.connection);
    client_handle_messages();
    if (data.role != MULTIPLAYER_ROLE_CLIENT) {
        return;
    }
    if (open && data.client.welcomed && data.have_state && data.client.last_message_at &&
        now - data.client.last_message_at > HOST_GONE_MS) {
        // A cable that was pulled or a Wi-Fi that went away leaves the connection looking open.
        // Only in the city, where the host speaks all the time: a host that is still choosing a city in
        // the menu says nothing for as long as that takes, and the players who wait for it stay.
        open = 0;
    }
    if (open && data.test.options.drop_after_seconds > 0 && !data.test.drop_done && data.have_state &&
        now - data.started_at > (time_millis) data.test.options.drop_after_seconds * 1000) {
        // Test: this player's connection breaks now
        data.test.drop_done = 1;
        log_info("Multiplayer:", "TEST: dropping the connection to the host", 0);
        open = 0;
    }
    if (!open) {
        // A player in the city comes back by itself. So does a player who joined with a room code and is
        // still waiting for the city: the relay sends everybody out when the host has to reconnect, and
        // the room is there again a moment later. (A host that refuses a player says so first.)
        int by_room_code = strncmp(data.client.address, ROOM_ADDRESS_PREFIX, strlen(ROOM_ADDRESS_PREFIX)) == 0;
        if ((data.client.welcomed && data.have_state) || by_room_code) {
            client_start_rejoining(now);
        } else {
            client_leave("the connection to the host was lost", 1);
        }
        return;
    }
    if (data.have_state && !data.pending_snapshot.data &&
        game_file_load_generation() != data.generation_synced) {
        client_leave("another city was opened on this computer", 1);
        return;
    }
    if (data.pending_snapshot.data && (!data.have_state || is_tick_safe())) {
        uint8_t *save = data.pending_snapshot.data;
        data.pending_snapshot.data = 0;
        data.epoch = data.pending_snapshot.epoch;
        int loaded = apply_snapshot(save, data.pending_snapshot.size, data.pending_snapshot.tick);
        free(save);
        if (!loaded) {
            client_leave("the city sent by the host could not be opened", 1);
            return;
        }
        multiplayer_extra_state_apply(data.pending_snapshot.extra);
        session_log("snapshot %u loaded at tick %u", data.epoch, data.sim_tick);
        if (data.pending_snapshot.briefing) {
            // The host read the briefing of this mission before starting it. The other players get it
            // now, over the city that has just started. Nothing waits for them: no tick runs on this
            // computer while the briefing is open, and it catches up once the player goes to the city.
            data.pending_snapshot.briefing = 0;
            if (window_mission_briefing_show_to_joined_player()) {
                session_log("the briefing of the mission is shown");
            }
        }
    }
    if (data.have_state && data.client.last_message_at && now - data.client.last_message_at > HOST_SILENT_MS &&
        is_city_window() && (!data.waiting_notice_at || now - data.waiting_notice_at >= WAITING_NOTICE_INTERVAL_MS)) {
        // The host sends a sign of life four times a second
        data.waiting_notice_at = now ? now : 1;
        show_city_notice("No word from the host for a while. Waiting for the connection...");
    }
    show_waiting_notice(now);
}

// --- shared: running the simulation ---

// Test helper: free land for a building of this size beside a road of the city's own road network
static int test_find_building_spot_of(int width, int height, int beside_road, int *x_out, int *y_out);

static int test_find_building_spot(int size, int *x_out, int *y_out)
{
    return test_find_building_spot_of(size, size, 1, x_out, y_out);
}

static int test_find_building_spot_of(int width, int height, int beside_road, int *x_out, int *y_out)
{
    int size = width > height ? width : height;
    int network = 0;
    for (building *w = building_first_of_type(BUILDING_WAREHOUSE); w && !network; w = w->next_of_type) {
        if (w->state == BUILDING_STATE_IN_USE) {
            network = w->road_network_id;
        }
    }
    for (int y = 2; y < map_grid_height() - size - 2; y++) {
        for (int x = 2; x < map_grid_width() - size - 2; x++) {
            int is_free = 1;
            for (int dy = 0; dy < height && is_free; dy++) {
                for (int dx = 0; dx < width && is_free; dx++) {
                    int offset = map_grid_offset(x + dx, y + dy);
                    if (map_terrain_is(offset, TERRAIN_NOT_CLEAR) || map_terrain_is(offset, TERRAIN_AQUEDUCT) ||
                        map_building_at(offset)) {
                        is_free = 0;
                    }
                }
            }
            map_point road;
            if (!is_free || (beside_road && (!map_has_road_access(x, y, size, &road) ||
                (network && map_road_network_get(map_grid_offset(road.x, road.y)) != network)))) {
                continue;
            }
            *x_out = x;
            *y_out = y;
            return 1;
        }
    }
    return 0;
}

// Test helper: the barracks of the map, whose they are and whether they work
static void log_barracks(void)
{
    int count = 0;
    for (building *b = building_first_of_type(BUILDING_BARRACKS); b; b = b->next_of_type) {
        if (b->state != BUILDING_STATE_IN_USE && b->state != BUILDING_STATE_CREATED &&
            b->state != BUILDING_STATE_MOTHBALLED) {
            continue;
        }
        count++;
        session_log("TEST: barracks %d at %d,%d of player %d: %d workers, %d weapons, road network %d", (int) b->id, b->x,
            b->y, multiplayer_players_owner_of(b), b->num_workers, b->resources[RESOURCE_WEAPONS], b->road_network_id);
    }
    int soldiers = 0, places = 0, legions = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (m->in_use && m->is_legion) {
            legions++;
            soldiers += m->num_figures;
            places += m->max_figures;
        }
    }
    // What the barracks have to train for and with: legionaries take one weapon each, the others none
    int legionaries = 0, legionary_places = 0;
    for (int i = 1; i < formation_count(); i++) {
        const formation *m = formation_get(i);
        if (m->in_use && m->is_legion && m->figure_type == FIGURE_FORT_LEGIONARY) {
            legionaries += m->num_figures;
            legionary_places += m->max_figures;
        }
    }
    session_log("TEST: army: legionaries %d of %d, other soldiers %d of %d. Weapons in warehouses %d, weapons workshops %d "
        "(at work %d), iron mines %d, armouries %d, academies %d, mess halls %d", legionaries, legionary_places,
        soldiers - legionaries, places - legionary_places, city_resource_count_warehouses_amount(RESOURCE_WEAPONS),
        building_count_total(BUILDING_WEAPONS_WORKSHOP), building_count_active(BUILDING_WEAPONS_WORKSHOP),
        building_count_total(BUILDING_IRON_MINE), building_count_total(BUILDING_ARMOURY),
        building_count_total(BUILDING_MILITARY_ACADEMY), building_count_total(BUILDING_MESS_HALL));
    session_log("TEST: barracks on the map: %d, allowed %d. %d legions with %d of %d soldiers at tick %u. This player's "
        "orders for a barracks: %d", count, multiplayer_players_barracks_allowed(), legions, soldiers, places,
        data.sim_tick, data.test.barracks_orders);
}

// Test helper: which fountains give no water and why, and which houses stand beside one of those
static void log_water_supply(const char *when)
{
    int radius = map_water_supply_fountain_radius();
    int fountains = 0, giving = 0, no_workers = 0, no_pipes = 0, lines = 0;
    for (building *b = building_first_of_type(BUILDING_FOUNTAIN); b; b = b->next_of_type) {
        if (b->state != BUILDING_STATE_IN_USE) {
            continue;
        }
        fountains++;
        int piped = map_terrain_is(b->grid_offset, TERRAIN_RESERVOIR_RANGE) ? 1 : 0;
        if (b->has_water_access) {
            giving++;
        } else if (!piped) {
            no_pipes++;
        } else {
            no_workers++;
        }
        if (!b->has_water_access && lines < 12) {
            lines++;
            session_log("TEST: water %s: fountain %d at %d,%d of player %d gives no water: %d workers, pipes %d",
                when, (int) b->id, b->x, b->y, multiplayer_players_owner_of(b), b->num_workers, piped);
        }
    }
    for (building *r = building_first_of_type(BUILDING_RESERVOIR); r; r = r->next_of_type) {
        session_log("TEST: water %s: reservoir %d at %d,%d of player %d: state %d, has water %d", when, (int) r->id,
            r->x, r->y, multiplayer_players_owner_of(r), (int) r->state, r->has_water_access);
        if (r->state != BUILDING_STATE_IN_USE || (r->has_water_access && data.test.options.map_shot != 4)) {
            continue;
        }
        // The land around a reservoir without water, one line of the log per row of the map:
        // R reservoir, A aqueduct with water, a aqueduct without, + road, # other building, ~ water, . nothing
        for (int y = r->y - 14; y <= r->y + 6; y++) {
            char row[40];
            int n = 0;
            for (int x = r->x - 10; x <= r->x + 12 && n < 39; x++) {
                int offset = map_grid_offset(x, y);
                char c = '.';
                if (!map_grid_is_inside(x, y, 1)) {
                    c = ' ';
                } else if (map_terrain_is(offset, TERRAIN_AQUEDUCT)) {
                    c = map_aqueduct_has_water_access_at(offset) ? 'A' : 'a';
                    if (map_terrain_is(offset, TERRAIN_ROAD)) {
                        c = map_aqueduct_has_water_access_at(offset) ? 'X' : 'x';
                    }
                } else if (map_building_at(offset)) {
                    c = building_get(map_building_at(offset))->type == BUILDING_RESERVOIR ? 'R' : '#';
                } else if (map_terrain_is(offset, TERRAIN_ROAD)) {
                    c = '+';
                } else if (map_terrain_is(offset, TERRAIN_WATER)) {
                    c = '~';
                } else if (map_terrain_is(offset, TERRAIN_NOT_CLEAR)) {
                    c = ',';
                }
                row[n++] = c;
            }
            row[n] = 0;
            session_log("TEST: water map y=%3d x=%d..: %s", y, r->x - 10, row);
        }
        for (int y = r->y - 1; y <= r->y + 3; y++) {
            for (int x = r->x - 1; x <= r->x + 3; x++) {
                int offset = map_grid_offset(x, y);
                if (map_building_at(offset) != (int) r->id && !map_terrain_is(offset, TERRAIN_AQUEDUCT) &&
                    map_terrain_is(offset, TERRAIN_NOT_CLEAR)) {
                    session_log("TEST: water map: beside the reservoir, %d,%d holds terrain %x (rubble %d, tree %d, shrub %d)",
                        x, y, (unsigned) map_terrain_get(offset), map_terrain_is(offset, TERRAIN_RUBBLE) ? 1 : 0,
                        map_terrain_is(offset, TERRAIN_TREE) ? 1 : 0, map_terrain_is(offset, TERRAIN_SHRUB) ? 1 : 0);
                }
            }
        }
    }
    int houses = 0, on_fountain = 0, on_well = 0, dry = 0, beside_idle = 0, beside_other_town = 0;
    int far_lines = 0;
    lines = 0;
    for (building_type type = BUILDING_HOUSE_SMALL_TENT; type <= BUILDING_HOUSE_LUXURY_PALACE; type++) {
        for (building *h = building_first_of_type(type); h; h = h->next_of_type) {
            if (h->state != BUILDING_STATE_IN_USE || !h->house_size) {
                continue;
            }
            houses++;
            if (h->has_water_access) {
                on_fountain++;
                continue;
            }
            if (h->has_well_access) {
                on_well++;
            } else {
                dry++;
            }
            // How far the nearest fountain is, in tiles from the fountain to the nearest tile of the house
            int nearest = 999, nearest_id = 0;
            for (building *f = building_first_of_type(BUILDING_FOUNTAIN); f; f = f->next_of_type) {
                if (f->state != BUILDING_STATE_IN_USE) {
                    continue;
                }
                int dx = f->x < h->x ? h->x - f->x : (f->x > h->x + h->size - 1 ? f->x - (h->x + h->size - 1) : 0);
                int dy = f->y < h->y ? h->y - f->y : (f->y > h->y + h->size - 1 ? f->y - (h->y + h->size - 1) : 0);
                int distance = dx > dy ? dx : dy;
                if (distance < nearest) {
                    nearest = distance;
                    nearest_id = (int) f->id;
                }
            }
            if (far_lines < 16) {
                far_lines++;
                session_log("TEST: water %s: house %d (type %d, %d people) at %d,%d of player %d: well %d, nearest fountain %d "
                    "is %d tiles away, a fountain reaches %d", when, (int) h->id, (int) h->type, h->house_population, h->x,
                    h->y, multiplayer_players_owner_of(h), h->has_well_access, nearest_id, nearest, radius);
            }
            for (building *f = building_first_of_type(BUILDING_FOUNTAIN); f; f = f->next_of_type) {
                if (f->state != BUILDING_STATE_IN_USE || f->x + radius < h->x || f->x - radius > h->x + h->size - 1 ||
                    f->y + radius < h->y || f->y - radius > h->y + h->size - 1) {
                    continue;
                }
                beside_idle++;
                if (multiplayer_players_owner_of(f) != multiplayer_players_owner_of(h)) {
                    beside_other_town++;
                }
                if (lines < 12) {
                    lines++;
                    session_log("TEST: water %s: house %d (type %d) at %d,%d of player %d has no fountain water beside "
                        "fountain %d of player %d (%d workers, pipes %d)", when, (int) h->id, (int) h->type, h->x, h->y,
                        multiplayer_players_owner_of(h), (int) f->id, multiplayer_players_owner_of(f), f->num_workers,
                        map_terrain_is(f->grid_offset, TERRAIN_RESERVOIR_RANGE) ? 1 : 0);
                }
                break;
            }
        }
    }
    session_log("TEST: water %s: %d fountains, %d give water, %d have no workers, %d have no pipes. %d houses: %d on a "
        "fountain, %d on a well only, %d without water. Houses without fountain water beside a fountain: %d (%d of them "
        "beside a fountain of another player)", when, fountains, giving, no_workers, no_pipes, houses, on_fountain,
        on_well, dry, beside_idle, beside_other_town);
    for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
        if (multiplayer_players_get(seat)->in_use) {
            int buildings, needed, allocated;
            city_labor_water_of_town(seat, &buildings, &needed, &allocated);
            session_log("TEST: water %s: town %d has %d water buildings that ask for %d workers and got %d", when, seat,
                buildings, needed, allocated);
        }
    }
}

// Test helper: one line per building, so two computers can be compared building by building
static void dump_buildings_as_text(const char *directory, const char *prefix)
{
    char path[400];
    snprintf(path, sizeof(path), "%s/%sbuildings.txt", directory, prefix);
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return;
    }
    fprintf(fp, "snapshot %u tick %u\n", data.epoch, data.sim_tick);
    for (int id = 1; id < building_count(); id++) {
        building *b = building_get(id);
        uint8_t bytes[1024];
        buffer buf;
        memset(bytes, 0, sizeof(bytes));
        buffer_init(&buf, bytes, sizeof(bytes));
        game_file_io_set_comparing(1);
        building_state_save_to_buffer(&buf, b);
        game_file_io_set_comparing(0);
        fprintf(fp, "%d type %d state %d size %d ", id, b->type, b->state, (int) buf.index);
        for (size_t i = 0; i < buf.index; i++) {
            fprintf(fp, "%02x", bytes[i]);
        }
        fprintf(fp, "\n");
    }
    for (unsigned int id = 1; id < figure_count(); id++) {
        figure *f = figure_get(id);
        uint8_t bytes[1024];
        buffer buf;
        memset(bytes, 0, sizeof(bytes));
        buffer_init(&buf, bytes, sizeof(bytes));
        game_file_io_set_comparing(1);
        figure_save_one(&buf, f);
        game_file_io_set_comparing(0);
        fprintf(fp, "walker%u type %d state %d size %d ", id, f->type, f->state, (int) buf.index);
        for (size_t i = 0; i < buf.index; i++) {
            fprintf(fp, "%02x", bytes[i]);
        }
        fprintf(fp, "\n");
    }
    fclose(fp);
}

static void after_tick(void)
{
    if (data.sim_tick % ADVISOR_REFRESH_INTERVAL == ADVISOR_REFRESH_INTERVAL / 2) {
        // What the advisors show is worked out here, at the same moment on every computer,
        // in place of whenever one of the players opens an advisor
        window_advisors_refresh_figures();
        city_gods_calculate_moods(0);
        city_gods_calculate_least_happy();
        city_culture_calculate();
        city_resource_calculate_warehouse_stocks();
        city_emperor_calculate_gift_costs();
        house_population_update_room();
        // A window that stays open over the running city shows the new figures
        window_request_refresh();
    }
    if (data.sim_tick % CHECKSUM_INTERVAL != 0) {
        return;
    }
    if (data.role == MULTIPLAYER_ROLE_HOST && !host_num_peers(PEER_ACTIVE) && !data.test.log) {
        return;
    }
    multiplayer_checksum_compute(&scratch_checksum);
    if (data.test.log) {
        fprintf(data.test.log, "C %u %u %08x\n", data.epoch, data.sim_tick, scratch_checksum.combined);
    }
    if (data.test.options.dump_dir && data.epoch > 0 && data.test.dumps_written < data.test.options.dump_count &&
        data.sim_tick >= (uint32_t) data.test.options.dump_from_tick) {
        char prefix[40];
        snprintf(prefix, sizeof(prefix), "e%u-t%u-", data.epoch, data.sim_tick);
        game_file_io_dump_pieces(data.test.options.dump_dir, prefix);
        dump_buildings_as_text(data.test.options.dump_dir, prefix);
        data.test.dumps_written++;
    }
    if (data.test.options.verify_commands && data.test.options.dump_dir && !data.test.evidence_frozen) {
        // The last few building lists stay on disk, until the first time the cities differ
        char prefix[40];
        snprintf(prefix, sizeof(prefix), "slot%u-", (data.sim_tick / CHECKSUM_INTERVAL) % 16);
        dump_buildings_as_text(data.test.options.dump_dir, prefix);
    }
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        host_store_checksum(&scratch_checksum);
    } else {
        client_send_checksum(&scratch_checksum);
    }
}

// Test: between two ticks nothing but a command may change the city. Compares the city as the last
// tick left it with the city as the next tick finds it, and says what the screen was showing if they differ.
static void test_log_changed_pieces(const char *what, int id, const multiplayer_checksum *before,
    const multiplayer_checksum *after);
static multiplayer_checksum idle_checksum;
static multiplayer_checksum idle_checksum_now;

#define IDLE_WALKER_BYTES 200
#define IDLE_MAX_WALKERS 6000
static uint8_t idle_walkers[IDLE_MAX_WALKERS][IDLE_WALKER_BYTES];
static unsigned int idle_walker_count;

static size_t test_walker_bytes(unsigned int id, uint8_t *bytes)
{
    buffer buf;
    memset(bytes, 0, IDLE_WALKER_BYTES);
    buffer_init(&buf, bytes, IDLE_WALKER_BYTES);
    game_file_io_set_comparing(1);
    figure_save_one(&buf, figure_get(id));
    game_file_io_set_comparing(0);
    return buf.index;
}

static void test_log_changed_walkers(void)
{
    int logged = 0;
    for (unsigned int id = 1; id < figure_count() && id < idle_walker_count && logged < 4; id++) {
        uint8_t now[IDLE_WALKER_BYTES];
        size_t size = test_walker_bytes(id, now);
        if (memcmp(now, idle_walkers[id], IDLE_WALKER_BYTES) == 0) {
            continue;
        }
        char text[400];
        int length = snprintf(text, sizeof(text), "walker %u type %d:", id, (int) figure_get(id)->type);
        for (size_t i = 0; i < size && length < 360; i++) {
            if (now[i] != idle_walkers[id][i]) {
                length += snprintf(text + length, sizeof(text) - length, " %d:%02x/%02x", (int) i,
                    idle_walkers[id][i], now[i]);
            }
        }
        session_log("TEST:   %s", text);
        logged++;
    }
    if (figure_count() != idle_walker_count) {
        session_log("TEST:   number of walker records went from %u to %u", idle_walker_count, figure_count());
    }
}

static void test_check_city_stood_still(void)
{
    if (!data.test.idle.valid || data.test.idle.epoch != data.epoch || data.test.idle.tick != data.sim_tick) {
        return;
    }
    multiplayer_checksum_compute(&idle_checksum_now);
    if (idle_checksum_now.combined != idle_checksum.combined) {
        char what[200];
        snprintf(what, sizeof(what), "SCREEN (window %d to %d, building type %d to %d, mouse step %d to %d, "
            "opened %d, last click %d,%d in window %d) at snapshot",
            data.test.idle.window, (int) window_get_id(), data.test.idle.type, (int) building_construction_type(),
            data.test.idle.mouse_stage, data.test.mouse.stage, data.test.ui.last_opened,
            data.test.ui.last_x, data.test.ui.last_y, data.test.ui.last_window);
        test_log_changed_pieces(what, (int) data.epoch, &idle_checksum, &idle_checksum_now);
        test_log_changed_walkers();
        static char bytes[900];
        game_file_io_describe_changed_pieces(bytes, sizeof(bytes), multiplayer_checksum_is_local_piece);
        session_log("TEST:   bytes%.380s", bytes);
        if (strlen(bytes) > 380) {
            session_log("TEST:   bytes ...%.380s", bytes + 380);
        }
    }
}

static void test_remember_city(void)
{
    multiplayer_checksum_compute(&idle_checksum);
    game_file_io_remember_pieces();
    idle_walker_count = figure_count() < IDLE_MAX_WALKERS ? figure_count() : IDLE_MAX_WALKERS;
    for (unsigned int id = 1; id < idle_walker_count; id++) {
        test_walker_bytes(id, idle_walkers[id]);
    }
    data.test.idle.valid = 1;
    data.test.idle.epoch = data.epoch;
    data.test.idle.tick = data.sim_tick;
    data.test.idle.window = (int) window_get_id();
    data.test.idle.type = (int) building_construction_type();
    data.test.idle.mouse_stage = data.test.mouse.stage;
}

static void run_simulation(void)
{
    data.catching_up = 0;
    if (!data.have_state || data.pending_snapshot.data || !is_tick_safe()) {
        return;
    }
    if (data.role == MULTIPLAYER_ROLE_HOST && game_file_load_generation() != data.generation_synced) {
        return;
    }
    if (data.mission_over) {
        // Won or lost. Every computer stopped at the same tick and stays there until the host has
        // decided: govern on, the next mission, or the same mission again.
        if (data.role == MULTIPLAYER_ROLE_HOST) {
            if (city_victory_state() == VICTORY_STATE_NONE) {
                data.mission_over = 0;
            } else {
                // The host is back on the map after accepting the victory. In a game for one this is
                // where the next tick leads on to the end of mission screens; here no tick may run.
                city_victory_check();
            }
        }
        return;
    }
    int check_frames = data.test.log && data.test.options.verify_commands &&
        (data.test.options.mouse_builds || data.test.options.ui_clicks);
    if (check_frames) {
        test_check_city_stood_still();
    }
    int behind = data.authorized > data.sim_tick + CATCH_UP_THRESHOLD_TICKS;
    data.catching_up = behind;
    clock_t start = clock();
    int ticks = 0;
    for (;;) {
        execute_due_commands();
        if (data.sim_tick >= data.authorized) {
            break;
        }
        if (ticks >= NORMAL_TICKS_PER_FRAME &&
            (!behind || (clock() - start) * 1000 / CLOCKS_PER_SEC >= CATCH_UP_BUDGET_MS)) {
            break;
        }
        if (data.test.options.win_at_tick > 0 && data.sim_tick + 1 == (uint32_t) data.test.options.win_at_tick) {
            session_log("TEST: the mission is won at tick %u", data.sim_tick + 1);
            city_victory_force_win();
        }
        if (data.test.options.lose_at_tick > 0 && data.sim_tick + 1 == (uint32_t) data.test.options.lose_at_tick) {
            session_log("TEST: the mission is lost at tick %u", data.sim_tick + 1);
            city_victory_force_lose();
        }
        running_tick = 1;
        game_tick_run();
        running_tick = 0;
        // What the tick earned or cost the city is shared by the players
        multiplayer_players_settle_tick();
        data.sim_tick++;
        ticks++;
        // The saved game of the start of a campaign mission, as in a game for one. Whether it was
        // written is part of the city, so every computer notes it at the same tick; the host writes it.
        // The file is only owed for a mission the host has just started from its briefing. A city
        // saved by an earlier co-op build may be far into its mission with the note still missing:
        // then only the note is made.
        if (data.role == MULTIPLAYER_ROLE_HOST && data.mission_start_save_due) {
            data.mission_start_save_due = 0;
            game_file_write_mission_saved_game();
        } else {
            city_mission_should_save_start();
        }
        after_tick();
        if (data.mission_over) {
            break;
        }
        if (!is_tick_safe() || data.role == MULTIPLAYER_ROLE_NONE) {
            break; // the tick opened a window, such as a message or the end of the mission
        }
    }
    if (check_frames && data.role != MULTIPLAYER_ROLE_NONE) {
        test_remember_city();
    }
}

static uint32_t test_random(void)
{
    // Not the game's random numbers: what a player decides to build is not part of the simulation
    uint32_t x = data.test.random_state;
    if (!x) {
        x = 0x9e3779b9u * (uint32_t) (data.local_player + 1) + 12345;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    data.test.random_state = x;
    return x;
}

// Now and then a test player lends one of their legions to somebody or takes it back, and says something
static void test_lend_and_talk(void)
{
    if (test_random() % 12 == 0) {
        // One of the legions of this player, starting the search at a different place every time
        int count = formation_count();
        int start = count > 1 ? 1 + (int) (test_random() % (uint32_t) (count - 1)) : 1;
        for (int step = 0; step < count - 1; step++) {
            int id = 1 + (start - 1 + step) % (count - 1);
            const formation *m = formation_get(id);
            if (m->in_use && m->is_legion && multiplayer_players_owner_of_legion(m) == data.local_player) {
                int to_player = (int) (test_random() % (MULTIPLAYER_SEATS + 1)) - 1;
                multiplayer_call(MP_CALL_LEGION_LEND, 2, id, to_player);
                data.test.lends_sent++;
                break;
            }
        }
    }
    if (data.test.options.talk && test_random() % 20 == 0) {
        char words[60];
        snprintf(words, sizeof(words), "test line %d from %s", ++data.test.lines_said, data.player_name);
        multiplayer_session_say(string_from_ascii(words));
        if (building_count() > 1) {
            building *b = building_get(1 + (int) (test_random() % (uint32_t) (building_count() - 1)));
            if (b->state == BUILDING_STATE_IN_USE && b->grid_offset > 0) {
                multiplayer_session_mark_place(b->grid_offset);
            }
        }
    }
}

static void test_build_something(void)
{
    static const building_type types[] = {
        BUILDING_ROAD, BUILDING_ROAD, BUILDING_ROAD, BUILDING_HOUSE_VACANT_LOT, BUILDING_HOUSE_VACANT_LOT,
        BUILDING_CLEAR_LAND, BUILDING_CLEAR_LAND, BUILDING_PLAZA, BUILDING_GARDENS, BUILDING_WALL,
        BUILDING_AQUEDUCT, BUILDING_DRAGGABLE_RESERVOIR, BUILDING_WELL, BUILDING_PREFECTURE,
        BUILDING_ENGINEERS_POST, BUILDING_FOUNTAIN, BUILDING_SMALL_TEMPLE_CERES, BUILDING_MARKET,
        BUILDING_WAREHOUSE, BUILDING_GRANARY, BUILDING_TOWER, BUILDING_GATEHOUSE, BUILDING_SMALL_STATUE,
        BUILDING_HEDGE_DARK, BUILDING_PINE_TREE, BUILDING_LOW_BRIDGE, BUILDING_WHEAT_FARM, BUILDING_TIMBER_YARD,
        BUILDING_ROADBLOCK, BUILDING_HIGHWAY, BUILDING_FORT_LEGIONARIES, BUILDING_THEATER, BUILDING_BATHHOUSE,
        BUILDING_TAVERN, BUILDING_GARDEN_PATH, BUILDING_PALISADE, BUILDING_REPAIR_LAND
    };
    // Somewhere near an existing building, so that most of it lands in and around the city
    int x = (int) (test_random() % (uint32_t) map_grid_width());
    int y = (int) (test_random() % (uint32_t) map_grid_height());
    if (building_count() > 1) {
        for (int attempt = 0; attempt < 20; attempt++) {
            building *b = building_get(1 + (int) (test_random() % (uint32_t) (building_count() - 1)));
            if (b->state == BUILDING_STATE_IN_USE) {
                x = b->x + (int) (test_random() % 15) - 7;
                y = b->y + (int) (test_random() % 15) - 7;
                break;
            }
        }
    }
    int x_end = x;
    int y_end = y;
    switch (test_random() % 3) {
        case 0: x_end += (int) (test_random() % 7); break;
        case 1: y_end += (int) (test_random() % 7); break;
        default: x_end += (int) (test_random() % 4); y_end += (int) (test_random() % 4); break;
    }
    if (!map_grid_is_inside(x, y, 1) || !map_grid_is_inside(x_end, y_end, 1)) {
        return;
    }
    // The same calls as a player who picks a building, turns it, presses the mouse button, drags and lets go
    building_type type = types[test_random() % (sizeof(types) / sizeof(types[0]))];
    building_construction_set_type(type, 0);
    for (int turns = (int) (test_random() % 4); turns > 0; turns--) {
        building_rotation_rotate_forward();
    }
    static multiplayer_checksum before, after;
    int check_preview = data.test.options.verify_commands && is_city_window();
    if (check_preview) {
        multiplayer_checksum_compute(&before);
    }
    // What the screen does while the player moves the building over the map
    figure_roamer_preview_reset(type);
    figure_roamer_preview_create(type, x, y);
    building_construction_start(x, y, map_grid_offset(x, y));
    if (building_construction_in_progress()) {
        building_construction_update(x, y, map_grid_offset(x, y));
        building_construction_update(x_end, y_end, map_grid_offset(x_end, y_end));
        building_construction_submit();
        data.test.builds_sent++;
    }
    building_construction_clear_type();
    figure_roamer_preview_reset(BUILDING_NONE);
    if (check_preview && is_city_window()) {
        // Showing a player what they are about to build must leave the city itself untouched
        multiplayer_checksum_compute(&after);
        if (after.combined != before.combined) {
            char names[400];
            int length = 0;
            names[0] = 0;
            for (int i = 0; i < before.num_pieces && i < after.num_pieces; i++) {
                if (before.pieces[i].checksum != after.pieces[i].checksum &&
                    !multiplayer_checksum_is_local_piece(before.pieces[i].name) && length < 340) {
                    length += snprintf(names + length, sizeof(names) - length, " %s", before.pieces[i].name);
                }
            }
            data.test.previews_changed_city++;
            session_log("TEST: PREVIEW CHANGED THE CITY at tick %u: type %d from %d,%d to %d,%d changed%s",
                data.sim_tick, (int) type, x, y, x_end, y_end, names);
        }
    }
}


static void test_log_changed_pieces(const char *what, int id, const multiplayer_checksum *before,
    const multiplayer_checksum *after)
{
    char names[400];
    int length = 0;
    names[0] = 0;
    for (int i = 0; i < before->num_pieces && i < after->num_pieces; i++) {
        if (before->pieces[i].checksum != after->pieces[i].checksum &&
            !multiplayer_checksum_is_local_piece(before->pieces[i].name) && length < 340) {
            length += snprintf(names + length, sizeof(names) - length, " %s", before->pieces[i].name);
        }
    }
    data.test.previews_changed_city++;
    session_log("TEST: %s %d CHANGED THE CITY at tick %u:%s", what, id, data.sim_tick, names);
}

static void test_open_advisor(void)
{
    // A player who looks something up: that may not change the city
    advisor_type advisor = (advisor_type) (1 + test_random() % (ADVISOR_MAX - 1));
    if (window_advisors_show_advisor(advisor)) {
        data.test.windows_opened++;
        data.test.last_advisor = (int) advisor;
        data.test.ui.last_opened = 100 + (int) advisor;
    }
}

// A building for a picture: one of the local player or one of somebody else, with workers if asked for
static building *test_building_for_shot(int own, int with_workers)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int id = 1; id < building_count(); id++) {
            building *b = building_get(id);
            if (b->state != BUILDING_STATE_IN_USE || b->prev_part_building_id || !multiplayer_players_has_owner(b) ||
                (multiplayer_players_owner_of(b) == data.local_player) != (own ? 1 : 0) ||
                (with_workers && !model_get_building(b->type)->laborers)) {
                continue;
            }
            // First choice a storage building, which has the most buttons, otherwise anything
            if (pass == 1 || b->type == BUILDING_WAREHOUSE || b->type == BUILDING_GRANARY || b->type == BUILDING_MARKET) {
                return b;
            }
        }
    }
    return 0;
}

// The keys and the screen edges of a player, pressed through the game's real input code: what was pressed
// in the last step is judged by what the map did since, then the next key goes down
static void test_keys_step(int step)
{
    static const struct {
        key_type key;
        int edge_x; // where the mouse rests instead: -1 left edge, 1 right edge
        int edge_y;
        const char *name;
    } STEPS[] = {
        { KEY_TYPE_D, 0, 0, "key D" }, { KEY_TYPE_A, 0, 0, "key A" },
        { KEY_TYPE_S, 0, 0, "key S" }, { KEY_TYPE_W, 0, 0, "key W" },
        { KEY_TYPE_NONE, 1, 0, "mouse on the right edge" }, { KEY_TYPE_NONE, -1, 0, "mouse on the left edge" },
        { KEY_TYPE_NONE, 0, 1, "mouse on the bottom edge" }, { KEY_TYPE_NONE, 0, -1, "mouse on the top edge" },
    };
    static const int NUM_STEPS = sizeof(STEPS) / sizeof(STEPS[0]);
    static int camera_x, camera_y, lines;
    int x, y;
    city_view_get_camera_in_pixels(&x, &y);
    if (step > 0 && step <= NUM_STEPS) {
        session_log("TEST: %s moved the map by %d, %d", STEPS[step - 1].name, x - camera_x, y - camera_y);
        if (STEPS[step - 1].key) {
            hotkey_key_released(STEPS[step - 1].key, KEY_MOD_NONE);
        }
        data.test.edge_x = 0;
        data.test.edge_y = 0;
    }
    if (step < NUM_STEPS) {
        if (STEPS[step].key) {
            hotkey_key_pressed(STEPS[step].key, KEY_MOD_NONE, 0);
        }
        data.test.edge_x = STEPS[step].edge_x;
        data.test.edge_y = STEPS[step].edge_y;
        mouse_set_inside_window(1);
        mouse_set_window_focus(1);
    } else if (step == NUM_STEPS) {
        hotkey_key_pressed(KEY_TYPE_ENTER, KEY_MOD_NONE, 0);
    } else if (step == NUM_STEPS + 1) {
        session_log("TEST: key Enter %s the line for a message", window_is(WINDOW_MULTIPLAYER_CHAT) ?
            "opened" : "DID NOT OPEN");
        hotkey_key_pressed(KEY_TYPE_ESCAPE, KEY_MOD_NONE, 0);
    } else if (step == NUM_STEPS + 2) {
        session_log("TEST: key Esc %s the line for a message", window_is(WINDOW_MULTIPLAYER_CHAT) ?
            "DID NOT CLOSE" : "closed");
        lines = multiplayer_feed_num_lines();
        hotkey_key_pressed(KEY_TYPE_M, KEY_MOD_NONE, 0);
    } else if (step == NUM_STEPS + 3) {
        session_log("TEST: key M added %d line(s), newest place %d", multiplayer_feed_num_lines() - lines,
            multiplayer_feed_newest_place());
        hotkey_key_pressed(KEY_TYPE_D, KEY_MOD_NONE, 0);
    } else if (step == NUM_STEPS + 4) {
        hotkey_key_released(KEY_TYPE_D, KEY_MOD_NONE);
    } else if (step == NUM_STEPS + 5) {
        hotkey_key_pressed(KEY_TYPE_G, KEY_MOD_NONE, 0);
    } else if (step == NUM_STEPS + 6) {
        session_log("TEST: key G moved the map by %d, %d", x - camera_x, y - camera_y);
    }
    city_view_get_camera_in_pixels(&camera_x, &camera_y);
}

// Opens the co-op screens one after the other and saves a picture of each, for a person to look at
static void test_shots_step(void)
{
    static time_millis started;
    static int stage;
    time_millis now = time_get_millis();
    if (!started) {
        started = now ? now : 1;
    }
    // A mouse that rests on the edge of the window would scroll the map away under the pictures
    int mouse_x = screen_width() / 2;
    int mouse_y = screen_height() / 2;
    if (data.test.edge_x) {
        mouse_x = data.test.edge_x < 0 ? 0 : screen_width() - 1;
    }
    if (data.test.edge_y) {
        mouse_y = data.test.edge_y < 0 ? 0 : screen_height() - 1;
    }
    mouse_set_position(mouse_x, mouse_y);
    if (stage >= 48 || now - started < (time_millis) (12000 + stage * 2000)) {
        return;
    }
    if (stage >= 33) {
        test_keys_step(stage - 33);
        stage++;
        return;
    }
    building *b;
    switch (stage) {
        case 0:
            window_multiplayer_players_show();
            break;
        case 8:
            // The plain map with the colours of the towns, a chat line and a marker
            window_city_show();
            b = test_building_for_shot(1, 0);
            if (b) {
                city_view_go_to_grid_offset(b->grid_offset);
                multiplayer_session_mark_place(b->grid_offset);
                // And what an attack looks like in the log and on the map, a few tiles further on
                multiplayer_feed_note_enemies(b->grid_offset + 6);
            }
            multiplayer_session_say(string_from_ascii("Hello! Can you send me some wheat?"));
            break;
        case 10:
            window_multiplayer_chat_show();
            break;
        case 12:
            window_city_show();
            break;
        case 14:
            // The window of a legion of this player, with the sign for lending it
            for (int i = 1; i < formation_count(); i++) {
                const formation *m = formation_get(i);
                if (m->in_use && m->is_legion && multiplayer_players_owner_of_legion(m) == data.local_player) {
                    session_log("TEST: picture of the window of own legion %d", i);
                    city_view_go_to_grid_offset(map_grid_offset(m->x_home, m->y_home));
                    window_building_info_show(map_grid_offset(m->x_home, m->y_home));
                    break;
                }
            }
            break;
        case 2:
            window_city_show();
            b = test_building_for_shot(0, 0);
            session_log("TEST: picture of the window of building %d of another player", b ? (int) b->id : 0);
            if (b) {
                window_building_info_show(b->grid_offset);
            }
            break;
        case 4:
            window_city_show();
            b = test_building_for_shot(1, 0);
            session_log("TEST: picture of the window of own building %d", b ? (int) b->id : 0);
            if (b) {
                window_building_info_show(b->grid_offset);
            }
            break;
        case 6:
            window_city_show();
            b = test_building_for_shot(0, 1);
            if (b) {
                // What a player sees who tries to change the building of somebody else
                multiplayer_call(MP_CALL_BUILDING_SET_MOTHBALLED, 3, (int) b->id, (int) b->type, 1);
            }
            break;
        case 16:
            // The labour advisor: the workforce and the wages of this player's own town
            window_city_show();
            window_advisors_show_advisor(ADVISOR_LABOR);
            break;
        case 18:
            // The financial advisor: the tax rate of this player's own town
            window_city_show();
            window_advisors_show_advisor(ADVISOR_FINANCIAL);
            break;
        case 20:
            // The chief advisor: the mood and the migration of this player's own town
            window_city_show();
            window_advisors_show_advisor(ADVISOR_CHIEF);
            break;
        case 22:
            // The ratings advisor: the ratings of all towns together and of this player's own town
            window_city_show();
            window_advisors_show_advisor(ADVISOR_RATINGS);
            break;
        case 24:
            // The same with the culture rating picked: the culture of this player's own town beside it
            window_advisor_ratings_select(SELECTED_RATING_CULTURE);
            window_city_show();
            window_advisors_show_advisor(ADVISOR_RATINGS);
            break;
        case 26:
            // The co-op window of the main menu: for the host, the room code and the addresses
            window_city_show();
            window_multiplayer_lobby_show();
            break;
        case 28:
            // The map where the first legion stands: the soldiers and their standard, in their player's colour
            window_city_show();
            for (int i = 1; i < formation_count(); i++) {
                const formation *m = formation_get(i);
                if (m->in_use && m->is_legion) {
                    city_view_go_to_grid_offset(map_grid_offset(m->x_home, m->y_home));
                    session_log("TEST: picture of legion %d of player %d at its fort", i,
                        multiplayer_players_owner_of_legion(m));
                    break;
                }
            }
            break;
        case 30:
            // The list of hotkeys, where a player sets the keys for scrolling and for the co-op game
            window_city_show();
            window_hotkey_config_show(0);
            break;
        case 32:
            window_city_show();
            break;
        case 31:
        case 23:
        case 25:
        case 27:
        case 29:
        case 1:
        case 3:
        case 5:
        case 7:
        case 9:
        case 11:
        case 15:
        case 17:
        case 19:
        case 21:
            graphics_save_screenshot(SCREENSHOT_DISPLAY);
            break;
        default:
            break;
    }
    stage++;
}

// A player who builds with the mouse: picks a building, moves it over the map, presses the button, drags,
// lets go and right-clicks to put the building away. Goes through the same input code as a real mouse.
static void test_mouse_build_step(void)
{
    static const building_type types[] = {
        BUILDING_ROAD, BUILDING_ROAD, BUILDING_HOUSE_VACANT_LOT, BUILDING_HOUSE_VACANT_LOT, BUILDING_CLEAR_LAND,
        BUILDING_PLAZA, BUILDING_GARDENS, BUILDING_WALL, BUILDING_AQUEDUCT, BUILDING_DRAGGABLE_RESERVOIR,
        BUILDING_WELL, BUILDING_PREFECTURE, BUILDING_ENGINEERS_POST, BUILDING_FOUNTAIN, BUILDING_MARKET,
        BUILDING_WAREHOUSE, BUILDING_GRANARY, BUILDING_TOWER, BUILDING_GATEHOUSE, BUILDING_SMALL_STATUE,
        BUILDING_LOW_BRIDGE, BUILDING_WHEAT_FARM, BUILDING_TIMBER_YARD, BUILDING_ROADBLOCK, BUILDING_HIGHWAY,
        BUILDING_FORT_LEGIONARIES, BUILDING_THEATER, BUILDING_BATHHOUSE, BUILDING_TAVERN, BUILDING_PALISADE,
        BUILDING_HEDGE_DARK, BUILDING_PINE_TREE, BUILDING_GARDEN_PATH, BUILDING_REPAIR_LAND, BUILDING_DOCTOR
    };
    if (data.test.mouse.stage && !is_city_window()) {
        // A message came up: the player lets go of everything
        mouse_set_left_down(0);
        mouse_set_right_down(0);
        data.test.mouse.dropped++;
        building_construction_clear_type();
        data.test.mouse.stage = 0;
        return;
    }
    if (data.test.mouse.frames_left > 0) {
        data.test.mouse.frames_left--;
        return;
    }
    switch (data.test.mouse.stage) {
        case 1: { // look at a part of the city, pick a building and move it over the map
            if (building_count() > 1) {
                for (int attempt = 0; attempt < 20; attempt++) {
                    building *b = building_get(1 + (int) (test_random() % (uint32_t) (building_count() - 1)));
                    if (b->state == BUILDING_STATE_IN_USE) {
                        city_view_go_to_grid_offset(b->grid_offset);
                        break;
                    }
                }
            }
            int x, y, width, height;
            city_view_get_viewport(&x, &y, &width, &height);
            if (width < 200 || height < 200) {
                data.test.mouse.stage = 0;
                return;
            }
            data.test.mouse.x_start = x + 60 + (int) (test_random() % (uint32_t) (width - 120));
            data.test.mouse.y_start = y + 60 + (int) (test_random() % (uint32_t) (height - 120));
            data.test.mouse.x_end = data.test.mouse.x_start + (int) (test_random() % 161) - 80;
            data.test.mouse.y_end = data.test.mouse.y_start + (int) (test_random() % 81) - 40;
            building_type type = types[test_random() % (sizeof(types) / sizeof(types[0]))];
            if (test_random() % 3 == 0 && figure_count() > 1) {
                // Now and then the player tries to build right on top of a herd of animals
                static const building_type on_animals[] = {
                    BUILDING_PREFECTURE, BUILDING_MARKET, BUILDING_FORT_LEGIONARIES, BUILDING_FOUNTAIN,
                    BUILDING_WHEAT_FARM, BUILDING_DRAGGABLE_RESERVOIR, BUILDING_WAREHOUSE, BUILDING_WELL
                };
                unsigned int first = 1 + test_random() % (figure_count() - 1);
                for (unsigned int i = 0; i < figure_count() - 1; i++) {
                    figure *f = figure_get(1 + (first + i) % (figure_count() - 1));
                    if (f->state == FIGURE_STATE_ALIVE && (f->type == FIGURE_SHEEP || f->type == FIGURE_ZEBRA)) {
                        city_view_go_to_grid_offset(f->grid_offset);
                        city_view_get_viewport(&x, &y, &width, &height);
                        data.test.mouse.x_start = x + width / 2 + (int) (test_random() % 61) - 30;
                        data.test.mouse.y_start = y + height / 2 + (int) (test_random() % 31) - 15;
                        data.test.mouse.x_end = data.test.mouse.x_start + (int) (test_random() % 41) - 20;
                        data.test.mouse.y_end = data.test.mouse.y_start + (int) (test_random() % 21) - 10;
                        type = on_animals[test_random() % (sizeof(on_animals) / sizeof(on_animals[0]))];
                        data.test.mouse.on_animals++;
                        break;
                    }
                }
            }
            building_construction_set_type(type, 0);
            for (int turns = (int) (test_random() % 4); turns > 0; turns--) {
                building_rotation_rotate_forward();
            }
            mouse_set_position(data.test.mouse.x_start, data.test.mouse.y_start);
            data.test.mouse.frames_left = 4;
            if (data.test.log) {
                fprintf(data.test.log, "M %u %u type %d screen %d,%d to %d,%d\n", data.epoch, data.sim_tick,
                    (int) building_construction_type(), data.test.mouse.x_start, data.test.mouse.y_start,
                    data.test.mouse.x_end, data.test.mouse.y_end);
            }
            break;
        }
        case 2: // press
            mouse_set_position(data.test.mouse.x_start, data.test.mouse.y_start);
            mouse_set_left_down(1);
            data.test.mouse.frames_left = 2;
            break;
        case 3: // drag
            mouse_set_position((data.test.mouse.x_start + data.test.mouse.x_end) / 2,
                (data.test.mouse.y_start + data.test.mouse.y_end) / 2);
            data.test.mouse.frames_left = 1;
            break;
        case 4:
            mouse_set_position(data.test.mouse.x_end, data.test.mouse.y_end);
            data.test.mouse.frames_left = 2;
            break;
        case 5: // let go
            mouse_set_left_down(0);
            data.test.mouse.builds++;
            data.test.mouse.frames_left = 3;
            break;
        case 6: // right-click: put the building away
            mouse_set_right_down(1);
            data.test.mouse.frames_left = 1;
            break;
        case 7:
            mouse_set_right_down(0);
            data.test.mouse.frames_left = 2;
            break;
        default:
            building_construction_clear_type();
            data.test.mouse.stage = 0;
            return;
    }
    data.test.mouse.stage++;
}

// A player who opens an advisor, a building window, the empire map or the messages and clicks around in it.
// Whatever a click does to the city has to go through an order, or the check between frames reports it.
static void test_ui_release_button(void)
{
    // Letting go of a button that is not down counts as a click of its own
    if (data.test.ui.pressed == 2) {
        mouse_set_right_down(0);
    } else if (data.test.ui.pressed == 1) {
        mouse_set_left_down(0);
    }
    data.test.ui.pressed = 0;
}

static void test_ui_click_step(void)
{
    if (data.test.ui.frames_left > 0) {
        data.test.ui.frames_left--;
        return;
    }
    switch (window_get_id()) {
        // Windows in which a stray click could end the game, load another city or change this computer's settings
        case WINDOW_FILE_DIALOG:
        case WINDOW_CONFIG:
        case WINDOW_HOTKEY_CONFIG:
        case WINDOW_HOTKEY_EDITOR:
        case WINDOW_CITY_MAIN_MENU:
        case WINDOW_TOP_MENU:
        case WINDOW_DISPLAY_OPTIONS:
        case WINDOW_SOUND_OPTIONS:
        case WINDOW_SPEED_OPTIONS:
        case WINDOW_DIFFICULTY_OPTIONS:
            test_ui_release_button();
            window_city_show();
            data.test.ui.stage = 0;
            return;
        default:
            break;
    }
    switch (data.test.ui.stage) {
        case 1: { // open something
            uint32_t pick = test_random() % 10;
            data.test.ui.last_opened = 0;
            if (pick < 5) {
                advisor_type advisor = (advisor_type) (1 + test_random() % (ADVISOR_MAX - 1));
                if (window_advisors_show_advisor(advisor)) {
                    data.test.ui.last_opened = 100 + (int) advisor;
                }
            } else if (pick < 8 && building_count() > 1) {
                for (int attempt = 0; attempt < 20; attempt++) {
                    building *b = building_get(1 + (int) (test_random() % (uint32_t) (building_count() - 1)));
                    if (b->state == BUILDING_STATE_IN_USE || b->state == BUILDING_STATE_MOTHBALLED) {
                        window_building_info_show(b->grid_offset);
                        data.test.ui.last_opened = 200;
                        break;
                    }
                }
            } else if (pick == 8) {
                window_empire_show();
                data.test.ui.last_opened = 300;
            } else {
                window_message_list_show();
                data.test.ui.last_opened = 400;
            }
            if (!data.test.ui.last_opened || is_city_window()) {
                data.test.ui.stage = 0;
                return;
            }
            data.test.ui.sequences++;
            data.test.ui.clicks_left = 6 + (int) (test_random() % 16);
            data.test.ui.frames_left = 3;
            break;
        }
        case 2: { // move the mouse to a button, or to anywhere
            if (is_city_window()) {
                data.test.ui.stage = 0; // the window closed itself
                return;
            }
            int x, y;
            if (test_random() % 5) {
                // Inside the area in the middle of the screen where the dialogs are
                x = screen_dialog_offset_x() + (int) (test_random() % 640);
                y = screen_dialog_offset_y() + (int) (test_random() % 480);
            } else {
                x = (int) (test_random() % (uint32_t) screen_width());
                y = 40 + (int) (test_random() % (uint32_t) (screen_height() - 40));
            }
            if (y < 40) {
                y = 40; // not the menu bar at the top: that is where Load and Exit are
            }
            data.test.ui.last_x = x;
            data.test.ui.last_y = y;
            data.test.ui.last_window = (int) window_get_id();
            mouse_set_position(x, y);
            data.test.ui.frames_left = 1;
            break;
        }
        case 3: // press: now and then the right button, which closes most windows
            data.test.ui.pressed = test_random() % 24 == 0 ? 2 : 1;
            if (data.test.ui.pressed == 2) {
                mouse_set_right_down(1);
            } else {
                mouse_set_left_down(1);
            }
            data.test.ui.frames_left = 1;
            break;
        case 4: // let go
            test_ui_release_button();
            data.test.ui.clicks++;
            data.test.ui.frames_left = 2;
            if (--data.test.ui.clicks_left > 0) {
                data.test.ui.stage = 2;
                return;
            }
            break;
        default: // done: back to the map
            if (!is_city_window()) {
                window_city_show();
            }
            data.test.ui.stage = 0;
            return;
    }
    data.test.ui.stage++;
}

// What a mission holds, for the test log: enough to check a briefing against
static void log_mission_details(void)
{
    char line[380];
    size_t used = 0;
    line[0] = 0;
    for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        if (empire_can_produce_resource(r) && used + 40 < sizeof(line)) {
            used += snprintf(line + used, sizeof(line) - used, " %s", resource_get_data(r)->xml_attr_name);
        }
    }
    session_log("TEST: the city can make:%s", line);
    for (int i = 0; i < empire_city_get_array_size(); i++) {
        const empire_city *city = empire_city_get(i);
        if (!city->in_use || (city->type != EMPIRE_CITY_TRADE && city->type != EMPIRE_CITY_FUTURE_TRADE)) {
            continue;
        }
        char name[60];
        encoding_to_utf8(empire_city_get_name(city), name, sizeof(name), 0);
        used = snprintf(line, sizeof(line), "%s (%s%s, %u Dn) sells", name, city->is_sea_trade ? "sea" : "land",
            city->type == EMPIRE_CITY_FUTURE_TRADE ? ", later" : "", city->cost_to_open);
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            if (city->sells_resource[r] && used + 40 < sizeof(line)) {
                used += snprintf(line + used, sizeof(line) - used, " %s", resource_get_data(r)->xml_attr_name);
            }
        }
        used += snprintf(line + used, sizeof(line) - used, "; buys");
        for (int r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
            if (city->buys_resource[r] && used + 40 < sizeof(line)) {
                used += snprintf(line + used, sizeof(line) - used, " %s", resource_get_data(r)->xml_attr_name);
            }
        }
        session_log("TEST: trade: %s", line);
    }
    used = 0;
    line[0] = 0;
    for (unsigned int i = 0; i < scenario_request_count_total(); i++) {
        const scenario_request *request = scenario_request_get((int) i);
        if (request->resource && used + 60 < sizeof(line)) {
            used += snprintf(line + used, sizeof(line) - used, " y%d %s x%u-%u (%dy)", request->year,
                request->resource < RESOURCE_MAX ? resource_get_data(request->resource)->xml_attr_name : "money",
                request->amount.min, request->amount.max, request->deadline_years);
        }
    }
    session_log("TEST: requests (%u):%s", scenario_request_count_total(), line);
    used = 0;
    line[0] = 0;
    for (int i = 0; i < scenario_invasion_count_total(); i++) {
        const invasion_t *invasion = scenario_invasion_get(i);
        if (invasion->type && used + 40 < sizeof(line)) {
            used += snprintf(line + used, sizeof(line) - used, " y%d t%d x%u-%u", invasion->year, invasion->type,
                invasion->amount.min, invasion->amount.max);
        }
    }
    session_log("TEST: invasions (%d), enemy %d:%s", scenario_invasion_count_total(), scenario_property_enemy(), line);
}

int multiplayer_session_test_open(const char *file)
{
    if (strncmp(file, "mission:", 8) == 0) {
        int number = atoi(file + 8);
        if (!game_campaign_start_original_mission(number)) {
            return 0;
        }
        session_log("TEST: mission %d of the campaign, scenario %d, rank %d, original game %d, added mission %d",
            number, scenario_campaign_mission(), scenario_campaign_rank(), game_campaign_is_original(),
            game_campaign_extra_mission());
        session_log("TEST: map %d, climate %d, year %d, money %d, people %d, buildings %d, open play %d",
            scenario_map_size(), (int) scenario_property_climate(), game_time_year(), city_finance_treasury(),
            city_population(), building_count(), scenario_is_open_play());
        session_log("TEST: goals: people %d, culture %d, prosperity %d, peace %d, favour %d, time limit %d, survive %d",
            scenario_criteria_population_enabled() ? scenario_criteria_population() : -1,
            scenario_criteria_culture_enabled() ? scenario_criteria_culture() : -1,
            scenario_criteria_prosperity_enabled() ? scenario_criteria_prosperity() : -1,
            scenario_criteria_peace_enabled() ? scenario_criteria_peace() : -1,
            scenario_criteria_favor_enabled() ? scenario_criteria_favor() : -1,
            scenario_criteria_time_limit_enabled() ? scenario_criteria_time_limit_years() : -1,
            scenario_criteria_survival_enabled() ? scenario_criteria_survival_years() : -1);
        log_mission_details();
        return 1;
    }
    return game_file_load_saved_game(file) == 1;
}

static void run_test_hooks(time_millis now)
{
    const multiplayer_session_test_options *options = &data.test.options;
    data.test.frames++;
    if (options->load_after_seconds > 0 && options->load_file &&
        now - data.started_at > (time_millis) options->load_after_seconds * 1000) {
        // Stands in for the host who opens a city from the menu while the others are already waiting
        const char *file = options->load_file;
        data.test.options.load_after_seconds = 0;
        if (multiplayer_session_test_open(file)) {
            window_city_show();
            session_log("TEST: the host opened %s with %d players connected", file, multiplayer_session_num_players());
        } else {
            session_log("TEST: could not open %s", file);
        }
    }
    if (options->map_shot && options->map_shot < 3 && data.role == MULTIPLAYER_ROLE_HOST && data.have_state &&
        !data.test.map_shot_done && data.sim_tick > 10 && window_is(WINDOW_CITY)) {
        data.test.map_shot_done = 1;
        graphics_save_screenshot(SCREENSHOT_MINIMAP);
        if (options->map_shot > 1) {
            graphics_save_screenshot(SCREENSHOT_FULL_CITY);
        }
    }
    if (data.have_state && is_tick_safe() && data.test.barracks_orders < options->build_barracks &&
        data.sim_tick > (uint32_t) (60 + 80 * data.local_player + 400 * data.test.barracks_orders)) {
        // Every player tries to build a barracks twice, one player after the other: the map takes one
        // for every player in the game and refuses the rest
        data.test.barracks_orders++;
        int x, y;
        if (test_find_building_spot(3, &x, &y)) {
            building_construction_order order = { 0 };
            order.type = BUILDING_BARRACKS;
            order.x_start = order.x_end = x;
            order.y_start = order.y_end = y;
            order.view_orientation = city_view_orientation();
            multiplayer_command_issue_build(&order);
            session_log("TEST: ordered a barracks at %d,%d at tick %u, the map %s", x, y, data.sim_tick,
                city_buildings_barracks_limit_reached() ? "has its barracks already" : "has room for one");
        } else {
            session_log("TEST: no free land for a barracks");
        }
    }
    if (options->build_fort && data.role == MULTIPLAYER_ROLE_HOST && data.have_state && is_tick_safe() &&
        !data.test.fort_ordered && data.sim_tick > 320) {
        // A fort with no soldiers yet: every barracks that has workers trains for it. The fort stands at
        // the left of the free land, its parade ground to the right of it (the fort is not turned).
        data.test.fort_ordered = 1;
        int x, y;
        if (test_find_building_spot_of(8, 6, 0, &x, &y)) {
            building_construction_order order = { 0 };
            order.type = BUILDING_FORT_JAVELIN;
            order.x_start = order.x_end = x;
            order.y_start = order.y_end = y + 1;
            order.view_orientation = city_view_orientation();
            multiplayer_command_issue_build(&order);
            session_log("TEST: ordered a fort for javelin throwers at %d,%d at tick %u", x, y + 1, data.sim_tick);
        } else {
            session_log("TEST: no free land for a fort");
        }
    }
    if ((options->clear_x || options->clear_y) && data.role == MULTIPLAYER_ROLE_HOST && data.have_state &&
        data.sim_tick > 40 && !data.test.clear_done && is_tick_safe()) {
        // Stands in for the player (or the enemy) who takes one piece of an aqueduct away
        data.test.clear_done = 1;
        building_construction_order order = { 0 };
        order.type = BUILDING_CLEAR_LAND;
        order.x_start = order.x_end = options->clear_x;
        order.y_start = order.y_end = options->clear_y;
        order.view_orientation = city_view_orientation();
        multiplayer_command_issue_build(&order);
        session_log("TEST: ordered the land at %d,%d cleared at tick %u", options->clear_x, options->clear_y, data.sim_tick);
    }
    if (options->map_shot >= 3 && data.role == MULTIPLAYER_ROLE_HOST && data.have_state && data.sim_tick > 60 &&
        window_is(WINDOW_CITY) && now - data.test.screens_step_at > 2000 && data.test.map_shot_done < 8) {
        // Pictures of the houses that have no fountain water, one house per picture: the map is moved to
        // the house first and the picture is taken at the next step
        data.test.screens_step_at = now;
        if (data.test.map_shot_done % 2 == 1) {
            graphics_save_screenshot(SCREENSHOT_DISPLAY);
            data.test.map_shot_done++;
        } else {
            int wanted = data.test.map_shot_done / 2;
            int seen = 0;
            int found = 0;
            for (building_type type = BUILDING_HOUSE_SMALL_TENT; type <= BUILDING_HOUSE_LUXURY_PALACE && !found; type++) {
                for (building *h = building_first_of_type(type); h; h = h->next_of_type) {
                    if (h->state != BUILDING_STATE_IN_USE || !h->house_size || h->has_water_access) {
                        continue;
                    }
                    // every third one: houses that stand in a row are all in the same picture
                    if (seen++ == wanted * 3) {
                        city_view_go_to_grid_offset(h->grid_offset);
                        session_log("TEST: picture of house %d at %d,%d of player %d, which has no fountain water",
                            (int) h->id, h->x, h->y, multiplayer_players_owner_of(h));
                        found = 1000;
                        break;
                    }
                }
            }
            data.test.map_shot_done = found >= 1000 ? data.test.map_shot_done + 1 : 8;
        }
    }
    if (options->game_speed > 0 && data.role == MULTIPLAYER_ROLE_HOST && data.have_state &&
        setting_game_speed() != options->game_speed) {
        setting_set_game_speed(options->game_speed);
    }
    if (data.role == MULTIPLAYER_ROLE_HOST && data.mission_over && options->after_mission_end) {
        // Stands in for the host who makes the choice at the end of a mission
        if (!data.test.mission_over_since) {
            data.test.mission_over_since = now;
            data.test.mission_choice_made = 0;
        }
        time_millis waited = now - data.test.mission_over_since;
        if (!data.test.mission_choice_made && window_is(WINDOW_VICTORY_DIALOG) && waited > 1500) {
            data.test.mission_choice_made = 1;
            session_log("TEST: the host %s at tick %u", options->after_mission_end == 2 ?
                "chose to govern on for two years" : "accepted the victory", data.sim_tick);
            window_victory_dialog_choose(options->after_mission_end == 2 ? 24 : 0);
        } else if (options->after_mission_end == 1 && options->next_file && waited > 6000) {
            // The end of mission screens, the briefing and the start of the next mission
            const char *file = options->next_file;
            data.test.options.after_mission_end = 0;
            if (multiplayer_session_test_open(file)) {
                window_city_show();
                session_log("TEST: the host started the next mission (%s) from window %d", file, (int) window_get_id());
            } else {
                session_log("TEST: could not open %s", file);
            }
        }
    } else if (!data.mission_over) {
        data.test.mission_over_since = 0;
    }
    if (data.role == MULTIPLAYER_ROLE_HOST && options->after_mission_end == 3 && data.test.mission_choice_made &&
        now - data.test.screens_step_at > 1500) {
        // The game's own screens after a won mission. The test presses on where the player would click:
        // the video, the screen with the ratings, the briefing of the next mission.
        if (window_is(WINDOW_VIDEO)) {
            data.test.screens_step_at = now;
            session_log("TEST: the host clicked the video away");
            window_video_test_skip();
        } else if (window_is(WINDOW_MISSION_END)) {
            data.test.screens_step_at = now;
            session_log("TEST: the host left the end of mission %d (scenario %d, rank %d)",
                game_campaign_mission_number(scenario_campaign_mission()), scenario_campaign_mission(),
                scenario_campaign_rank());
            window_mission_end_test_continue();
        } else if (window_is(WINDOW_MISSION_BRIEFING)) {
            data.test.screens_step_at = now;
            data.test.options.after_mission_end = 0;
            session_log("TEST: the host read the briefing of mission %d (scenario %d, rank %d, original game %d)"
                " and went to the city", game_campaign_mission_number(scenario_campaign_mission()),
                scenario_campaign_mission(), scenario_campaign_rank(), game_campaign_is_original());
            window_mission_briefing_test_start();
        } else if (window_is(WINDOW_MAIN_MENU)) {
            data.test.options.after_mission_end = 0;
            session_log("TEST: the campaign is over, the host is back at the main menu");
        }
    }
    if (data.role == MULTIPLAYER_ROLE_CLIENT && data.test.log && window_is(WINDOW_MISSION_BRIEFING)) {
        // Stands in for the joined player who reads the briefing and goes to the city
        if (!data.test.briefing_open_since) {
            data.test.briefing_open_since = now ? now : 1;
        } else if (now - data.test.briefing_open_since > 2500) {
            data.test.briefing_open_since = 0;
            if (options->map_shot) {
                graphics_save_screenshot(SCREENSHOT_DISPLAY);
            }
            session_log("TEST: this player read the briefing of mission %d (scenario %d, original game %d, added mission %d)"
                " and went to the city, %u ticks behind", game_campaign_mission_number(scenario_campaign_mission()),
                scenario_campaign_mission(), game_campaign_is_original(), game_campaign_extra_mission(),
                data.authorized - data.sim_tick);
            window_mission_briefing_test_start();
        }
    } else {
        data.test.briefing_open_since = 0;
    }
    if (data.have_state && options->close_windows_after_ms > 0 && !data.test.ui.stage &&
        !(data.role == MULTIPLAYER_ROLE_HOST && data.mission_over && options->after_mission_end)) {
        // Stands in for the player who reads a message and clicks it away
        if (is_city_window()) {
            data.test.window_open_since = 0;
            data.test.window_before_valid = 0;
        } else if (!data.test.window_open_since) {
            data.test.window_open_since = now;
        } else if (now - data.test.window_open_since > (time_millis) options->close_windows_after_ms) {
            session_log("TEST: closed window %d at tick %u, %u ticks behind", (int) window_get_id(),
                data.sim_tick, data.authorized - data.sim_tick);
            data.test.window_open_since = 0;
            data.test.windows_closed++;
            window_city_show();
        }
    }
    if (data.have_state && options->command_interval_frames > 0) {
        // Whoever notices that the game has been paused for a while continues it. The game also pauses
        // itself, on every computer, when the road to Rome gets cut off.
        if (!game_state_is_paused()) {
            data.test.paused_since = 0;
        } else if (!data.test.paused_since) {
            data.test.paused_since = now ? now : 1;
        } else if (now - data.test.paused_since > (time_millis) (1200 + 500 * data.local_player)) {
            game_state_unpause();
            data.test.paused_since = 0;
            data.test.unpauses++;
        }
    }
    if (data.have_state && options->shots) {
        test_shots_step();
    }
    if (data.have_state && data.test.ui.stage) {
        test_ui_click_step();
    } else if (data.have_state && data.test.mouse.stage) {
        test_mouse_build_step();
    } else if (data.have_state && options->command_interval_frames > 0 &&
        data.test.frames % options->command_interval_frames == 0) {
        uint32_t choice = test_random() % 40;
        if (!is_city_window()) {
            // A player who is reading a message does not build
        } else if (choice < 6) {
            int32_t amount = 300 + data.local_player;
            multiplayer_command_issue(MULTIPLAYER_COMMAND_ADD_MONEY, 1, &amount);
        } else if (choice == 38 && options->ui_clicks) {
            // A player who gives some money to another player
            multiplayer_players_give_money((int) (test_random() % MULTIPLAYER_SEATS), 20 + (int) (test_random() % 300));
            data.test.gifts++;
        } else if (choice == 39 && options->ui_clicks && !game_state_is_paused()) {
            // A player who pauses the game for everybody
            game_state_pause();
            data.test.pauses++;
        } else if (choice >= 24 && choice < 32 && options->ui_clicks) {
            data.test.ui.stage = 1;
            data.test.ui.frames_left = 0;
        } else if (choice == 7 && options->close_windows_after_ms > 0) {
            test_open_advisor();
        } else if (choice >= 8 && choice < 24 && options->mouse_builds) {
            data.test.mouse.stage = 1;
            data.test.mouse.frames_left = 0;
        } else if (choice == 6) {
            data.test.rotations_sent++;
            if (test_random() % 2) {
                game_orientation_rotate_left();
            } else {
                game_orientation_rotate_right();
            }
        } else {
            test_build_something();
            test_lend_and_talk();
        }
    }
    if (data.have_state && data.role == MULTIPLAYER_ROLE_HOST && options->split_city_after_seconds > 0 &&
        !data.test.split_done && now - data.started_at > (time_millis) options->split_city_after_seconds * 1000 &&
        multiplayer_players_get(1)->in_use) {
        data.test.split_done = 1;
        int32_t split[2] = { 1, options->split_city_bands };
        session_log(split[1] > 0 ? "TEST: the city is shared out in bands" : "TEST: the east half of the city goes to player 1");
        multiplayer_command_issue(MULTIPLAYER_COMMAND_TEST_SPLIT_CITY, split[1] > 0 ? 2 : 1, split);
    }
    if (data.have_state && data.role == MULTIPLAYER_ROLE_HOST && options->drop_room_after_seconds > 0 &&
        !data.test.room_drop_done && data.host.room &&
        now - data.started_at > (time_millis) options->drop_room_after_seconds * 1000) {
        data.test.room_drop_done = 1;
        session_log("TEST: the host's connection to the relay breaks");
        multiplayer_relay_test_break_room(data.host.room);
    }
    if (data.role == MULTIPLAYER_ROLE_HOST && options->cut_room_after_seconds > 0 && !data.test.room_cut_done &&
        data.host.room && now - data.started_at > (time_millis) options->cut_room_after_seconds * 1000) {
        data.test.room_cut_done = 1;
        session_log("TEST: the host's connection to the relay dies silently");
        multiplayer_relay_test_cut_room_off(data.host.room);
    }
    if (data.have_state && options->rates_after_seconds > 0 && !data.test.rates_done &&
        now - data.started_at > (time_millis) options->rates_after_seconds * 1000) {
        data.test.rates_done = 1;
        int harsh = data.local_player % 2;
        session_log("TEST: player %d sets %s taxes and wages for their own town", data.local_player,
            harsh ? "harsh" : "generous");
        multiplayer_call(MP_CALL_SET_TAX_RATE, 1, harsh ? 22 : 2);
        multiplayer_call(MP_CALL_SET_WAGES, 1, harsh ? 8 : 45);
    }
    if (data.have_state && options->desync_after_seconds > 0 && !data.test.desync_done &&
        now - data.started_at > (time_millis) options->desync_after_seconds * 1000) {
        data.test.desync_done = 1;
        city_finance_process_console(777);
        session_log("TEST: changed the local city behind the session's back at tick %u", data.sim_tick);
    }
    if (options->exit_after_seconds > 0 &&
        now - data.started_at > (time_millis) options->exit_after_seconds * 1000) {
        int builds_executed, builds_completed;
        multiplayer_command_get_build_counts(&builds_executed, &builds_completed);
        session_log("TEST: time is up. tick %u, snapshot %u, %d snapshots sent, %d players",
            data.sim_tick, data.epoch, data.num_resyncs, multiplayer_session_num_players());
        session_log("TEST: the longest wait between two frames in the city was %d ms, %d waits were over a second",
            frame_gaps.longest_ms, frame_gaps.over_a_second);
        session_log("TEST: sent %d build orders and %d map turns. Of the %d build orders from all players, "
            "%d were carried out here", data.test.builds_sent, data.test.rotations_sent,
            builds_executed, builds_completed);
        session_log("TEST: opened %d advisor windows. %d previews or windows changed the city on their own",
            data.test.windows_opened, data.test.previews_changed_city);
        if (data.test.options.mouse_builds) {
            session_log("TEST: built %d times with the mouse (%d on top of animals), dropped %d drags when a window came up",
                data.test.mouse.builds, data.test.mouse.on_animals, data.test.mouse.dropped);
        }
        if (data.test.options.ui_clicks) {
            session_log("TEST: opened %d windows and clicked %d times in them, paused the game %d times and continued it %d times, gave money %d times",
                data.test.ui.sequences, data.test.ui.clicks, data.test.pauses, data.test.unpauses, data.test.gifts);
        }
        session_log("TEST: purses %d %d %d %d (%s %s %s %s), treasury %d, this computer is player %d",
            multiplayer_players_get(0)->purse, multiplayer_players_get(1)->purse, multiplayer_players_get(2)->purse,
            multiplayer_players_get(3)->purse,
            multiplayer_players_get(0)->present ? multiplayer_players_get(0)->name : "-",
            multiplayer_players_get(1)->present ? multiplayer_players_get(1)->name : "-",
            multiplayer_players_get(2)->present ? multiplayer_players_get(2)->name : "-",
            multiplayer_players_get(3)->present ? multiplayer_players_get(3)->name : "-",
            city_finance_treasury(), data.local_player);
        int town_people[MULTIPLAYER_SEATS];
        int town_buildings[MULTIPLAYER_SEATS];
        for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
            multiplayer_players_count_town(seat, &town_people[seat], &town_buildings[seat]);
        }
        session_log("TEST: towns people %d %d %d %d, buildings %d %d %d %d",
            town_people[0], town_people[1], town_people[2], town_people[3],
            town_buildings[0], town_buildings[1], town_buildings[2], town_buildings[3]);
        session_log("TEST: %d times this player was told that something belongs to another player. "
            "Orders that took a building from another player: %d",
            multiplayer_players_num_refusals(), data.test.owner_rule_broken);
        session_log("TEST: buildings of another player in the game that clear orders took away: %d",
            data.test.cleared_of_others);
        for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
            int available, employed, missing, lent, borrowed;
            city_labor_get_town_figures(seat, &available, &employed, &missing);
            city_labor_get_town_lending(seat, &lent, &borrowed);
            if (available || employed || missing) {
                session_log("TEST: workforce of town %d: %d workers, %d at work, %d missing, "
                    "%d work for other towns, %d of other towns work here", seat, available, employed, missing,
                    lent, borrowed);
            }
        }
        for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
            if (multiplayer_players_get(seat)->in_use) {
                int arrived, left;
                city_migration_get_test_totals(seat, &arrived, &left);
                session_log("TEST: town %d: mood %d, tax %d%%, wages %d, unemployment %d%%, migration %d%%, "
                    "%d people arrived, %d left", seat, city_sentiment_of_town(seat),
                    city_finance_tax_percentage_of_town(seat), city_labor_wages_of_town(seat),
                    city_labor_unemployment_percentage_of_town(seat), city_migration_percentage_of_town(seat),
                    arrived, left);
            }
        }
        session_log("TEST: the city as a whole: mood %d, tax %d%%, wages %d", city_sentiment_of_town(-1),
            city_finance_tax_percentage_of_town(-1), city_labor_wages_of_town(-1));
        for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
            if (multiplayer_players_get(seat)->in_use) {
                session_log("TEST: ratings of town %d: culture %d (temples cover %d%%, on the whole map %d%%), "
                    "prosperity %d, peace %d", seat, city_rating_culture_of_town(seat),
                    city_rating_religion_coverage_of_town(seat), city_rating_religion_coverage_of_town(-1),
                    city_rating_prosperity_of_town(seat), city_rating_peace_of_town(seat));
            }
        }
        session_log("TEST: ratings of the whole map: culture %d, prosperity %d, peace %d, favor %d",
            city_rating_culture(), city_rating_prosperity(), city_rating_peace(), city_rating_favor());
        int trip_figure, trip_building, recent_trips;
        int trips = figure_action_trips_outside_town(&trip_figure, &trip_building, &recent_trips);
        session_log("TEST: goods walkers on their way to another player's building: %d in all, %d in the last 500 "
            "ticks (last: walker type %d to building type %d)", trips, recent_trips, trip_figure, trip_building);
        log_water_supply("at the end");
        log_barracks();
        for (int i = 0; i < multiplayer_feed_num_lines() && i < 6; i++) {
            const multiplayer_feed_line *line = multiplayer_feed_line_at(i);
            char text[MULTIPLAYER_FEED_TEXT_MAX];
            int n = 0;
            for (; n < MULTIPLAYER_FEED_TEXT_MAX - 1 && line->text[n]; n++) {
                text[n] = line->text[n] < 127 ? (char) line->text[n] : '?';
            }
            text[n] = 0;
            session_log("TEST: line %d of the feed: kind %d, player %d, place %d: %s", i, (int) line->kind, line->player,
                line->grid_offset, text);
        }
        session_log("TEST: workforce of the whole map: %d at work, %d without work, %d missing",
            city_labor_workers_employed(), city_labor_workers_unemployed(), city_labor_workers_needed());
        int own_in, own_out, shared_in, shared_out;
        multiplayer_players_get_test_totals(&own_in, &own_out, &shared_in, &shared_out);
        {
            int trade_paid, trade_earned;
            multiplayer_players_get_trade_split_evenly(&trade_paid, &trade_earned);
            session_log("TEST: trade split evenly: imports cost %d, exports brought in %d", trade_paid, trade_earned);
        }
        session_log("TEST: money in ticks: single players earned %d and paid %d, shared by all: earned %d, paid %d",
            own_in, own_out, shared_in, shared_out);
        session_log("TEST: sent %d lend orders, %d legions are lent now. Said %d lines, the log here holds %d lines",
            data.test.lends_sent, multiplayer_players_num_lent_legions(), data.test.lines_said,
            multiplayer_feed_num_lines());
        data.test.options.exit_after_seconds = 0;
        system_exit();
    }
}

// --- public ---

void multiplayer_session_set_test_options(const multiplayer_session_test_options *options)
{
    data.test.options = *options;
}

static void start_common(multiplayer_role role, const char *player_name)
{
    data.role = role;
    data.local_player = 0;
    snprintf(data.player_name, sizeof(data.player_name), "%s", player_name && *player_name ? player_name : "Player");
    make_plain_text(data.player_name);
    data.have_state = 0;
    data.generation_synced = game_file_load_generation();
    data.epoch = 0;
    data.sim_tick = 0;
    data.authorized = 0;
    data.num_resyncs = 0;
    data.started_at = time_get_millis();
    waiting_lines.count = 0;
    multiplayer_feed_clear();
    data.mission_start_save_due = 0;
    data.briefing_due = 0;
    data.pending_snapshot.briefing = 0;
    data.mission_over = 0;
    set_waiting_reason(WAITING_FOR_NOTHING);
    queue_clear();
    if (data.test.options.log_file && !data.test.log) {
        data.test.log = fopen(data.test.options.log_file, "w");
    }
}

int multiplayer_session_host(int port, const char *player_name)
{
    return multiplayer_session_host_game(port, player_name, 0, 0);
}

int multiplayer_session_host_game(int port, const char *player_name, int with_room_code, const char *test_room_code)
{
    multiplayer_session_stop();
    multiplayer_listener *listener = multiplayer_socket_listen(port > 0 ? port : MULTIPLAYER_DEFAULT_PORT);
    if (!listener) {
        return 0;
    }
    memset(&data.host, 0, sizeof(data.host));
    data.host.listener = listener;
    start_common(MULTIPLAYER_ROLE_HOST, player_name);
    data.host.city_active = is_city_window();
    data.host.last_schedule = time_get_millis();
    session_log("hosting on port %d, version %s", port > 0 ? port : MULTIPLAYER_DEFAULT_PORT, system_version());
    if (with_room_code) {
        // Players can then also join over the internet, with a code instead of an address
        data.host.room = multiplayer_relay_open_room(ROOM_OPEN_TIMEOUT_MS, test_room_code, 0);
        if (data.host.room) {
            session_log("room code %s", multiplayer_relay_room_code(data.host.room));
        } else {
            session_log("no room code: the relay could not be reached");
        }
    }
    return 1;
}

const char *multiplayer_session_room_code(void)
{
    return data.role == MULTIPLAYER_ROLE_HOST && data.host.room ? multiplayer_relay_room_code(data.host.room) : "";
}

int multiplayer_session_room_is_waiting(void)
{
    return data.role == MULTIPLAYER_ROLE_HOST && data.host.room && data.host.room_is_lost;
}

multiplayer_relay_error multiplayer_session_join_error(void)
{
    return last_join_error;
}

int multiplayer_session_join(const char *address, int port, const char *player_name)
{
    multiplayer_session_stop();
    multiplayer_connection *connection = connect_to_host(address,
        port > 0 ? port : MULTIPLAYER_DEFAULT_PORT, CONNECT_TIMEOUT_MS);
    if (!connection) {
        return 0;
    }
    memset(&data.client, 0, sizeof(data.client));
    data.client.connection = connection;
    snprintf(data.client.address, sizeof(data.client.address), "%s", address);
    data.client.port = port > 0 ? port : MULTIPLAYER_DEFAULT_PORT;
    start_common(MULTIPLAYER_ROLE_CLIENT, player_name);
    client_send_hello();
    session_log("connected to %s, waiting for the host's city", multiplayer_socket_remote_address(connection));
    return 1;
}

void multiplayer_session_stop(void)
{
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
            if (data.host.peers[i].state != PEER_FREE) {
                multiplayer_socket_close(data.host.peers[i].connection);
            }
        }
        host_close_refused_connections(0, 1);
        for (int i = 0; i < MAX_WAITING_CONNECTIONS; i++) {
            multiplayer_socket_close(data.host.waiting[i].connection);
        }
        multiplayer_socket_close_listener(data.host.listener);
        multiplayer_relay_close_room(data.host.room);
        memset(&data.host, 0, sizeof(data.host));
    } else if (data.role == MULTIPLAYER_ROLE_CLIENT) {
        multiplayer_relay_forget_join_beside_game();
        multiplayer_socket_close(data.client.connection);
        memset(&data.client, 0, sizeof(data.client));
        config_clear_overrides();
        setting_clear_session_override();
    }
    if (data.role != MULTIPLAYER_ROLE_NONE) {
        session_log("session ended at tick %u", data.sim_tick);
    }
    data.role = MULTIPLAYER_ROLE_NONE;
    data.local_player = 0;
    data.have_state = 0;
    data.catching_up = 0;
    data.mission_over = 0;
    set_waiting_reason(WAITING_FOR_NOTHING);
    queue_clear();
    free(data.pending_snapshot.data);
    data.pending_snapshot.data = 0;
    if (data.test.log) {
        fclose(data.test.log);
        data.test.log = 0;
    }
}

int multiplayer_session_is_active(void)
{
    return data.role != MULTIPLAYER_ROLE_NONE;
}

int multiplayer_session_is_running_tick(void)
{
    return running_tick;
}

multiplayer_role multiplayer_session_role(void)
{
    return data.role;
}

multiplayer_status multiplayer_session_status(void)
{
    if (data.role == MULTIPLAYER_ROLE_NONE) {
        return MULTIPLAYER_STATUS_OFFLINE;
    }
    if (!data.have_state) {
        return data.role == MULTIPLAYER_ROLE_CLIENT ? MULTIPLAYER_STATUS_WAITING_FOR_HOST : MULTIPLAYER_STATUS_PLAYING;
    }
    return data.catching_up ? MULTIPLAYER_STATUS_CATCHING_UP : MULTIPLAYER_STATUS_PLAYING;
}

int multiplayer_session_local_player(void)
{
    return data.role == MULTIPLAYER_ROLE_NONE ? 0 : data.local_player;
}

int multiplayer_session_num_players(void)
{
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        return 1 + host_num_peers(PEER_JOINING);
    }
    return data.role == MULTIPLAYER_ROLE_CLIENT ? 2 : 1;
}

void multiplayer_session_submit_command(const multiplayer_command *command)
{
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        multiplayer_command copy = *command;
        copy.player = 0;
        host_log_command(&copy);
    } else if (data.role == MULTIPLAYER_ROLE_CLIENT && data.have_state) {
        static byte_writer writer;
        write_u32(&writer, data.epoch); // the city this order is for
        write_command(&writer, command);
        send_writer(data.client.connection, MSG_COMMAND_REQUEST, &writer);
    }
}

void multiplayer_session_on_main_menu(void)
{
    if (data.role == MULTIPLAYER_ROLE_CLIENT && data.have_state) {
        client_leave("returned to the main menu", 0);
    } else if (data.role == MULTIPLAYER_ROLE_HOST) {
        // Players who joined keep their connection and get the next city the host opens
        if (data.host.city_active) {
            for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
                if (data.host.peers[i].state == PEER_ACTIVE) {
                    multiplayer_socket_send(data.host.peers[i].connection, MSG_HOST_AWAY, 0, 0);
                }
            }
        }
        data.host.city_active = 0;
        data.have_state = 0;
        data.mission_over = 0;
        data.mission_start_save_due = 0;
        data.briefing_due = 0;
        queue_clear();
    }
}

int multiplayer_session_on_mission_end(int won)
{
    if (data.role == MULTIPLAYER_ROLE_NONE) {
        return 1;
    }
    if (!data.mission_over) {
        session_log("the mission was %s at tick %u: waiting for the host to decide what comes next",
            won ? "won" : "lost", data.sim_tick + 1);
    }
    data.mission_over = 1;
    data.mission_won = won ? 1 : 0;
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        return 1;
    }
    if (data.waiting_reason != (won ? WAITING_MISSION_WON : WAITING_MISSION_LOST)) {
        set_waiting_reason(won ? WAITING_MISSION_WON : WAITING_MISSION_LOST);
    }
    return 0;
}

void multiplayer_session_on_mission_start(void)
{
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        data.mission_start_save_due = 1;
        data.briefing_due = 1;
        data.briefing_generation = game_file_load_generation();
    }
}

void multiplayer_session_on_continue_governing(void)
{
    if (data.role != MULTIPLAYER_ROLE_HOST) {
        return;
    }
    // The choice changed the host's city only. Everybody gets that city and plays on from it.
    // While the host was the last to get to the end of the mission (reading an advisor, say), ticks
    // went on being allowed. They are not played out now, and orders given meanwhile run at once.
    session_log("the host chose to govern on, %u ticks that were allowed meanwhile are dropped",
        data.authorized - data.sim_tick);
    data.authorized = data.sim_tick;
    data.host.last_schedule = time_get_millis();
    for (int i = 0; i < data.queue.count; i++) {
        data.queue.items[i].exec_tick = data.sim_tick;
    }
    data.mission_over = 0;
    data.host.resync_needed = 1;
    for (int i = 1; i < MULTIPLAYER_MAX_PLAYERS; i++) {
        // They ended at the same tick as the host; the city they get now settles it either way
        data.host.peers[i].mission_over_reported = 0;
    }
}

void multiplayer_session_on_options_changed(void)
{
    if (data.role == MULTIPLAYER_ROLE_HOST && data.have_state && host_num_peers(PEER_JOINING)) {
        data.host.resync_needed = 1;
    }
}

void multiplayer_session_report_start_failure(int was_joining)
{
    show_notice_dialog(TR_MULTIPLAYER_NOTICE_NOT_JOINED, was_joining ?
        "Reason: no co-op game was found at that address." :
        "Reason: the network port is already in use.");
}

void multiplayer_session_update(void)
{
    time_millis now = time_get_millis();
    note_frame_gap(now);
    if (editor_is_active()) {
        session_log("the map editor cannot be used in a co-op game");
        multiplayer_session_stop();
        return;
    }
    if (data.have_state && building_construction_in_progress() && !is_city_window()) {
        // A message or an advisor came up while the player was dragging out a construction. The mouse
        // button is let go of in that window, so the drag would stay open, and with it this computer
        // would run no ticks until the player happens to click on the map again.
        building_construction_cancel();
    }
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        host_update(now);
    } else {
        client_update(now);
    }
    if (data.role == MULTIPLAYER_ROLE_NONE) {
        return;
    }
    post_city_notices();
    run_simulation();
    if (data.role == MULTIPLAYER_ROLE_NONE) {
        return;
    }
    if (data.have_state && (window_is(WINDOW_BUILDING_INFO) || window_is(WINDOW_MULTIPLAYER_CHAT))) {
        // The city is seen running behind a building's window and behind the chat line, as it runs
        // for the other players. Without this the picture behind them only changed once a game day,
        // which looked like a game that had all but stopped.
        window_request_refresh();
    }
    // The city ran on under an open building window: what the window shows may be gone
    window_building_info_close_if_outdated();
    announce_mission_over();
    run_test_hooks(now);
    // Send what this frame produced right away instead of with the next frame
    if (data.role == MULTIPLAYER_ROLE_HOST) {
        host_flush();
    } else if (data.role == MULTIPLAYER_ROLE_CLIENT) {
        multiplayer_socket_update(data.client.connection);
    }
}
