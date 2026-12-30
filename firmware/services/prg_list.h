/* prg_list.h -- the list of programs and its messages (prg_list.c), for the loader (programs.c) and the
 * simulator (sim/sim_prog.c). All of it is in the prg overlay. */
#ifndef GILB_PRG_LIST_H
#define GILB_PRG_LIST_H

#define PRG_NAME 32                      /* a name in the list with its end */

/* The list with row *sel under the cursor until PLAY (1) or BACK, MENU or POWER (0); *sel moves. */
int prg_pick(const char (*name)[PRG_NAME], int n, int *sel);
void prg_message(const char *l1, const char *l2, int wait);     /* wait: until a button, a minute at most */
void prg_drain(void);                    /* the button events nobody took */

#endif
