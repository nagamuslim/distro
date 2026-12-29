/* wasm32 no-MMU: there is no fork(). Fail at runtime: no RunAsDaemon, no pluggable-transport subprocesses. */
#include <unistd.h>
#include <errno.h>
extern char **environ;
static inline pid_t fork(void) { errno = ENOSYS; return -1; }
