/* A stand-in for /dev/udmabuf in user space, so that KWin can use its software renderer on a
   machine without any graphics device (test tool, not part of Lin09). A "dmabuf" is simply the memfd itself. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <linux/udmabuf.h>
#include <linux/dma-buf.h>
#define DEV "/dev/udmabuf"
#define OPEN(name) int name(const char *p, int f, ...) { static int (*real)(const char *, int, ...); if (!real) real = dlsym(RTLD_NEXT, #name); \
	mode_t m = 0; if (f & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, f); m = va_arg(a, mode_t); va_end(a); } \
	return real(p && !strcmp(p, DEV) ? "/dev/null" : p, f, m); }
OPEN(open) OPEN(open64)
int __open_2(const char *p, int f) { return open(p, f); }
int __open64_2(const char *p, int f) { return open64(p, f); }
int ioctl(int fd, unsigned long r, ...) {
	static int (*real)(int, unsigned long, ...); if (!real) real = dlsym(RTLD_NEXT, "ioctl");
	va_list a; va_start(a, r); void *arg = va_arg(a, void *); va_end(a);
	if (r == UDMABUF_CREATE) { struct udmabuf_create *c = arg; if (c->offset) { errno = EINVAL; return -1; } return fcntl(c->memfd, F_DUPFD_CLOEXEC, 3); }
	if (r == DMA_BUF_IOCTL_SYNC) return 0;
	return real(fd, r, arg); }
