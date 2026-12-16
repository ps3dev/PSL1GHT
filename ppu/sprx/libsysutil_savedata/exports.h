#ifndef __EXPORTS_H__
#define __EXPORTS_H__

/* Save data utility: the cellSaveData library (sysutil/save.h): deleting,
   exporting and importing save data, and reading one directory's status.
   The calls with callbacks are wrapped (savedata_wrapper.c).  NIDs from the
   cellSaveData* names. */
EXPORT(sysSaveListDeleteEx, 0x27cb8bc2);             /* cellSaveDataListDelete */
EXPORT(sysSaveUserListDeleteEx, 0x7048a9ba);         /* cellSaveDataUserListDelete */
EXPORT(sysSaveFixedExportEx, 0x46a2d878);            /* cellSaveDataFixedExport */
EXPORT(sysSaveFixedImportEx, 0x52541151);            /* cellSaveDataFixedImport */
EXPORT(sysSaveListExportEx, 0x491cc554);             /* cellSaveDataListExport */
EXPORT(sysSaveListImportEx, 0x6b4e0de6);             /* cellSaveDataListImport */
EXPORT(sysSaveUserFixedExportEx, 0x95ae2cde);        /* cellSaveDataUserFixedExport */
EXPORT(sysSaveUserFixedImportEx, 0x529231b0);        /* cellSaveDataUserFixedImport */
EXPORT(sysSaveUserListExportEx, 0x273d116a);         /* cellSaveDataUserListExport */
EXPORT(sysSaveUserListImportEx, 0x39d6ee43);         /* cellSaveDataUserListImport */
EXPORT(sysSaveGetListItem, 0x04c06fc2);             /* cellSaveDataGetListItem */
EXPORT(sysSaveUserGetListItem, 0xf6482036);         /* cellSaveDataUserGetListItem */

#endif
