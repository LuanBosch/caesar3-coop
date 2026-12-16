#include "update.h"

#include "core/log.h"
#include "multiplayer/relay.h"
#include "multiplayer/release.h"
#include "platform/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Where the releases are. The last part of the address is the name of a file of the newest release.
#define DEFAULT_URL "https://github.com/LuanBosch/caesar3-coop/releases/latest/download/"
#define DOWNLOAD_PAGE "https://github.com/LuanBosch/caesar3-coop/releases/latest"
#define MANIFEST_NAME "version.txt"

// Lets a release script make sure that a program really is the release it is about to publish it as
#define RELEASE_TEXT_2(number) "coop release number " #number
#define RELEASE_TEXT_1(number) RELEASE_TEXT_2(number)
static const char *const RELEASE_MARKER = RELEASE_TEXT_1(COOP_RELEASE);

#if defined(_WIN32)
#define PLATFORM_KEY "windows"
#define HAS_PROCESSES
#define SEPARATOR "\\"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__) && !defined(__IOS__)
#define PLATFORM_KEY "mac"
#define HAS_PROCESSES
#define SEPARATOR "/"
#elif defined(__linux__) && !defined(__ANDROID__)
// The check works, but there is no package to install: Linux players build the program themselves
#define PLATFORM_KEY "linux"
#define HAS_PROCESSES
#define SEPARATOR "/"
#else
#define PLATFORM_KEY ""
#define SEPARATOR "/"
#endif

#ifdef _WIN32
#define SUFFIX_PROGRAM ".exe"
#else
#define SUFFIX_PROGRAM ""
#endif

#if defined(HAS_PROCESSES) && !defined(_WIN32)
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

#define PATH_SIZE 1024
#define URL_SIZE 512
#define NAME_SIZE 64
#define MANIFEST_SIZE 4096
#define MAX_ARGS 24
#define SCRIPT_SIZE 8192

typedef struct {
    int running;
#ifdef _WIN32
    HANDLE handle;
#elif defined(HAS_PROCESSES)
    pid_t pid;
#endif
} child_process;

static struct {
    multiplayer_update_state state;
    int configured;
    int disabled;
    int no_restart;
    int check_answered;
    int newest_release;
    long long archive_size;
    char archive_name[NAME_SIZE];
    char url[URL_SIZE];
    char work_dir[PATH_SIZE];      // ends with a separator
    char manifest_file[PATH_SIZE];
    char part_file[PATH_SIZE];     // the download while it is on its way
    char archive_file[PATH_SIZE];  // the download once it is complete
    int argc;
    char **argv;
    child_process child;
} data;

// --- small helpers that work the same on every computer ---

static int join(char *out, size_t size, const char *first, const char *second)
{
    int length = snprintf(out, size, "%s%s", first, second);
    return length > 0 && (size_t) length < size;
}

static int append(char *out, size_t size, size_t *length, const char *text)
{
    size_t text_length = strlen(text);
    if (*length + text_length + 1 > size) {
        return 0;
    }
    memcpy(out + *length, text, text_length + 1);
    *length += text_length;
    return 1;
}

static void without_trailing_separator(char *path)
{
    size_t length = strlen(path);
    while (length > 1 && (path[length - 1] == '/' || path[length - 1] == '\\')) {
        path[--length] = 0;
    }
}

#ifdef _WIN32

static wchar_t *to_wide(const char *text)
{
    int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, 0, 0);
    if (size <= 0) {
        return 0;
    }
    wchar_t *wide = malloc(sizeof(wchar_t) * (size_t) size);
    if (wide) {
        MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, size);
    }
    return wide;
}

static FILE *open_file(const char *path, const char *mode)
{
    wchar_t *wide_path = to_wide(path);
    wchar_t *wide_mode = to_wide(mode);
    FILE *fp = wide_path && wide_mode ? _wfopen(wide_path, wide_mode) : 0;
    free(wide_path);
    free(wide_mode);
    return fp;
}

static long long file_size(const char *path)
{
    wchar_t *wide = to_wide(path);
    WIN32_FILE_ATTRIBUTE_DATA info;
    long long size = -1;
    if (wide && GetFileAttributesExW(wide, GetFileExInfoStandard, &info)) {
        size = ((long long) info.nFileSizeHigh << 32) | (long long) info.nFileSizeLow;
    }
    free(wide);
    return size;
}

static void delete_file(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide) {
        DeleteFileW(wide);
    }
    free(wide);
}

static int move_file(const char *from, const char *to)
{
    wchar_t *wide_from = to_wide(from);
    wchar_t *wide_to = to_wide(to);
    int ok = wide_from && wide_to && MoveFileExW(wide_from, wide_to, MOVEFILE_REPLACE_EXISTING);
    free(wide_from);
    free(wide_to);
    return ok;
}

