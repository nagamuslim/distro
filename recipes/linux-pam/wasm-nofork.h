/* wasm32 tombl/musl has no fork(): dbus-daemon must run with --nofork (systemd starts it), activation goes through systemd.
 * Daemonizing / traditional activation / dbus-launch fail with ENOSYS at run time instead of failing to compile. */
#include <errno.h>
#include <sys/types.h>
static inline pid_t fork(void) { errno = ENOSYS; return -1; }
