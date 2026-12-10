/* Functions hellomod exports.  Each NID is the contract with the importer's
   stub library: unique within the library, and never reused for something else. */
#include <sys/prx_module.h>

PRX_LIBRARY_BEGIN(hellomod, "hellomod")
	PRX_EXPORT_FUNC(hellomod_greet,  0x48650001)
	PRX_EXPORT_FUNC(hellomod_calls,  0x48650002)
	PRX_EXPORT_FUNC(hellomod_uptime, 0x48650003)
PRX_LIBRARY_END(hellomod)