static void make_directory(const char *path)
{
    wchar_t *wide = to_wide(path);
    if (wide) {
        CreateDirectoryW(wide, 0);
    }
    free(wide);
}

static void wait_ms(int ms)
{
    Sleep((DWORD) ms);
}

static int system_program(char *out, size_t size, const char *name)
{
    wchar_t wide[MAX_PATH];
    UINT length = GetSystemDirectoryW(wide, MAX_PATH);
    if (!length || length >= MAX_PATH) {
        return 0;
    }
    char directory[PATH_SIZE];
    if (!WideCharToMultiByte(CP_UTF8, 0, wide, -1, directory, sizeof(directory), 0, 0)) {
        return 0;
    }
    int written = snprintf(out, size, "%s\\%s", directory, name);
    return written > 0 && (size_t) written < size && file_size(out) > 0;
}

// One argument in the form in which a Windows program takes its command line apart again
static int append_windows_argument(char *out, size_t size, size_t *length, const char *argument)
{
    if (!append(out, size, length, *length ? " \"" : "\"")) {
        return 0;
    }
    int backslashes = 0;
    for (const char *c = argument; ; c++) {
        if (*c == '\\') {
            backslashes++;
            continue;
        }
        // Backslashes only need doubling in front of a quote, and the argument ends with one
        int needed = (*c == '"' || !*c) ? backslashes * 2 : backslashes;
        for (int i = 0; i < needed; i++) {
            if (!append(out, size, length, "\\")) {
                return 0;
            }
        }
        backslashes = 0;
        if (!*c) {
            break;
        }
        char text[3] = { *c, 0, 0 };
        if (*c == '"') {
            text[0] = '\\';
            text[1] = '"';
        }
        if (!append(out, size, length, text)) {
            return 0;
        }
    }
    return append(out, size, length, "\"");
}

static int start_command_line(child_process *child, const char *program, const char *command_line, int own_console)
{
    wchar_t *wide_program = to_wide(program);
    wchar_t *wide_command = to_wide(command_line);
    STARTUPINFOW startup;
    PROCESS_INFORMATION process;
    memset(&startup, 0, sizeof(startup));
    startup.cb = sizeof(startup);
    int ok = 0;
    if (wide_program && wide_command) {
        ok = CreateProcessW(wide_program, wide_command, 0, 0, FALSE,
            own_console ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW, 0, 0, &startup, &process);
    }
    free(wide_program);
    free(wide_command);
    if (!ok) {
        return 0;
    }
    CloseHandle(process.hThread);
    child->handle = process.hProcess;
    child->running = 1;
    return 1;
}

static int start_program(child_process *child, const char *const *arguments)
{
    char command_line[SCRIPT_SIZE];
    size_t length = 0;
    command_line[0] = 0;
    for (int i = 0; arguments[i]; i++) {
        if (!append_windows_argument(command_line, sizeof(command_line), &length, arguments[i])) {
            return 0;
        }
    }
    return start_command_line(child, arguments[0], command_line, 0);
}

// Returns 1 once the program has ended
static int has_ended(child_process *child, int *exit_code)
{
    if (!child->running) {
        return 1;
    }
    if (WaitForSingleObject(child->handle, 0) != WAIT_OBJECT_0) {
        return 0;
    }
    DWORD code = 1;
    GetExitCodeProcess(child->handle, &code);
    CloseHandle(child->handle);
    child->running = 0;
    *exit_code = (int) code;
    return 1;
}

static void stop_program(child_process *child)
{
    if (child->running) {
        TerminateProcess(child->handle, 1);
        WaitForSingleObject(child->handle, 2000);
        CloseHandle(child->handle);
        child->running = 0;
    }
}

#elif defined(HAS_PROCESSES)

static FILE *open_file(const char *path, const char *mode)
{
    return fopen(path, mode);
}

static long long file_size(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 ? (long long) info.st_size : -1;
}

static void delete_file(const char *path)
{
    unlink(path);
}

static int move_file(const char *from, const char *to)
{
    return rename(from, to) == 0;
}

static void make_directory(const char *path)
{
    mkdir(path, 0700);
}

static void wait_ms(int ms)
{
    struct timespec t;
    t.tv_sec = ms / 1000;
    t.tv_nsec = (long) (ms % 1000) * 1000000L;
    nanosleep(&t, 0);
}

static int system_program(char *out, size_t size, const char *name)
{
    static const char *const PLACES[] = { "/usr/bin/", "/bin/", "/usr/local/bin/", "/opt/homebrew/bin/" };
    for (size_t i = 0; i < sizeof(PLACES) / sizeof(PLACES[0]); i++) {
        if (join(out, size, PLACES[i], name) && access(out, X_OK) == 0) {
            return 1;
        }
    }
    return 0;
}

