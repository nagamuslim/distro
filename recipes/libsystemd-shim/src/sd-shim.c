/* Minimal libsystemd for programs that only need socket activation + notify (dbus-daemon). Not the real library: no journal, no login database. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "systemd/sd-daemon.h"
int sd_listen_fds(int unset_environment) {
  const char *p = getenv("LISTEN_PID"), *f = getenv("LISTEN_FDS"); int n = 0;
  if (p && f && (pid_t) atoi(p) == getpid()) { n = atoi(f); if (n < 0) n = 0; for (int i = 0; i < n; i++) fcntl(SD_LISTEN_FDS_START + i, F_SETFD, FD_CLOEXEC); }
  if (unset_environment) { unsetenv("LISTEN_PID"); unsetenv("LISTEN_FDS"); unsetenv("LISTEN_FDNAMES"); }
  return n;
}
int sd_notify(int unset_environment, const char *state) {
  const char *path = getenv("NOTIFY_SOCKET"); struct sockaddr_un a = { .sun_family = AF_UNIX }; int fd, r = 0;
  if (unset_environment) unsetenv("NOTIFY_SOCKET");
  if (!path) return 0;
  if (strlen(path) >= sizeof a.sun_path) return -EINVAL;
  memcpy(a.sun_path, path, strlen(path)); if (a.sun_path[0] == '@') a.sun_path[0] = 0;
  fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0); if (fd < 0) return -errno;
  if (sendto(fd, state, strlen(state), MSG_NOSIGNAL, (struct sockaddr *) &a, offsetof(struct sockaddr_un, sun_path) + strlen(path)) < 0) r = -errno; else r = 1;
  close(fd); return r;
}
int sd_uid_get_seats(unsigned uid, int require_active, char ***seats) { (void) uid; (void) require_active; if (seats) *seats = NULL; return 0; }
int sd_journal_stream_fd(const char *identifier, int priority, int level_prefix) { (void) identifier; (void) priority; (void) level_prefix; return -ENOSYS; }
