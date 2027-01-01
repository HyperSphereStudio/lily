/* What Lily asks of the computer it runs on: Windows, everything that follows POSIX, or a chip with nothing on it. */
#ifndef LILY_SYSTEM_H
#define LILY_SYSTEM_H
#include "base.h"
#include <signal.h>

const char *sys_name(void);                               /* windows, macos, linux or bare */
void sys_begin(void);
char *sys_slurp(Arena *, const char *path, size_t *len, const char **why);   /* a plain file, never a link; why is "" if it is not there */
const char *sys_full(Arena *, const char *path);
int sys_folder(const char *path);                         /* 1, or 0 if it is not there, or -1 if it is a link or something else */
FILE *sys_temp(char *path, size_t size, const char *beside);                 /* a new file, in the folder `beside` or among the temporary ones */
bool sys_finish(FILE *);
bool sys_replace(const char *from, const char *to);
void sys_remove(const char *path);
int64_t sys_last_error(void);
extern volatile sig_atomic_t sys_stopped;                 /* somebody pressed Ctrl+C */
void *sys_space(size_t *bytes);                           /* sets addresses aside; sys_use makes a part of them usable */
bool sys_use(void *, size_t bytes);
void sys_space_gone(void *, size_t bytes);
int sys_cores(void);                                      /* how many threads can run at the same time here */
void *sys_thread(void (*)(void *), void *);               /* starts one; NULL if that is not possible */
void sys_join(void *);                                    /* waits until it is done */
int64_t sys_clock(void);                                  /* nanoseconds since some moment */
size_t sys_memory(void);                                  /* how many bytes this computer, or the box we run in, has; 0 if nobody knows */
const char *sys_stack_end(void);                          /* the lowest address of this thread's stack, or NULL if nobody knows */
#endif
