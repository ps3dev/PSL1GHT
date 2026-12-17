/*! \file rsx_program.h
\brief RSX shader programming management.

Vertex and fragment programs are rsxShaderProgram containers (rsx_shader_program.h), as the
shader compiler rsx-cgc writes them (\c .vpo, \c .fpo, or at run time through librsxcgc). The
container maps directly onto the PPU: a pointer to the file's first byte is the program.
*/

#ifndef __RSX_PROGRAM_H__
#define __RSX_PROGRAM_H__

#include <ppu-types.h>
/* installed next to this file; in the source tree it is common/librsxcgc/common's */
#include "rsx_shader_program.h"

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief Vertex program: an rsxShaderProgram container with a vertex program. */
typedef rsxShaderProgram rsxVertexProgram;

/*! \brief Fragment program: an rsxShaderProgram container with a fragment program. */
typedef rsxShaderProgram rsxFragmentProgram;

/*! \brief A program parameter: uniform, or varying input or output.

A matrix is listed whole, its rows following it as "m[0]", "m[1]", ...; an array is listed per
element, "a[0]", "a[1]", ...; a struct per member, "s.member". */
typedef rsxShaderParameter rsxProgramConst;

/*! \brief A program parameter (the same table as rsxProgramConst). */
typedef rsxShaderParameter rsxProgramAttrib;

/*! \brief Get Ucode from RSX vertex program.
\param vp Pointer the to vertex program structure.
\param ucode Pointer-pointer to receive the vertex program ucode.
\param size Pointer to receive the vertex program ucode size.
*/
void rsxVertexProgramGetUCode(const rsxVertexProgram *vp,void **ucode,u32 *size);

/*! \brief Get the count of vertex program parameters.
\param vp Pointer the to vertex program structure.
\return Count of parameters in the vertex program.
*/
u16 rsxVertexProgramGetNumConst(const rsxVertexProgram *vp);

/*! \brief Get the list of vertex program parameters.
\param vp Pointer the to vertex program structure.
\return Pointer to the program's parameter table.
*/
rsxProgramConst* rsxVertexProgramGetConsts(const rsxVertexProgram *vp);

/*! \brief Get the position of a vertex program parameter in the parameter table from its name.
\param vp Pointer the to vertex program structure.
\param name Name of the vertex program parameter (case is ignored).
\return The parameter's position in the table, -1 if there is none of that name.
*/
s32 rsxVertexProgramGetConstIndex(const rsxVertexProgram *vp,const char *name);

/*! \brief Get a vertex program parameter from its name.
\param vp Pointer the to vertex program structure.
\param name Name of the vertex program parameter (case is ignored).
\return The requested vertex program parameter, NULL if there is none of that name.
*/
rsxProgramConst* rsxVertexProgramGetConst(const rsxVertexProgram *vp,const char *name);

/*! \brief Get the count of vertex program parameters.
\param vp Pointer the to vertex program structure.
\return Count of parameters in the vertex program.
*/
u16 rsxVertexProgramGetNumAttrib(const rsxVertexProgram *vp);

/*! \brief Get the list of vertex program parameters.
\param vp Pointer the to vertex program structure.
\return Pointer to the program's parameter table.
*/
rsxProgramAttrib* rsxVertexProgramGetAttribs(const rsxVertexProgram *vp);

/*! \brief Get a vertex program parameter from its name.
\param vp Pointer the to vertex program structure.
\param name Name of the vertex program parameter (case is ignored).
\return The requested vertex program parameter, NULL if there is none of that name.
*/
rsxProgramAttrib* rsxVertexProgramGetAttrib(const rsxVertexProgram *vp,const char *name);

/*! \brief Get the hardware index of a vertex program input or sampler from its name.
\param vp Pointer the to vertex program structure.
\param name Name of the vertex program parameter (case is ignored).
\return For an input, n of its attribute register ATTRn, as rsxBindVertexArrayAttrib takes it;
for a sampler, its texture unit; -1 otherwise.
*/
s32 rsxVertexProgramGetAttribIndex(const rsxVertexProgram *vp,const char *name);

/*! \brief Get Ucode from RSX fragment program.
\param fp Pointer the to fragment program structure.
\param ucode Pointer-pointer to receive the fragment program ucode.
\param size Pointer to receive the fragment program ucode size.
*/
void rsxFragmentProgramGetUCode(const rsxFragmentProgram *fp,void **ucode,u32 *size);

/*! \brief Get the count of fragment program parameters.
\param fp Pointer the to fragment program structure.
\return Count of parameters in the fragment program.
*/
u16 rsxFragmentProgramGetNumConst(const rsxFragmentProgram *fp);

/*! \brief Get the list of fragment program parameters.
\param fp Pointer the to fragment program structure.
\return Pointer to the program's parameter table.
*/
rsxProgramConst* rsxFragmentProgramGetConsts(const rsxFragmentProgram *fp);

/*! \brief Get the position of a fragment program parameter in the parameter table from its name.
\param fp Pointer the to fragment program structure.
\param name Name of the fragment program parameter (case is ignored).
\return The parameter's position in the table, -1 if there is none of that name.
*/
s32 rsxFragmentProgramGetConstIndex(const rsxFragmentProgram *fp,const char *name);

/*! \brief Get a fragment program parameter from its name.
\param fp Pointer the to fragment program structure.
\param name Name of the fragment program parameter (case is ignored).
\return The requested fragment program parameter, NULL if there is none of that name.
*/
rsxProgramConst* rsxFragmentProgramGetConst(const rsxFragmentProgram *fp,const char *name);

/*! \brief Get the count of fragment program parameters.
\param fp Pointer the to fragment program structure.
\return Count of parameters in the fragment program.
*/
u16 rsxFragmentProgramGetNumAttrib(const rsxFragmentProgram *fp);

/*! \brief Get the list of fragment program parameters.
\param fp Pointer the to fragment program structure.
\return Pointer to the program's parameter table.
*/
rsxProgramAttrib* rsxFragmentProgramGetAttribs(const rsxFragmentProgram *fp);

/*! \brief Get the hardware index of a fragment program sampler or input from its name.
\param fp Pointer the to fragment program structure.
\param name Name of the fragment program parameter (case is ignored).
\return For a sampler, its texture unit, as rsxLoadTexture takes it; for an input read from
TEXCOORDn, n; -1 otherwise.
*/
s32 rsxFragmentProgramGetAttribIndex(const rsxFragmentProgram *fp,const char *name);

/*! \brief Get a fragment program parameter from its name.
\param fp Pointer the to fragment program structure.
\param name Name of the fragment program parameter (case is ignored).
\return The requested fragment program parameter, NULL if there is none of that name.
*/
rsxProgramAttrib* rsxFragmentProgramGetAttrib(const rsxFragmentProgram *fp,const char *name);

/*! \brief Get where a fragment program uniform's value goes in the microcode.
\param fp Pointer the to fragment program structure.
\param param The uniform (a vector, or a row of a matrix).
\param count Pointer to receive the number of offsets.
\return The offsets, from the start of the microcode, of the 16-byte slots that take the value;
NULL (and a count of 0) if the program does not read the uniform.
*/
const u32* rsxFragmentProgramGetConstOffsets(const rsxFragmentProgram *fp,const rsxProgramConst *param,u32 *count);

#ifdef __cplusplus
	}
#endif

#endif
