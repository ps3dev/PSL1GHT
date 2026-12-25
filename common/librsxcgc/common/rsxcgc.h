/*
 * rsxcgc.h
 *
 * rsx-cgc as a library: compile a Cg vertex or fragment program held in memory into the
 * rsxShaderProgram container (rsx_shader_program.h) that the program loaders read, the same bytes
 * the command line writes with -bin.
 *
 * The compiler keeps global state: one compilation at a time. Each call frees what it allocated.
 */

#ifndef RSXCGC_H_
#define RSXCGC_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct rsxCgcResult {
	void *program;		/* the rsxShaderProgram container; NULL if the compilation failed */
	uint32_t size;		/* its size in bytes */
	char *log;			/* the messages (errors, warnings), NUL-terminated; "" if none */
	int errors;			/* number of errors; 0: program is valid */
} rsxCgcResult;

/*
 * Compiles source (NUL-terminated Cg text). name is the file name the messages give (NULL:
 * "<source>"). args are the command line options, e.g. { "-profile", "rsx_fp", "-entry", "main",
 * "-DLIGHTS=2", "-quiet" }; -bin is implied. #include reads files.
 *
 * Fragment programs are compiled with "-effort", "quick" unless args say otherwise: about a tenth
 * of the time the command line takes, for programs a few percent slower. { "-effort", "full" }
 * gives the program the command line gives.
 *
 * Returns res->errors. Free the result with rsxCgcFreeResult, also after an error.
 */
int rsxCgcCompile(const char *name, const char *source, const char *const *args, int nargs,
				  rsxCgcResult *res);

void rsxCgcFreeResult(rsxCgcResult *res);

#ifdef __cplusplus
}
#endif

#endif /* RSXCGC_H_ */
