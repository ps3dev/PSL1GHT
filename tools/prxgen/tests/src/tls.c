/* Negative fixture: thread-local storage, which a PRX cannot have. */
#include <sys/moduleexport.h>
SYS_MODULE_INFO(prxtls, 0, 1, 0);
__thread int counter;
int bump(void) { return ++counter; }
