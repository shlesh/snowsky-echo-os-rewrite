/*
 * echo_update.h -- a newer version of this firmware from a file copied onto the player (the ECHO; echo_update.c).
 */
#ifndef ECHO_UPDATE_H
#define ECHO_UPDATE_H

/* Installs the file if it is another version than this one, and does not come back then. If it is this version, the file
 * is deleted and a page says that it is installed. No file (said only if asked), or none that can be installed: a
 * page says why. */
void echo_update(int asked);

/* The same through its overlay (startup/ap_ovl.c). */
void ap_upd(int asked);

#endif
