#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <gcm_sys.h>
#include <rsx_program.h>

#include "rsx_internal.h"

void rsxVertexProgramGetUCode(const rsxVertexProgram *vp,void **ucode,u32 *size)
{
	*size = vp->ucodeSize;
	*ucode = __rsxAt(vp,vp->ucode);
}

u16 rsxVertexProgramGetNumConst(const rsxVertexProgram *vp)
{
	return vp->parameterCount;
}

u16 rsxVertexProgramGetNumAttrib(const rsxVertexProgram *vp)
{
	return vp->parameterCount;
}

rsxProgramConst* rsxVertexProgramGetConsts(const rsxVertexProgram *vp)
{
	return __rsxGetParams(vp);
}

s32 rsxVertexProgramGetConstIndex(const rsxVertexProgram *vp,const char *name)
{
	return __rsxGetParamIndex(vp,name);
}

rsxProgramConst* rsxVertexProgramGetConst(const rsxVertexProgram *vp,const char *name)
{
	return __rsxGetParam(vp,name);
}

rsxProgramAttrib* rsxVertexProgramGetAttribs(const rsxVertexProgram *vp)
{
	return __rsxGetParams(vp);
}

rsxProgramAttrib* rsxVertexProgramGetAttrib(const rsxVertexProgram *vp,const char *name)
{
	return __rsxGetParam(vp,name);
}

s32 rsxVertexProgramGetAttribIndex(const rsxVertexProgram *vp,const char *name)
{
	const rsxShaderParameter *p = __rsxGetParam(vp,name);

	if(!p) return -1;
	if(p->var==RSX_CG_VARYING && p->direction==RSX_CG_IN && p->res>=RSX_CG_ATTR0 && p->res<RSX_CG_ATTR0 + 16)
		return p->res - RSX_CG_ATTR0;
	if(p->res>=RSX_CG_TEXUNIT0 && p->res<RSX_CG_TEXUNIT0 + 16)
		return p->res - RSX_CG_TEXUNIT0;
	return -1;
}
