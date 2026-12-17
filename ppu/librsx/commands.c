#include <nv40.h>
#include <rsx.h>
#include <gcm_sys.h>
#include <ppu_intrinsics.h>

#include "rsx_internal.h"

#define RSX_INTERNAL	1

#ifndef RSX_MEMCPY
#define RSX_MEMCPY	__builtin_memcpy
#endif

static __inline__ f32 swapF32_16(f32 v)
{
	ieee32 d;
	d.f = v;
	d.u = ( ( ( d.u >> 16 ) & 0xffff ) << 0 ) | ( ( ( d.u >> 0 ) & 0xffff ) << 16 );
	return d.f;
}

/* NV40TCL_FP_CONTROL for a fragment program: its temporaries (at least 2), whether it writes the
   colour from R0 rather than H0 (0x40), replaces the depth (0xe) or can discard (0x80) */
static __inline__ u32 __rsxFragmentProgramControl(const rsxFragmentProgram *program)
{
	const rsxShaderFragmentProgram *fp = __rsxFragmentProgramHeader(program);
	u32 num_regs = fp->registerCount > 2 ? fp->registerCount : 2;

	return ((fp->flags&RSX_SHADER_FP_COLOR_H0) ? 0 : 0x40) | ((fp->flags&RSX_SHADER_FP_DEPTH) ? 0xe : 0) |
		   ((fp->flags&RSX_SHADER_FP_KILL) ? 0x80 : 0) | (num_regs << NV40TCL_FP_CONTROL_TEMP_COUNT_SHIFT) | (1<<10);
}

#define RSX_UNSAFE	1
#define RSX_FUNCTION_MACROS
#include <rsx_function_macros.h>
#include "commands_impl.h"
#undef RSX_FUNCTION_MACROS
#include <rsx_function_macros.h>
#undef RSX_UNSAFE

#define RSX_UNSAFE	0
#define RSX_FUNCTION_MACROS
#include <rsx_function_macros.h>
#include "commands_impl.h"
#undef RSX_FUNCTION_MACROS
#include <rsx_function_macros.h>
#undef RSX_UNSAFE

#undef RSX_INTERNAL