// on_its_own: the program keeps running after this one has closed, and shares nothing with it
static int start_program_as(child_process *child, const char *const *arguments, int on_its_own)
{
    pid_t pid = fork();
    if (pid < 0) {
        return 0;
    }
    if (pid == 0) {
        if (on_its_own) {
            setsid();
        }
        // The game's own files and network connections are none of the other program's business
        for (int fd = 3; fd < 1024; fd++) {
            close(fd);
        }
        // Between fork and exec only plain system calls are safe in a program with several threads
        int nothing = open("/dev/null", O_RDWR);
        if (nothing >= 0) {
            dup2(nothing, 0);
            dup2(nothing, 1);
            if (nothing > 2) {
                close(nothing);
            }
        }
        execv(arguments[0], (char *const *) arguments);
        _exit(127);
    }
    child->pid = pid;
    child->running = 1;
    return 1;
}

static int start_program(child_process *child, const char *const *arguments)
{
    return start_program_as(child, arguments, 0);
}

static int has_ended(child_process *child, int *exit_code)
{
    if (!child->running) {
        return 1;
    }
    int status = 0;
    pid_t result = waitpid(child->pid, &status, WNOHANG);
    if (result == 0 || (result < 0 && errno == EINTR)) {
        return 0;
    }
    child->running = 0;
    *exit_code = result == child->pid && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    return 1;
}

static void stop_program(child_process *child)
{
    if (child->running) {
        kill(child->pid, SIGTERM);
        waitpid(child->pid, 0, 0);
        child->running = 0;
    }
}

#endif // processes

#ifdef HAS_PROCESSES

// --- the answer of the download place ---

static int is_plain_file_name(const char *name)
{
    if (!*name || strlen(name) >= NAME_SIZE || name[0] == '.') {
        return 0;
    }
    for (const char *c = name; *c; c++) {
        int ok = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') ||
            *c == '.' || *c == '-' || *c == '_';
        if (!ok) {
            return 0;
        }
    }
    return 1;
}

// The file is a few lines of "key=value". Anything else, such as the sign-in page of a hotel network, has
// no line that starts with "release=" and counts as no answer.
static int read_manifest(void)
{
    FILE *fp = open_file(data.manifest_file, "rb");
    if (!fp) {
        return 0;
    }
    char text[MANIFEST_SIZE];
    size_t size = fread(text, 1, sizeof(text) - 1, fp);
    fclose(fp);
    text[size] = 0;

    int release = 0;
    long long archive_size = 0;
    char archive_name[NAME_SIZE] = "";
    const char *name_key = PLATFORM_KEY "=";
    const char *size_key = PLATFORM_KEY "_size=";
    char *line = text;
    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) {
            *next++ = 0;
        }
        size_t length = strlen(line);
        while (length && (line[length - 1] == '\r' || line[length - 1] == ' ' || line[length - 1] == '\t')) {
            line[--length] = 0;
        }
        if (strncmp(line, "release=", 8) == 0) {
            release = (int) strtol(line + 8, 0, 10);
        } else if (strncmp(line, size_key, strlen(size_key)) == 0) {
            archive_size = strtoll(line + strlen(size_key), 0, 10);
        } else if (strncmp(line, name_key, strlen(name_key)) == 0 && is_plain_file_name(line + strlen(name_key))) {
            snprintf(archive_name, sizeof(archive_name), "%s", line + strlen(name_key));
        } else if (strncmp(line, "relay=", 6) == 0) {
            // Where the relay for room codes is now, if it has moved
            multiplayer_relay_set_announced_url(line + 6);
        }
        line = next;
    }
    if (release <= 0) {
        return 0;
    }
    data.check_answered = 1;
    if (release > COOP_RELEASE && *archive_name) {
        data.newest_release = release;
        data.archive_size = archive_size > 0 ? archive_size : 0;
        snprintf(data.archive_name, sizeof(data.archive_name), "%s", archive_name);
    }
    return 1;
}

static int fetch(const char *name, const char *target, const char *connect_seconds, const char *total_seconds)
{
    char curl[PATH_SIZE];
    char address[URL_SIZE + NAME_SIZE];
    if (!system_program(curl, sizeof(curl), "curl" SUFFIX_PROGRAM) || !join(address, sizeof(address), data.url, name)) {
        return 0;
    }
    delete_file(target);
    const char *const arguments[] = {
        curl, "--fail", "--silent", "--show-error", "--location",
        "--connect-timeout", connect_seconds, "--max-time", total_seconds,
        "--output", target, address, 0
    };
    return start_program(&data.child, arguments);
}

#endif // HAS_PROCESSES

