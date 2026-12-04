#include "rc.h"

#if HAVE_RESTARTABLE_SYSCALLS

#include "system-bsd.c"

#elif defined(__human68k__)

#include <x68k/dos.h>
#include <errno.h>

extern void writeall(int fd, char *buf, size_t remain) {
	/* 端末（標準出力 1 / 標準エラー出力 2）の場合は \n を \r\n に展開 */
	if (fd == 1 || fd == 2) {
		char outbuf[2048];
		size_t o = 0;
		for (size_t i = 0; i < remain; i++) {
			if (buf[i] == '\n') {
				outbuf[o++] = '\r';
			}
			outbuf[o++] = buf[i];
			if (o >= sizeof(outbuf) - 2) {
				_dos_write(fd, outbuf, (int)o);
				o = 0;
			}
		}
		if (o > 0) {
			_dos_write(fd, outbuf, (int)o);
		}
	} else {
		while (remain > 0) {
			int written = _dos_write(fd, buf, (int)remain);
			if (written <= 0)
				break;
			buf += written;
			remain -= written;
		}
	}
	sigchk();
}

extern int rc_read(int fd, char *buf, size_t count) {
	int r = _dos_read(fd, buf, (int)count);
	if (r < 0) {
		switch (r) {
		case -6:  errno = EBADF; break;
		case -14: errno = EINVAL; break;
		default:  errno = EIO; break;
		}
		return -1;
	}
	return r;
}

#else

extern void writeall(int fd, char *buf, size_t remain) {
	int i;

	for (i = 0; remain > 0; buf += i, remain -= i)
		if ((i = write(fd, buf, remain)) <= 0)
			break; /* abort silently on errors in write() */
	sigchk();
}

#endif
