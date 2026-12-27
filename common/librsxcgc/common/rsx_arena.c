/*
 * rsx_arena.c
 *
 * See rsx_arena.h. A block has a 16-byte header with its class: class c holds 32 << c bytes with
 * the header. A block larger than the largest class comes from malloc, its header saying so; these
 * are linked, so that RsxArenaReset finds the ones left.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rsx_arena.h"

#define NCLASS		12				/* 32 bytes .. 64 KB */
#ifndef CHUNK
#define CHUNK		(256 * 1024)
#endif
#define BIG			0xff			/* the class of a block from malloc */

typedef union Head {
	unsigned char cls;
	char pad[16];					/* (keeps the blocks 16-byte aligned) */
} Head;

/* before the Head of a block from malloc */
typedef struct Big {
	struct Big *prev, *next;
} Big;

#define BIG_SIZE	((sizeof(Big) + 15) & ~(size_t) 15)		/* (keeps what follows 16-byte aligned) */

typedef union Chunk {
	union Chunk *next;
	char pad[16];
} Chunk;

static void *freeList[NCLASS];		/* freed blocks of each class, linked through their first bytes */
static Chunk *chunks;
static Big *bigs;
static char *bump, *bumpEnd;		/* the rest of the newest chunk */

static int ClassOf(size_t n)
{
	int c = 0;

	n += sizeof(Head);
	while(c < NCLASS && (size_t) 32 << c < n)
		c++;
	return c;
}

void (*RsxArenaFailed)(void);

static void *Failed(void)
{
	if(RsxArenaFailed)
		RsxArenaFailed();
	fputs("out of memory\n", stderr);
	exit(1);
	return NULL;
}

static void *LinkBig(Big *b)
{
	Head *h = (Head *) ((char *) b + BIG_SIZE);

	b->prev = NULL;
	b->next = bigs;
	if(bigs)
		bigs->prev = b;
	bigs = b;
	h->cls = BIG;
	return h + 1;
}

static Big *UnlinkBig(Head *h)
{
	Big *b = (Big *) ((char *) h - BIG_SIZE);

	if(b->prev)
		b->prev->next = b->next;
	else
		bigs = b->next;
	if(b->next)
		b->next->prev = b->prev;
	return b;
}

void *RsxArenaAlloc(size_t n)
{
	int c = ClassOf(n);
	Head *h;

	if(c >= NCLASS) {
		Big *b = (Big *) malloc(BIG_SIZE + sizeof(Head) + n);

		return b ? LinkBig(b) : Failed();
	}
	if(freeList[c]) {
		h = (Head *) freeList[c];
		freeList[c] = *(void **) (h + 1);
	} else {
		size_t size = (size_t) 32 << c;

		if(!bump || bump + size > bumpEnd) {
			Chunk *k = (Chunk *) malloc(CHUNK);

			if(!k)
				return Failed();
			k->next = chunks;
			chunks = k;
			bump = (char *) (k + 1);
			bumpEnd = (char *) k + CHUNK;
		}
		h = (Head *) bump;
		bump += size;
	}
	h->cls = (unsigned char) c;
	return h + 1;
}

void RsxArenaFree(void *p)
{
	Head *h;

	if(!p)
		return;
	h = (Head *) p - 1;
	if(h->cls == BIG) {
		free(UnlinkBig(h));
		return;
	}
	*(void **) p = freeList[h->cls];
	freeList[h->cls] = h;
}

void *RsxArenaCalloc(size_t count, size_t n)
{
	void *p = RsxArenaAlloc(count * n);

	memset(p, 0, count * n);
	return p;
}

void *RsxArenaRealloc(void *p, size_t n)
{
	Head *h;
	size_t have;
	void *q;

	if(!p)
		return RsxArenaAlloc(n);
	h = (Head *) p - 1;
	if(h->cls == BIG) {
		Big *old = UnlinkBig(h), *b = (Big *) realloc(old, BIG_SIZE + sizeof(Head) + n);

		if(b)
			return LinkBig(b);
		LinkBig(old);
		return Failed();
	}
	have = ((size_t) 32 << h->cls) - sizeof(Head);
	if(n <= have)
		return p;
	q = RsxArenaAlloc(n);
	memcpy(q, p, have);
	RsxArenaFree(p);
	return q;
}

char *RsxArenaStrdup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *d = (char *) RsxArenaAlloc(n);

	memcpy(d, s, n);
	return d;
}

void RsxArenaReset(void)
{
	while(bigs)
		free(UnlinkBig((Head *) ((char *) bigs + BIG_SIZE)));
	while(chunks) {
		Chunk *k = chunks;

		chunks = k->next;
		free(k);
	}
	memset(freeList, 0, sizeof(freeList));
	bump = bumpEnd = NULL;
}