void multiplayer_update_configure(const multiplayer_update_options *options)
{
    memset(&data, 0, sizeof(data));
    data.state = MULTIPLAYER_UPDATE_IDLE;
    data.disabled = options->disabled;
    data.no_restart = options->no_restart;
    data.argc = options->argc;
    data.argv = options->argv;
    const char *url = options->url && *options->url ? options->url : DEFAULT_URL;
    size_t length = strlen(url);
    int ok = join(data.url, sizeof(data.url) - 1, url, length && url[length - 1] == '/' ? "" : "/");
    const char *pref = platform_get_pref_path();
    ok = ok && pref && *pref && *PLATFORM_KEY;
    ok = ok && join(data.work_dir, sizeof(data.work_dir), pref, "coop-update" SEPARATOR);
    ok = ok && join(data.manifest_file, sizeof(data.manifest_file), data.work_dir, MANIFEST_NAME);
    ok = ok && join(data.part_file, sizeof(data.part_file), data.work_dir, "update.zip.part");
    ok = ok && join(data.archive_file, sizeof(data.archive_file), data.work_dir, "update.zip");
    data.configured = ok;
}

multiplayer_update_state multiplayer_update_get_state(void)
{
    return data.state;
}

int multiplayer_update_check_was_answered(void)
{
    return data.check_answered;
}

int multiplayer_update_this_release(void)
{
    return COOP_RELEASE;
}

int multiplayer_update_newest_release(void)
{
    return data.newest_release;
}

#ifdef HAS_PROCESSES

void multiplayer_update_start_check(void)
{
    if (!data.configured || data.disabled || data.state != MULTIPLAYER_UPDATE_IDLE) {
        return;
    }
    char folder[PATH_SIZE];
    snprintf(folder, sizeof(folder), "%s", data.work_dir);
    without_trailing_separator(folder);
    make_directory(folder);
    data.check_answered = 0;
    data.newest_release = 0;
    if (fetch(MANIFEST_NAME, data.manifest_file, "6", "20")) {
        data.state = MULTIPLAYER_UPDATE_CHECKING;
    } else {
        data.state = MULTIPLAYER_UPDATE_NONE;
    }
}

multiplayer_update_state multiplayer_update_poll(void)
{
    int exit_code = 0;
    if (data.state == MULTIPLAYER_UPDATE_CHECKING && has_ended(&data.child, &exit_code)) {
        data.state = MULTIPLAYER_UPDATE_NONE;
        if (exit_code == 0 && read_manifest() && data.newest_release) {
            data.state = MULTIPLAYER_UPDATE_AVAILABLE;
            log_info("Co-op update: a newer release exists, number", 0, data.newest_release);
        }
        delete_file(data.manifest_file);
    } else if (data.state == MULTIPLAYER_UPDATE_DOWNLOADING && has_ended(&data.child, &exit_code)) {
        long long size = file_size(data.part_file);
        if (exit_code == 0 && size > 0 && (!data.archive_size || size == data.archive_size) &&
            move_file(data.part_file, data.archive_file)) {
            data.state = MULTIPLAYER_UPDATE_READY;
        } else {
            log_error("Co-op update: the download failed, curl said", 0, exit_code);
            delete_file(data.part_file);
            data.state = MULTIPLAYER_UPDATE_FAILED;
        }
    }
    return data.state;
}

void multiplayer_update_start_download(void)
{
    if (data.state != MULTIPLAYER_UPDATE_AVAILABLE && data.state != MULTIPLAYER_UPDATE_FAILED) {
        return;
    }
    delete_file(data.archive_file);
    // A release is some tens of megabytes: a quarter of an hour is enough on a slow line
    if (fetch(data.archive_name, data.part_file, "10", "900")) {
        data.state = MULTIPLAYER_UPDATE_DOWNLOADING;
    } else {
        data.state = MULTIPLAYER_UPDATE_FAILED;
    }
}

void multiplayer_update_cancel_download(void)
{
    if (data.state == MULTIPLAYER_UPDATE_DOWNLOADING) {
        stop_program(&data.child);
        delete_file(data.part_file);
        data.state = MULTIPLAYER_UPDATE_AVAILABLE;
    }
}

void multiplayer_update_get_progress(int *done_kb, int *total_kb)
{
    long long done = 0;
    if (data.state == MULTIPLAYER_UPDATE_DOWNLOADING) {
        done = file_size(data.part_file);
    } else if (data.state == MULTIPLAYER_UPDATE_READY) {
        done = file_size(data.archive_file);
    }
    *done_kb = done > 0 ? (int) (done / 1024) : 0;
    *total_kb = (int) (data.archive_size / 1024);
}

// --- putting the new release in place of this program ---

