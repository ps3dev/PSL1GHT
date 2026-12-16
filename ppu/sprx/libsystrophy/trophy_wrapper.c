#include <ppu-asm.h>
#include <sysutil/trophy.h>

/* The status callback in the 32-bit descriptor form. */
extern s32 sysTrophyRegisterContextEx(sysTrophyContext context, sysTrophyHandle handle,
                                      opd32 *cb, void *arg, u64 options);

s32 sysTrophyRegisterContext(sysTrophyContext context, sysTrophyHandle handle,
                             sysTrophyStatusCallback cb, void *arg, u64 options)
{
	return sysTrophyRegisterContextEx(context, handle, (opd32*)__get_opd32(cb), arg, options);
}
