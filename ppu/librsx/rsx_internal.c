#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <gcm_sys.h>
#include <rsx_program.h>

#include "rsx_internal.h"

rsxShaderParameter* __rsxGetParams(const rsxShaderProgram *prg)
{
	return (rsxShaderParameter*)__rsxAt(prg,prg->parameters);
}

s32 __rsxGetParamIndex(const rsxShaderProgram *prg,const char *name)
{
	u32 i;
	rsxShaderParameter *params = __rsxGetParams(prg);

	for(i=0;i<prg->parameterCount;i++) {
		if(strcasecmp(name,__rsxString(prg,params[i].name))==0)
			return i;
	}
	return -1;
}

rsxShaderParameter* __rsxGetParam(const rsxShaderProgram *prg,const char *name)
{
	s32 i = __rsxGetParamIndex(prg,name);

	return i<0 ? NULL : &__rsxGetParams(prg)[i];
}

void __rsxParamShape(const rsxShaderParameter *param,u32 *rows,u32 *cols)
{
	*rows = *cols = 0;
	if(param->type==RSX_SHADER_TYPE_FLOAT) {
		*rows = param->rows ? param->rows : 1;
		*cols = param->cols;
	}
}

const rsxShaderParameter* __rsxGetMatrixRow(const rsxShaderProgram *prg,const rsxShaderParameter *param,u32 r)
{
	const rsxShaderParameter *row = param + 1 + r;
	const char *name = __rsxString(prg,param->name);
	const char *rowName;
	size_t len = strlen(name);

	if(row>=__rsxGetParams(prg) + prg->parameterCount)
		return NULL;
	rowName = __rsxString(prg,row->name);
	if(strncmp(rowName,name,len)!=0 || rowName[len]!='[' || (u32)atoi(rowName + len + 1)!=r)
		return NULL;
	return row;
}