// The arguments of this run that the new program gets as well. The ones that only steer the updater stay behind.
static int restart_arguments(const char **arguments, int max)
{
    int count = 0;
    for (int i = 1; i < data.argc && count < max; i++) {
        const char *argument = data.argv[i];
        if (strcmp(argument, "--coop-update-install") == 0 || strcmp(argument, "--coop-update-check") == 0 ||
            strcmp(argument, "--coop-update-auto") == 0 || strcmp(argument, "--coop-update-no-restart") == 0) {
            continue;
        }
        arguments[count++] = argument;
    }
    return count;
}

#ifdef _WIN32

static int program_folder(char *out, size_t size)
{
    const char *base = platform_get_base_path();
    if (!base || !*base || !join(out, size, base, "")) {
        return 0;
    }
    without_trailing_separator(out);
    return 1;
}

int multiplayer_update_can_install_here(void)
{
    char folder[PATH_SIZE];
    char probe[PATH_SIZE];
    char tool[PATH_SIZE];
    if (!data.configured || !program_folder(folder, sizeof(folder)) ||
        !join(probe, sizeof(probe), folder, "\\coop-update-test.tmp")) {
        return 0;
    }
    // The installer needs these two programs of Windows 10 and 11
    if (!system_program(tool, sizeof(tool), "tar.exe") || !system_program(tool, sizeof(tool), "robocopy.exe")) {
        return 0;
    }
    FILE *fp = open_file(probe, "wb");
    if (!fp) {
        return 0;
    }
    fclose(fp);
    delete_file(probe);
    return 1;
}

// Text inside a batch file: a percent sign would start a variable
static int append_batch_text(char *out, size_t size, size_t *length, const char *text)
{
    for (const char *c = text; *c; c++) {
        char piece[3] = { *c, 0, 0 };
        if (*c == '%') {
            piece[1] = '%';
        }
        if (!append(out, size, length, piece)) {
            return 0;
        }
    }
    return 1;
}

static int write_installer(const char *script_file, const char *folder)
{
    char work[PATH_SIZE];
    snprintf(work, sizeof(work), "%s", data.work_dir);
    without_trailing_separator(work);

    char start_line[SCRIPT_SIZE / 2];
    size_t start_length = 0;
    start_line[0] = 0;
    const char *arguments[MAX_ARGS];
    int num_arguments = restart_arguments(arguments, MAX_ARGS);
    for (int i = 0; i < num_arguments; i++) {
        // A quote inside an argument cannot be passed on through a batch file: such a run starts without it
        if (strchr(arguments[i], '"')) {
            continue;
        }
        if (!append(start_line, sizeof(start_line), &start_length, " \"") ||
            !append_batch_text(start_line, sizeof(start_line), &start_length, arguments[i]) ||
            !append(start_line, sizeof(start_line), &start_length, "\"")) {
            return 0;
        }
    }

    char script[SCRIPT_SIZE];
    size_t length = 0;
    script[0] = 0;
    char release[16];
    snprintf(release, sizeof(release), "%d", data.newest_release);
    int ok = 1;
    // The folders can have letters outside the English alphabet: the file is read as UTF-8 from line 2 on
    ok = ok && append(script, sizeof(script), &length, "@chcp 65001 >nul\r\n@echo off\r\nsetlocal\r\n");
    ok = ok && append(script, sizeof(script), &length, "title Caesar 3 Co-op update\r\n");
    ok = ok && append(script, sizeof(script), &length, "set \"TARGET=");
    ok = ok && append_batch_text(script, sizeof(script), &length, folder);
    ok = ok && append(script, sizeof(script), &length, "\"\r\nset \"WORK=");
    ok = ok && append_batch_text(script, sizeof(script), &length, work);
    ok = ok && append(script, sizeof(script), &length, "\"\r\nset \"SYS=%SystemRoot%\\System32\"\r\n");
    ok = ok && append(script, sizeof(script), &length, "echo.\r\necho   Updating Caesar 3 Co-op to version ");
    ok = ok && append(script, sizeof(script), &length, release);
    ok = ok && append(script, sizeof(script), &length, ".\r\n");
    ok = ok && append(script, sizeof(script), &length, data.no_restart ?
        "echo   Please wait...\r\necho.\r\n" :
        "echo   Please wait, the game starts again by itself...\r\necho.\r\n");
    // The program file can only be written once the game has closed
    ok = ok && append(script, sizeof(script), &length,
        "set /a TRIES=0\r\n"
        ":wait\r\n"
        "2>nul ( >>\"%TARGET%\\augustus.exe\" (call ) ) && goto closed\r\n"
        "set /a TRIES+=1\r\n"
        "if %TRIES% GEQ 60 goto failed\r\n"
        "\"%SYS%\\ping.exe\" -n 2 127.0.0.1 >nul\r\n"
        "goto wait\r\n"
        ":closed\r\n"
        "if exist \"%WORK%\\new\" rmdir /s /q \"%WORK%\\new\"\r\n"
        "mkdir \"%WORK%\\new\"\r\n"
        "\"%SYS%\\tar.exe\" -xf \"%WORK%\\update.zip\" -C \"%WORK%\\new\"\r\n"
        "if errorlevel 1 goto failed\r\n"
        "if not exist \"%WORK%\\new\\augustus.exe\" goto failed\r\n"
        "\"%SYS%\\robocopy.exe\" \"%WORK%\\new\" \"%TARGET%\" /E /R:3 /W:1 /NFL /NDL /NJH /NJS /NP >nul\r\n"
        "if errorlevel 8 goto failed\r\n"
        "rmdir /s /q \"%WORK%\\new\"\r\n"
        "del \"%WORK%\\update.zip\"\r\n"
        "echo installed> \"%WORK%\\result.txt\"\r\n");
    if (!data.no_restart) {
        ok = ok && append(script, sizeof(script), &length, "start \"\" /D \"%TARGET%\" \"%TARGET%\\augustus.exe\"");
        ok = ok && append(script, sizeof(script), &length, start_line);
        ok = ok && append(script, sizeof(script), &length, "\r\n");
    }
    ok = ok && append(script, sizeof(script), &length,
        "exit /b 0\r\n"
        ":failed\r\n"
        "echo failed> \"%WORK%\\result.txt\"\r\n"
        "echo   The update could not be installed. Your game is as it was.\r\n");
    if (!data.no_restart) {
        ok = ok && append(script, sizeof(script), &length,
            "start \"\" /D \"%TARGET%\" \"%TARGET%\\augustus.exe\" --coop-no-update");
        ok = ok && append(script, sizeof(script), &length, start_line);
        ok = ok && append(script, sizeof(script), &length, "\r\n");
    }
    ok = ok && append(script, sizeof(script), &length, "\"%SYS%\\ping.exe\" -n 9 127.0.0.1 >nul\r\nexit /b 1\r\n");
    if (!ok) {
        return 0;
    }
    FILE *fp = open_file(script_file, "wb");
    if (!fp) {
        return 0;
    }
    size_t written = fwrite(script, 1, length, fp);
    fclose(fp);
    return written == length;
}

