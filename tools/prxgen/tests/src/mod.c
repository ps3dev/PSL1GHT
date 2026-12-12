/* prxgen test module: identity via SYS_MODULE_INFO, a custom module_start,
   data writes, a jump table, .rodata, a module function pointer and an import
   (sysGetSystemTime, from sysPrxForUser). */
#include <sys/moduleexport.h>
#include <lv2/systime.h>

SYS_MODULE_INFO(prxtest, 0, 1, 2);
SYS_MODULE_START(prxtest_start);

int g;
static int started;
static const int tbl[4] = { 1, 2, 3, 4 };

int prxtest_start(size_t args, void *argp)
{
	started = 0x5ca1ab1e;
	return SYS_PRX_RESIDENT;
}

int mod_switch(int x)
{
	switch (x) {
	case 0: return g;
	case 1: return 7;
	case 2: return 9;
	case 3: return 11;
	case 4: return 13;
	case 5: return 99;
	default: return tbl[x & 3];
	}
}

int mod_add(int a, int b) { g += a; return a + b; }
static void cb(void *p) { g++; }
void *mod_cb(void) { return (void *)cb; }
int mod_started(void) { return started; }
int mod_time_ok(void) { return sysGetSystemTime() > 0; }
