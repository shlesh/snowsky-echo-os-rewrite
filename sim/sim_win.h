/*
 * sim_win.h -- the few POSIX calls the simulator uses, for its Windows build (sim_win.c): files read and
 * written at a place, ffmpeg run with its output in a pipe. Included on Windows only.
 */
#ifndef SIM_WIN_H
#define SIM_WIN_H

#include <stdio.h>
#include <stdint.h>
#include <time.h>

int win_pread(int fd, void *buf, unsigned n, uint64_t off);          /* bytes done, -1 */
int win_pwrite(int fd, const void *buf, unsigned n, uint64_t off);
/* Runs a command line with no window of its own; what it prints is read from the FILE. *proc: its process,
 * for win_stop() (ends it if it still runs). NULL when it could not be started. */
FILE *win_run(char *cmdline, void **proc);
void win_stop(void *proc);
int win_wait(void *proc);                    /* waits until it has ended (10 s at most): its exit code, -1 */
/* A new empty file in the user's temporary folder. 0, or -1. */
int win_temp(char *path, unsigned cap);
struct tm *win_localtime(const time_t *t, struct tm *out);

#endif
