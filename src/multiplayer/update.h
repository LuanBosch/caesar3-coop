#ifndef MULTIPLAYER_UPDATE_H
#define MULTIPLAYER_UPDATE_H

/**
 * @file
 * Updates of the co-op version over the internet.
 *
 * When the game starts it fetches a small text file from the download place. If that names a newer
 * release than this program, the game offers to download it. The download is the complete program,
 * which a small script puts in place of this one after the game has closed; then the game starts again.
 *
 * Fetching is done by the curl program that Windows 10, Windows 11 and macOS bring along, so that the
 * game needs no network library of its own. Without curl or without internet nothing happens.
 */

typedef enum {
    MULTIPLAYER_UPDATE_IDLE,        /**< Nothing was looked up */
    MULTIPLAYER_UPDATE_CHECKING,    /**< Asking the download place for the newest release */
    MULTIPLAYER_UPDATE_NONE,        /**< This program is the newest release, or the question got no answer */
    MULTIPLAYER_UPDATE_AVAILABLE,   /**< A newer release exists */
    MULTIPLAYER_UPDATE_DOWNLOADING, /**< Fetching the newer release */
    MULTIPLAYER_UPDATE_READY,       /**< Fetched and complete: it can be installed */
    MULTIPLAYER_UPDATE_FAILED       /**< The download failed */
} multiplayer_update_state;

typedef struct {
    const char *url;      /**< Another download place than the built-in one, or 0 */
    int disabled;         /**< Never look for updates */
    int no_restart;       /**< Do not start the game again after installing (tests) */
    int argc;             /**< The arguments this program was started with: the new one gets the same */
    char **argv;
} multiplayer_update_options;

void multiplayer_update_configure(const multiplayer_update_options *options);

/**
 * Starts asking for the newest release. Returns at once: the answer comes through multiplayer_update_poll.
 */
void multiplayer_update_start_check(void);

/**
 * Looks at what the running check or download is doing. Call once per frame while an update can matter.
 * @return The state after looking
 */
multiplayer_update_state multiplayer_update_poll(void);

multiplayer_update_state multiplayer_update_get_state(void);

/**
 * @return 1 if the last check got a proper answer from the download place
 */
int multiplayer_update_check_was_answered(void);

int multiplayer_update_this_release(void);

/**
 * @return The newest release, once it is known to be newer than this program; otherwise 0
 */
int multiplayer_update_newest_release(void);

/**
 * @return 1 if this program can replace itself where it is. It cannot when its folder is read-only,
 *         or on a Mac while the app still runs from the disk image or from the Downloads folder.
 */
int multiplayer_update_can_install_here(void);

void multiplayer_update_start_download(void);
void multiplayer_update_cancel_download(void);

/**
 * How far the download is
 * @param done_kb Receives the kilobytes fetched so far
 * @param total_kb Receives the size of the download in kilobytes, 0 if it is not known
 */
void multiplayer_update_get_progress(int *done_kb, int *total_kb);

/**
 * Starts the script that installs the downloaded release once this program has closed.
 * @return 1 if the script runs: the caller has to close the game now. 0 if it could not be started
 */
int multiplayer_update_install(void);

/**
 * Opens the page with the downloads in the web browser, for installing by hand
 */
void multiplayer_update_open_download_page(void);

/**
 * Checks and, if asked, downloads and installs without any window. For tests and for trouble-shooting.
 * @param install 0 only reports whether there is an update, 1 also downloads and installs it
 * @return Check only: 0 no update, 10 an update exists, 1 the check got no answer.
 *         Install: 0 the installer runs (close the program now), 3 nothing to update, 1 it failed
 */
int multiplayer_update_run_without_window(int install);

#endif // MULTIPLAYER_UPDATE_H
