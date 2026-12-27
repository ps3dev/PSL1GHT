/*
 * rsx_arena.h
 *
 * A heap for one compilation, for what the code generator allocates and frees by the thousand
 * (its tables, the fragment scheduler's states, the programs it chooses between): blocks in size
 * classes, cut from large chunks and kept for reuse when freed, all given back at once when the
 * compilation ends (RsxArenaReset). It takes no lock, where malloc on the PPU takes one each time:
 * one compilation runs at a time. None of the functions returns NULL.
 */

#ifndef RSX_ARENA_H_
#define RSX_ARENA_H_

#include <stddef.h>

void *RsxArenaAlloc(size_t n);
void *RsxArenaCalloc(size_t count, size_t n);
void *RsxArenaRealloc(void *p, size_t n);
void RsxArenaFree(void *p);
char *RsxArenaStrdup(const char *s);

/* Called when there is no memory left; it does not return (NULL: a message, and the program ends). */
extern void (*RsxArenaFailed)(void);

/* Frees all blocks, the ones not freed yet too. */
void RsxArenaReset(void);

#endif /* RSX_ARENA_H_ */
