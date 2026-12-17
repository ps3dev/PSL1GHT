#ifndef __RSX_INTERNAL_H__
#define __RSX_INTERNAL_H__

#include <ppc-asm.h>
#include <ppu-types.h>

#define RSX_METHOD_FLAG_NO_INCREMENT					(0x40000000)
#define RSX_METHOD_FLAG_JUMP							(0x20000000)
#define RSX_METHOD_FLAG_CALL							(0x00000002)
#define RSX_METHOD_FLAG_RETURN							(0x00020000)

#define RSX_MAX_METHOD_COUNT							0x7ff

#define RSX_CONTEXT_CURRENTP							(context->current)
#define RSX_CONTEXT_CURRENT_END(x)						context->current += (x)

#define RSX_METHOD_COUNT_SHIFT							(18)
#define RSX_METHOD(method,count)						(((count)<<RSX_METHOD_COUNT_SHIFT)|(method))
#define RSX_METHOD_NI(method,count)						(((count)<<RSX_METHOD_COUNT_SHIFT)|(method)|RSX_METHOD_FLAG_NO_INCREMENT)

#define RSX_SUBCHANNEL_SHIFT							(13)
#define RSX_SUBCHANNEL_METHOD(channel,method,count)		(((count)<<RSX_METHOD_COUNT_SHIFT)|((channel)<<RSX_SUBCHANNEL_SHIFT)|(method))

/* rsxShaderProgram containers (rsx_program.h): the parts librsx reads */
#define __rsxAt(prg,off)					((void*)(((u8*)(prg)) + (off)))
#define __rsxString(prg,off)				((const char*)__rsxAt(prg,(prg)->strings + (off)))
#define __rsxVertexProgramHeader(prg)		(&(prg)->program.vertex)
#define __rsxFragmentProgramHeader(prg)		(&(prg)->program.fragment)

rsxShaderParameter* __rsxGetParams(const rsxShaderProgram *prg);
s32 __rsxGetParamIndex(const rsxShaderProgram *prg,const char *name);
rsxShaderParameter* __rsxGetParam(const rsxShaderProgram *prg,const char *name);

/* rows and columns of a float parameter: 1 x n for a vector, 0 x 0 for other types */
void __rsxParamShape(const rsxShaderParameter *param,u32 *rows,u32 *cols);

/* the row entries of a matrix follow it: the one for row r, or NULL */
const rsxShaderParameter* __rsxGetMatrixRow(const rsxShaderProgram *prg,const rsxShaderParameter *param,u32 r);

#endif