int multiplayer_update_install(void)
{
    char folder[PATH_SIZE];
    char script_file[PATH_SIZE];
    char result_file[PATH_SIZE];
    char shell[PATH_SIZE];
    char command_line[PATH_SIZE * 2];
    if (data.state != MULTIPLAYER_UPDATE_READY || !program_folder(folder, sizeof(folder)) ||
        !join(script_file, sizeof(script_file), data.work_dir, "install.cmd") ||
        !join(result_file, sizeof(result_file), data.work_dir, "result.txt") ||
        !system_program(shell, sizeof(shell), "cmd.exe") || !write_installer(script_file, folder)) {
        return 0;
    }
    delete_file(result_file);
    // With /s the command processor takes what is between the outer quotes as it is
    int length = snprintf(command_line, sizeof(command_line), "\"%s\" /s /c \"\"%s\"\"", shell, script_file);
    if (length <= 0 || (size_t) length >= sizeof(command_line)) {
        return 0;
    }
    child_process installer;
    if (!start_command_line(&installer, shell, command_line, 1)) {
        return 0;
    }
    CloseHandle(installer.handle);
    log_info("Co-op update: the installer runs, closing for release", 0, data.newest_release);
    return 1;
}

void multiplayer_update_open_download_page(void)
{
    // Asking the file manager to open an address opens it in the web browser
    char explorer[PATH_SIZE];
    wchar_t wide[MAX_PATH];
    UINT length = GetWindowsDirectoryW(wide, MAX_PATH);
    if (!length || length >= MAX_PATH ||
        !WideCharToMultiByte(CP_UTF8, 0, wide, -1, explorer, sizeof(explorer) - 16, 0, 0)) {
        return;
    }
    strcat(explorer, "\\explorer.exe");
    const char *const arguments[] = { explorer, DOWNLOAD_PAGE, 0 };
    child_process browser;
    if (start_program(&browser, arguments)) {
        CloseHandle(browser.handle);
    }
}

#elif defined(__APPLE__)

// The folder of the app, such as /Applications/augustus.app
static int app_folder(char *out, size_t size)
{
    const char *base = platform_get_base_path();
    if (!base || !join(out, size, base, "")) {
        return 0;
    }
    char *end = strstr(out, ".app/");
    if (!end) {
        return 0;
    }
    end[4] = 0;
    return 1;
}

