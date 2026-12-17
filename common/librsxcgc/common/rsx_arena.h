/*
 * rsx_arena.h
 *
 * A heap for one compilation, for what the code generator allocates and frees by the thousand
 * (the fragment scheduler's states, the saved programs it chooses between): blocks in size
 * classes, cut from large chunks and kept for reuse when freed, all given back at once when the
 * compilation ends (RsxArenaReset). It takes no lock, where malloc on the PPU takes one each time:
 * one compilation runs at a time.
 */

#ifndef RSX_ARENA_H_
#define RSX_ARENA_H_

#include <stddef.h>

void *RsxArenaAlloc(size_t n);
void *RsxArenaCalloc(size_t count, size_t n);
void *RsxArenaRealloc(void *p, size_t n);
void RsxArenaFree(void *p);
char *RsxArenaStrdup(const char *s);

/* Frees all blocks, the ones not freed yet too. */
void RsxArenaReset(void);

#endif /* RSX_ARENA_H_ */
