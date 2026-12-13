#ifndef HEADER_WasmSpawn
#define HEADER_WasmSpawn
/* wasm32-linux has no fork(): run `file argv...` with stdout (and stderr) redirected into a pipe via posix_spawnp.
 * rfd = read end (closed in the child), wfd = write end. stderr goes to the pipe if err_to_pipe, else to /dev/null.
 * Returns the child pid or -1. */
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdbool.h>
#include <sys/types.h>
#include <unistd.h>

extern char** environ;

static inline pid_t WasmSpawn_pipe(const char* file, char* const argv[], int rfd, int wfd, bool err_to_pipe) {
   posix_spawn_file_actions_t fa;
   pid_t pid = -1;
   if (posix_spawn_file_actions_init(&fa) != 0)
      return -1;
   int rc = posix_spawn_file_actions_addclose(&fa, rfd);
   if (!rc) rc = posix_spawn_file_actions_adddup2(&fa, wfd, STDOUT_FILENO);
   if (!rc) rc = err_to_pipe ? posix_spawn_file_actions_adddup2(&fa, wfd, STDERR_FILENO)
                             : posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
   if (!rc) rc = posix_spawn_file_actions_addclose(&fa, wfd);
   if (!rc) rc = posix_spawnp(&pid, file, &fa, NULL, argv, environ);
   posix_spawn_file_actions_destroy(&fa);
   return rc ? -1 : pid;
}
#endif
