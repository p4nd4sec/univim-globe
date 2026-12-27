#include "daemon_lock.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#define DAEMON_LOCK_DIR ".config/univim"
#define DAEMON_LOCK_NAME "univim.lock"

bool daemon_lock_path(const char* home, char* buf, size_t n) {
  if (!home || !*home || !buf) return false;
  int written = snprintf(buf, n, "%s/" DAEMON_LOCK_DIR "/" DAEMON_LOCK_NAME, home);
  return written > 0 && (size_t) written < n;
}

static bool ensure_dir(const char* path) {
  if (mkdir(path, 0700) == 0 || errno == EEXIST) return true;
  return false;
}

bool daemon_lock_prepare_dir(const char* home) {
  if (!home || !*home) return false;
  char path[1024];
  if (snprintf(path, sizeof path, "%s/.config", home) >= (int) sizeof path) return false;
  if (!ensure_dir(path)) return false;
  if (snprintf(path, sizeof path, "%s/" DAEMON_LOCK_DIR, home) >= (int) sizeof path) return false;
  return ensure_dir(path);
}

bool daemon_lock_is_held(const char* path) {
  int fd = open(path, O_RDONLY);
  if (fd == -1) return false;

  struct flock probe = { .l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 0 };
  bool held = fcntl(fd, F_GETLK, &probe) == 0 && probe.l_type != F_UNLCK;
  close(fd);
  return held;
}