int multiplayer_update_can_install_here(void)
{
    char app[PATH_SIZE];
    char parent[PATH_SIZE];
    if (!data.configured || !app_folder(app, sizeof(app))) {
        return 0;
    }
    // An app that was opened straight from the Downloads folder runs from a hidden read-only copy,
    // and one that was opened from the disk image sits on a read-only disk
    if (strstr(app, "/AppTranslocation/") || strncmp(app, "/Volumes/", 9) == 0) {
        return 0;
    }
    snprintf(parent, sizeof(parent), "%s", app);
    char *slash = strrchr(parent, '/');
    if (!slash || slash == parent) {
        return 0;
    }
    *slash = 0;
    return access(parent, W_OK) == 0 && access(app, W_OK) == 0 && access("/usr/bin/ditto", X_OK) == 0;
}

// Text between single quotes in a shell script
static int append_shell_text(char *out, size_t size, size_t *length, const char *text)
{
    if (!append(out, size, length, "'")) {
        return 0;
    }
    for (const char *c = text; *c; c++) {
        char piece[2] = { *c, 0 };
        if (!append(out, size, length, *c == '\'' ? "'\\''" : piece)) {
            return 0;
        }
    }
    return append(out, size, length, "'");
}

static int write_installer(const char *script_file, const char *app)
{
    char work[PATH_SIZE];
    snprintf(work, sizeof(work), "%s", data.work_dir);
    without_trailing_separator(work);

    char start_arguments[SCRIPT_SIZE / 2];
    size_t start_length = 0;
    start_arguments[0] = 0;
    const char *arguments[MAX_ARGS];
    int num_arguments = restart_arguments(arguments, MAX_ARGS);
    for (int i = 0; i < num_arguments; i++) {
        if (!append(start_arguments, sizeof(start_arguments), &start_length, " ") ||
            !append_shell_text(start_arguments, sizeof(start_arguments), &start_length, arguments[i])) {
            return 0;
        }
    }

    char script[SCRIPT_SIZE];
    size_t length = 0;
    script[0] = 0;
    char number[32];
    int ok = 1;
    ok = ok && append(script, sizeof(script), &length,
        "#!/bin/sh\n# Puts a downloaded release of Caesar 3 Co-op in place of the app and starts it again.\nWORK=");
    ok = ok && append_shell_text(script, sizeof(script), &length, work);
    ok = ok && append(script, sizeof(script), &length, "\nAPP=");
    ok = ok && append_shell_text(script, sizeof(script), &length, app);
    snprintf(number, sizeof(number), "%ld", (long) getpid());
    ok = ok && append(script, sizeof(script), &length, "\nGAME=");
    ok = ok && append(script, sizeof(script), &length, number);
    ok = ok && append(script, sizeof(script), &length, data.no_restart ? "\nRESTART=0\n" : "\nRESTART=1\n");
    ok = ok && append(script, sizeof(script), &length,
        "exec >\"$WORK/install.log\" 2>&1\n"
        "start_game() {\n"
        "    if [ \"$RESTART\" = 1 ]; then /usr/bin/open -n \"$APP\" --args \"$@\"; fi\n"
        "}\n"
        "fail() {\n"
        "    echo \"failed: $1\"\n"
        "    echo failed > \"$WORK/result.txt\"\n"
        "    start_game --coop-no-update");
    ok = ok && append(script, sizeof(script), &length, start_arguments);
    ok = ok && append(script, sizeof(script), &length,
        "\n"
        "    exit 1\n"
        "}\n"
        // The app can only be replaced once the game has closed
        "tries=0\n"
        "while kill -0 \"$GAME\" 2>/dev/null; do\n"
        "    tries=$((tries + 1))\n"
        "    [ $tries -gt 300 ] && fail 'the game did not close'\n"
        "    sleep 0.2\n"
        "done\n"
        "rm -rf \"$WORK/new\"\n"
        "mkdir -p \"$WORK/new\" || fail 'no room to unpack'\n"
        "/usr/bin/ditto -x -k \"$WORK/update.zip\" \"$WORK/new\" || fail 'the download could not be unpacked'\n"
        "[ -x \"$WORK/new/augustus.app/Contents/MacOS/augustus\" ] || fail 'the download holds no app'\n"
        "/usr/bin/xattr -dr com.apple.quarantine \"$WORK/new/augustus.app\" 2>/dev/null\n"
        "rm -rf \"$APP.old\"\n"
        "mv \"$APP\" \"$APP.old\" || fail 'the app could not be moved aside'\n"
        "if ! mv \"$WORK/new/augustus.app\" \"$APP\"; then\n"
        "    mv \"$APP.old\" \"$APP\"\n"
        "    fail 'the new app could not be put in place'\n"
        "fi\n"
        "rm -rf \"$APP.old\" \"$WORK/new\" \"$WORK/update.zip\"\n"
        "echo installed > \"$WORK/result.txt\"\n"
        "echo installed\n"
        "start_game");
    ok = ok && append(script, sizeof(script), &length, start_arguments);
    ok = ok && append(script, sizeof(script), &length, "\nexit 0\n");
    if (!ok) {
        return 0;
    }
    FILE *fp = open_file(script_file, "wb");
    if (!fp) {
        return 0;
    }
    size_t written = fwrite(script, 1, length, fp);
    fclose(fp);
    return written == length;
}

