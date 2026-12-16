#include <ppu-asm.h>
#include <sysutil/game.h>

/* The calls that take callbacks get them in the 32-bit descriptor form. */
extern s32 sysGameThemeInstallFromBufferEx(u32 fileSize, u32 bufSize, void *buf, opd32 *themeCb, u32 option);

s32 sysGameThemeInstallFromBuffer(u32 fileSize, u32 bufSize, void *buf, sysGameThemeInstallCallback themeCb, u32 option)
{
	return sysGameThemeInstallFromBufferEx(fileSize, bufSize, buf, (opd32*)__get_opd32(themeCb), option);
}
