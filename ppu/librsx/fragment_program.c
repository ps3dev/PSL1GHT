#include <string.h>
#include <gcm_sys.h>
#include <rsx_program.h>

#include "rsx_internal.h"

void rsxFragmentProgramGetUCode(const rsxFragmentProgram *fp,void **ucode,u32 *size)
{
	*size = fp->ucodeSize;
	*ucode = __rsxAt(fp,fp->ucode);
}

u16 rsxFragmentProgramGetNumConst(const rsxFragmentProgram *fp)
{
	return fp->parameterCount;
}

rsxProgramConst* rsxFragmentProgramGetConsts(const rsxFragmentProgram *fp)
{
	return __rsxGetParams(fp);
}

s32 rsxFragmentProgramGetConstIndex(const rsxFragmentProgram *fp,const char *name)
{
	return __rsxGetParamIndex(fp,name);
}

rsxProgramConst* rsxFragmentProgramGetConst(const rsxFragmentProgram *fp,const char *name)
{
	return __rsxGetParam(fp,name);
}

u16 rsxFragmentProgramGetNumAttrib(const rsxFragmentProgram *fp)
{
	return fp->parameterCount;
}

rsxProgramAttrib* rsxFragmentProgramGetAttribs(const rsxFragmentProgram *fp)
{
	return __rsxGetParams(fp);
}

rsxProgramAttrib* rsxFragmentProgramGetAttrib(const rsxFragmentProgram *fp,const char *name)
{
	return __rsxGetParam(fp,name);
}

s32 rsxFragmentProgramGetAttribIndex(const rsxFragmentProgram *fp,const char *name)
{
	const rsxShaderParameter *p = __rsxGetParam(fp,name);

	if(!p) return -1;
	if(p->res>=RSX_CG_TEXUNIT0 && p->res<RSX_CG_TEXUNIT0 + 16)
		return p->res - RSX_CG_TEXUNIT0;
	if(p->var==RSX_CG_VARYING && p->direction==RSX_CG_IN && p->res>=RSX_CG_TEXCOORD0 && p->res<RSX_CG_TEXCOORD0 + 10)
		return p->res - RSX_CG_TEXCOORD0;
	return -1;
}

rsxShaderEmbeddedConstant* rsxFragmentProgramGetEmbeddedConstant(const rsxFragmentProgram *fp,const rsxProgramConst *param)
{
	return param->embeddedConst ? (rsxShaderEmbeddedConstant*)__rsxAt(fp,param->embeddedConst) : NULL;
}
