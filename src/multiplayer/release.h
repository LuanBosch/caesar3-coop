#ifndef MULTIPLAYER_RELEASE_H
#define MULTIPLAYER_RELEASE_H

/**
 * @file
 * The release number of the co-op version.
 *
 * Every version that is given to the players gets the next number. When the game starts it asks the
 * download place for the newest number and offers to update itself when its own number is lower
 * (see update.h).
 *
 * This number is not what decides whether two copies can play together: that is COOP_VERSION in
 * session.c, which only changes when a release changes the game itself.
 *
 * Release 1 was the first shared version (15 December 2026), which could not update itself.
 */
#ifndef COOP_RELEASE
#define COOP_RELEASE 14
#endif

#endif // MULTIPLAYER_RELEASE_H
