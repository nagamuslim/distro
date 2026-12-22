#pragma once
#define SD_LISTEN_FDS_START 3
int sd_listen_fds(int unset_environment);
int sd_notify(int unset_environment, const char *state);
