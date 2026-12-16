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
	if(p->res==RSX_SHADER_RES_TEXUNIT)
		return p->resIndex;
	if(p->var==RSX_SHADER_VARYING && !(p->flags&RSX_SHADER_PARAM_OUTPUT) && p->res==RSX_SHADER_RES_TEXCOORD)
		return p->resIndex;
	return -1;
}

const u32* rsxFragmentProgramGetConstOffsets(const rsxFragmentProgram *fp,const rsxProgramConst *param,u32 *count)
{
	*count = param->ucodeOffsets ? param->ucodeOffsetCount : 0;
	return param->ucodeOffsets ? (const u32*)__rsxAt(fp,param->ucodeOffsets) : NULL;
}
