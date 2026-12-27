#include "daemon_lock.h"

#include <assert.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void test_path(void) {
  char buf[256];
  assert(daemon_lock_path("/Users/x", buf, sizeof buf));
  assert(strcmp(buf, "/Users/x/.config/univim/univim.lock") == 0);
  // Not under /tmp: that is exactly what the periodic cleanup unlinks.
  assert(strstr(buf, "/tmp/") == NULL);

  assert(!daemon_lock_path(NULL, buf, sizeof buf));
  assert(!daemon_lock_path("", buf, sizeof buf));
  char tiny[8];
  assert(!daemon_lock_path("/Users/x", tiny, sizeof tiny));
}

static void test_prepare_dir_and_held(void) {
  char home[] = "/tmp/univim_lock_test_XXXXXX";
  assert(mkdtemp(home) != NULL);

  assert(daemon_lock_prepare_dir(home));
  assert(daemon_lock_prepare_dir(home)); // idempotent
  char dir[512];
  snprintf(dir, sizeof dir, "%s/.config/univim", home);
  struct stat st;
  assert(stat(dir, &st) == 0 && S_ISDIR(st.st_mode));

  char path[512];
  assert(daemon_lock_path(home, path, sizeof path));
  assert(!daemon_lock_is_held(path)); // missing file: no daemon

  int fd = open(path, O_CREAT | O_WRONLY, 0600);
  assert(fd != -1);
  assert(!daemon_lock_is_held(path)); // exists but unlocked: no daemon

  // fcntl locks are per process, so the holder must be a child.
  pid_t child = fork();
  assert(child != -1);
  if (child == 0) {
    struct flock lk = { .l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 0 };
    if (fcntl(fd, F_SETLK, &lk) == -1) _exit(1);
    pause();
    _exit(0);
  }
  usleep(100 * 1000);
  assert(daemon_lock_is_held(path));
  kill(child, SIGKILL);

  close(fd);
  unlink(path);
  rmdir(dir);
  snprintf(dir, sizeof dir, "%s/.config", home);
  rmdir(dir);
  rmdir(home);
}

int main(void) {
  test_path();
  test_prepare_dir_and_held();
  printf("daemon_lock tests passed\n");
  return 0;
}
