#include <sys/prx_module.h>

PRX_LIBRARY_BEGIN(prxtest, "prxtest")
	PRX_EXPORT_FUNC(mod_add,     0x11111111)
	PRX_EXPORT_FUNC(mod_switch,  0x22222222)
	PRX_EXPORT_FUNC(mod_cb,      0x33333333)
	PRX_EXPORT_FUNC(mod_started, 0x44444444)
	PRX_EXPORT_FUNC(mod_time_ok, 0x55555555)
PRX_LIBRARY_END(prxtest)
