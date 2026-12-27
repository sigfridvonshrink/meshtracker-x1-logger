// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The C library's file calls, of which the X1 has none: each fails as the toolchain's own stand-ins do, which the linker
// warns about at every build when they are used. Only writing is real, and the Arduino core has that one.
#include <errno.h>
#include <sys/stat.h>

extern "C" {
int _close(int) { errno = ENOSYS; return -1; }
int _fstat(int, struct stat *) { errno = ENOSYS; return -1; }
int _getpid(void) { errno = ENOSYS; return -1; }
int _isatty(int) { errno = ENOSYS; return 0; }
int _kill(int, int) { errno = ENOSYS; return -1; }
int _lseek(int, int, int) { errno = ENOSYS; return -1; }
int _read(int, char *, int) { errno = ENOSYS; return -1; }
}
