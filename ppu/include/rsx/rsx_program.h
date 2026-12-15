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

/*! \brief Cg runtime enumerants the container's parameters use (rsxShaderParameter). */
#define RSX_CG_FLOAT			1045	/*!< \brief float; float2..float4 follow */
#define RSX_CG_FLOAT1x1			1049	/*!< \brief floatRxC = RSX_CG_FLOAT1x1 + (R-1)*4 + (C-1) */
#define RSX_CG_FLOAT4x4			1064
#define RSX_CG_SAMPLER1D		1065
#define RSX_CG_SAMPLER2D		1066
#define RSX_CG_SAMPLER3D		1067
#define RSX_CG_SAMPLERRECT		1068
#define RSX_CG_SAMPLERCUBE		1069
#define RSX_CG_FLOAT1			1091
#define RSX_CG_TEXUNIT0			2048	/*!< \brief res of a sampler: texture unit n is RSX_CG_TEXUNIT0 + n */
#define RSX_CG_ATTR0			2113	/*!< \brief res of a vertex program input: ATTRn is RSX_CG_ATTR0 + n */
#define RSX_CG_C				2178	/*!< \brief res of a vertex program uniform: resIndex is its constant register */
#define RSX_CG_TEXCOORD0		3220
#define RSX_CG_UNDEFINED		3256	/*!< \brief res of a parameter the program doesn't use */
#define RSX_CG_IN				4097
#define RSX_CG_OUT				4098
#define RSX_CG_VARYING			4101
#define RSX_CG_UNIFORM			4102
#define RSX_CG_CONSTANT			4103	/*!< \brief var of a literal constant the program needs loaded */

#ifdef __cplusplus
extern "C" {
#endif

/*! \brief Vertex program: an rsxShaderProgram container with a vertex program. */
typedef rsxShaderProgram rsxVertexProgram;

/*! \brief Fragment program: an rsxShaderProgram container with a fragment program. */
typedef rsxShaderProgram rsxFragmentProgram;

/*! \brief A program parameter: uniform, varying input or output, or literal constant.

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
\return The offsets, from the start of the microcode, of the 16-byte slots that take the value;
NULL if the program does not read the uniform.
*/
rsxShaderEmbeddedConstant* rsxFragmentProgramGetEmbeddedConstant(const rsxFragmentProgram *fp,const rsxProgramConst *param);

#ifdef __cplusplus
	}
#endif

#endif
