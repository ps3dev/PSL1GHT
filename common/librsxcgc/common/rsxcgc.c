/*
 * rsxcgc.c
 *
 * The library interface (rsxcgc.h): one compilation through CgcCompile (cgcmain.c) with the
 * source, the program and the messages in memory streams, and the release of the compiler's
 * state after it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "slglobals.h"
#include "rsx_codegen.h"
#include "unroll.h"
#include "rsxcgc.h"

/* memory.h maps these to the current scope's pool (free to nothing); this file needs libc's. */
#undef malloc
#undef realloc
#undef free

#define MAX_ARGS 64

/*
 * CgcFreeState() - Release the compiler's state after a library compilation, so that the next one
 *         starts as a new process would: every scope's pool (symbols, types, trees, macros;
 *         freeing a pool unlinks its scopes from ScopeList), the scope pointers (PushScope tells a
 *         function's scope from a global one by GlobalScope), the statics that point into the
 *         pools, the atom table, the profile's HAL, the profile list and the CgStruct.
 */
void CgcFreeState(void)
{
	slProfile *p, *next;

	while(ScopeList)
		mem_FreePool(ScopeList->pool);
	CurrentScope = NULL;
	GlobalScope = NULL;
	ResetCPP();
	ResetInlineState();
	ResetSemanticState();
	ResetSupportState();
	ResetUnrollState();
	RsxCodegenReset();
	FreeAtomTable(atable);
	if(Cg->theHAL) {
		if(Cg->theHAL->FreeHAL)
			Cg->theHAL->FreeHAL(Cg->theHAL);
		free(Cg->theHAL);
	}
	for(p = Cg->allProfiles; p; p = next) {
		next = p->next;
		free(p);
	}
	free(Cg);
	Cg = NULL;
}

int rsxCgcCompile(const char *name, const char *source, const char *const *args, int nargs,
				  rsxCgcResult *res)
{
	char *argv[MAX_ARGS + 2], *out = NULL, *list = NULL;
	size_t outSize = 0, listSize = 0;
	FILE *in, *outStream, *listStream;
	int i, argc = 0, noArg = 0;

	memset(res, 0, sizeof(*res));
	res->errors = 1;
	if(nargs < 0 || nargs > MAX_ARGS || !source) {
		res->log = strdup("rsx-cgc: bad arguments\n");
		return res->errors;
	}
	/* writable copies: -D definitions are split in place */
	argv[argc++] = strdup("rsx-cgc");
	argv[argc++] = strdup("-bin");
	for(i = 0; i < nargs; i++)
		argv[argc++] = strdup(args[i] ? args[i] : "");
	argv[argc] = NULL;
	for(i = 0; i < argc; i++)
		noArg |= !argv[i];

	if(!*source)
		source = "\n";		/* fmemopen refuses an empty buffer (newlib) */
	in = fmemopen((void *) source, strlen(source), "r");
	outStream = open_memstream(&out, &outSize);
	listStream = open_memstream(&list, &listSize);
	if(!in || !outStream || !listStream || noArg) {
		if(in)
			fclose(in);
		if(outStream)
			fclose(outStream);
		if(listStream)
			fclose(listStream);
		free(out);
		free(list);
		for(i = 0; i < argc; i++)
			free(argv[i]);
		res->log = strdup("rsx-cgc: out of memory\n");
		return res->errors;
	}
	/* newlib's open_memstream may leave the position past the start (its seek function sets it
	   to 0); elsewhere it is 0 already and this does nothing */
	fseek(outStream, 0, SEEK_SET);
	fseek(listStream, 0, SEEK_SET);
	/* closes the three streams */
	res->errors = CgcCompile(argc, argv, in, name ? name : "<source>", outStream, listStream);
	for(i = 0; i < argc; i++)
		free(argv[i]);
	res->log = list ? list : strdup("");
	if(res->errors || !outSize) {
		free(out);
		if(!res->errors)
			res->errors = 1;
	} else {
		res->program = out;
		res->size = (uint32_t) outSize;
	}
	return res->errors;
}

void rsxCgcFreeResult(rsxCgcResult *res)
{
	free(res->program);
	free(res->log);
	memset(res, 0, sizeof(*res));
}
