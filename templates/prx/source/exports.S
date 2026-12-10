/* Functions this module exports.  The NIDs are the importer's contract: give
   each export a unique 32-bit value and do not change it once published. */
#include <sys/prx_module.h>

PRX_LIBRARY_BEGIN(mymodule, "mymodule")
	PRX_EXPORT_FUNC(mymodule_add, 0x6d790001)
PRX_LIBRARY_END(mymodule)