int multiplayer_update_install(void)
{
    char app[PATH_SIZE];
    char script_file[PATH_SIZE];
    char result_file[PATH_SIZE];
    if (data.state != MULTIPLAYER_UPDATE_READY || !app_folder(app, sizeof(app)) ||
        !join(script_file, sizeof(script_file), data.work_dir, "install.sh") ||
        !join(result_file, sizeof(result_file), data.work_dir, "result.txt") ||
        !write_installer(script_file, app)) {
        return 0;
    }
    delete_file(result_file);
    const char *const arguments[] = { "/bin/sh", script_file, 0 };
    child_process installer;
    if (!start_program_as(&installer, arguments, 1)) {
        return 0;
    }
    log_info("Co-op update: the installer runs, closing for release", 0, data.newest_release);
    return 1;
}

void multiplayer_update_open_download_page(void)
{
    const char *const arguments[] = { "/usr/bin/open", DOWNLOAD_PAGE, 0 };
    child_process browser;
    start_program_as(&browser, arguments, 1);
}

#else // Linux

int multiplayer_update_can_install_here(void)
{
    return 0;
}

int multiplayer_update_install(void)
{
    return 0;
}

void multiplayer_update_open_download_page(void)
{
    char program[PATH_SIZE];
    if (system_program(program, sizeof(program), "xdg-open")) {
        const char *const arguments[] = { program, DOWNLOAD_PAGE, 0 };
        child_process browser;
        start_program_as(&browser, arguments, 1);
    }
}

#endif

int multiplayer_update_run_without_window(int install)
{
    // Handing the text to the log keeps it in the program in one piece, for the release script to find
    log_info("Co-op update: this program is", RELEASE_MARKER, 0);
    log_info("Co-op update: asking", data.url, 0);
    if (!data.configured) {
        log_error("Co-op update: not possible on this computer", 0, 0);
        return 1;
    }
    data.disabled = 0;
    multiplayer_update_start_check();
    while (multiplayer_update_poll() == MULTIPLAYER_UPDATE_CHECKING) {
        wait_ms(50);
    }
    if (!data.check_answered) {
        log_error("Co-op update: the download place did not answer", 0, 0);
        return 1;
    }
    if (data.state != MULTIPLAYER_UPDATE_AVAILABLE) {
        log_info("Co-op update: this is the newest release", 0, 0);
        return install ? 3 : 0;
    }
    log_info("Co-op update: the newest release is", data.archive_name, data.newest_release);
    if (!install) {
        return 10;
    }
    if (!multiplayer_update_can_install_here()) {
        log_error("Co-op update: this program cannot replace itself where it is", 0, 0);
        return 1;
    }
    multiplayer_update_start_download();
    int last_reported = -1;
    while (multiplayer_update_poll() == MULTIPLAYER_UPDATE_DOWNLOADING) {
        int done_kb;
        int total_kb;
        multiplayer_update_get_progress(&done_kb, &total_kb);
        if (done_kb / 8192 != last_reported) {
            last_reported = done_kb / 8192;
            log_info("Co-op update: downloaded kilobytes", 0, done_kb);
        }
        wait_ms(100);
    }
    if (data.state != MULTIPLAYER_UPDATE_READY) {
        log_error("Co-op update: the download failed", 0, 0);
        return 1;
    }
    log_info("Co-op update: download complete, bytes", 0, (int) file_size(data.archive_file));
    if (!multiplayer_update_install()) {
        log_error("Co-op update: the installer could not be started", 0, 0);
        return 1;
    }
    return 0;
}

#else // no way to run other programs here: no updates

void multiplayer_update_start_check(void)
{}

multiplayer_update_state multiplayer_update_poll(void)
{
    return data.state;
}

void multiplayer_update_start_download(void)
{}

void multiplayer_update_cancel_download(void)
{}

void multiplayer_update_get_progress(int *done_kb, int *total_kb)
{
    *done_kb = 0;
    *total_kb = 0;
}

int multiplayer_update_can_install_here(void)
{
    return 0;
}

int multiplayer_update_install(void)
{
    return 0;
}

void multiplayer_update_open_download_page(void)
{}

int multiplayer_update_run_without_window(int install)
{
    return 1;
}

#endif // HAS_PROCESSES
