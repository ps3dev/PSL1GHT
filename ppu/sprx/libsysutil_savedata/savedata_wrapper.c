#include <ppu-asm.h>
#include <sysutil/save.h>

/* The cellSaveData calls that take callbacks get them in the 32-bit
   descriptor form. */
extern s32 sysSaveListDeleteEx(sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserListDeleteEx(u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, opd32 *listCb, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveFixedExportEx(const char *directoryName, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveFixedImportEx(const char *directoryName, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveListExportEx(sysSaveListSettings *listSettings, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveListImportEx(sysSaveListSettings *listSettings, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserFixedExportEx(u32 userId, const char *directoryName, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserFixedImportEx(u32 userId, const char *directoryName, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserListExportEx(u32 userId, sysSaveListSettings *listSettings, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);
extern s32 sysSaveUserListImportEx(u32 userId, sysSaveListSettings *listSettings, u32 maxSizeKB, opd32 *doneCb, sys_mem_container_t container, void *user_data);

s32 sysSaveListDelete(sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveListDeleteEx(listSettings, bufferSettings, (opd32*)__get_opd32(listCb), (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveUserListDelete(u32 userId, sysSaveListSettings *listSettings, sysSaveBufferSettings *bufferSettings, sysSaveListCallback listCb, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserListDeleteEx(userId, listSettings, bufferSettings, (opd32*)__get_opd32(listCb), (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveFixedExport(const char *directoryName, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveFixedExportEx(directoryName, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveFixedImport(const char *directoryName, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveFixedImportEx(directoryName, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveListExport(sysSaveListSettings *listSettings, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveListExportEx(listSettings, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveListImport(sysSaveListSettings *listSettings, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveListImportEx(listSettings, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveUserFixedExport(u32 userId, const char *directoryName, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserFixedExportEx(userId, directoryName, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveUserFixedImport(u32 userId, const char *directoryName, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserFixedImportEx(userId, directoryName, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveUserListExport(u32 userId, sysSaveListSettings *listSettings, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserListExportEx(userId, listSettings, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

s32 sysSaveUserListImport(u32 userId, sysSaveListSettings *listSettings, u32 maxSizeKB, sysSaveDoneCallback doneCb, sys_mem_container_t container, void *user_data)
{
	return sysSaveUserListImportEx(userId, listSettings, maxSizeKB, (opd32*)__get_opd32(doneCb), container, user_data);
}

