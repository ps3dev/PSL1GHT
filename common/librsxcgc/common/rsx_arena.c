/*
 * rsx_arena.c
 *
 * See rsx_arena.h. A block has a 16-byte header with its class: class c holds 32 << c bytes with
 * the header. A block larger than the largest class comes from malloc, its header saying so.
 */

#include <stdlib.h>
#include <string.h>

#include "rsx_arena.h"

#define NCLASS		12				/* 32 bytes .. 64 KB */
#define CHUNK		(256 * 1024)
#define BIG			0xff			/* the class of a block from malloc */

typedef union Head {
	unsigned char cls;
	char pad[16];					/* (keeps the blocks 16-byte aligned) */
} Head;

typedef union Chunk {
	union Chunk *next;
	char pad[16];
} Chunk;

static void *freeList[NCLASS];		/* freed blocks of each class, linked through their first bytes */
static Chunk *chunks;
static char *bump, *bumpEnd;		/* the rest of the newest chunk */

static int ClassOf(size_t n)
{
	int c = 0;

	n += sizeof(Head);
	while(c < NCLASS && (size_t) 32 << c < n)
		c++;
	return c;
}

void *RsxArenaAlloc(size_t n)
{
	int c = ClassOf(n);
	Head *h;

	if(c >= NCLASS) {
		h = (Head *) malloc(n + sizeof(Head));
		if(!h)
			return NULL;
		h->cls = BIG;
		return h + 1;
	}
	if(freeList[c]) {
		h = (Head *) freeList[c];
		freeList[c] = *(void **) (h + 1);
	} else {
		size_t size = (size_t) 32 << c;

		if(!bump || bump + size > bumpEnd) {
			Chunk *k = (Chunk *) malloc(CHUNK);

			if(!k)
				return NULL;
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
		free(h);
		return;
	}
	*(void **) p = freeList[h->cls];
	freeList[h->cls] = h;
}

void *RsxArenaCalloc(size_t count, size_t n)
{
	void *p = RsxArenaAlloc(count * n);

	if(p)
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
		h = (Head *) realloc(h, n + sizeof(Head));
		return h ? h + 1 : NULL;
	}
	have = ((size_t) 32 << h->cls) - sizeof(Head);
	if(n <= have)
		return p;
	q = RsxArenaAlloc(n);
	if(q) {
		memcpy(q, p, have);
		RsxArenaFree(p);
	}
	return q;
}

char *RsxArenaStrdup(const char *s)
{
	size_t n = strlen(s) + 1;
	char *d = (char *) RsxArenaAlloc(n);

	if(d)
		memcpy(d, s, n);
	return d;
}

void RsxArenaReset(void)
{
	while(chunks) {
		Chunk *k = chunks;

		chunks = k->next;
		free(k);
	}
	memset(freeList, 0, sizeof(freeList));
	bump = bumpEnd = NULL;
}
