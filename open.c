/* open.c: to insulate <fcntl.h> from the rest of rc. */

#include "rc.h"
#include <fcntl.h>

/*
   Opens a file with the necessary flags. Assumes the following
   declaration for redirtype:

	enum redirtype {
		rFrom, rCreate, rAppend, rHeredoc, rHerestring
	};
*/

#ifndef __human68k__
static const int mode_masks[] = {
	/* rFrom */	O_RDONLY,
	/* rCreate */	O_TRUNC | O_CREAT | O_WRONLY,
	/* rAppend */	O_APPEND | O_CREAT | O_WRONLY
};
#endif

#ifdef __human68k__
#include <x68k/dos.h>
#include <errno.h>

extern int rc_open(const char *name, redirtype m) {
	int fd;

	switch (m) {
	case rFrom:
		/* 読み込み専用でオープン */
		fd = _dos_open(name, 0);
		break;
	case rCreate:
		/* 新規作成（既存ファイルはサイズ0に切り詰め）、通常ファイル属性 (0x20) */
		fd = _dos_create(name, 0x20);
		break;
	case rAppend:
		/* 既存ファイルがあれば書き込みモード(1)で開き、末尾へシーク */
		fd = _dos_open(name, 1);
		if (fd >= 0) {
			_dos_seek(fd, 0, 2); /* SEEK_END */
		} else {
			/* 存在しなければ新規作成 */
			fd = _dos_create(name, 0x20);
		}
		break;
	default:
		panic("bad mode passed to rc_open");
		return -1;
	}

	if (fd < 0) {
		/* DOS エラーコードを errno に変換 */
		switch (fd) {
		case -2: errno = ENOENT; break;
		case -3: errno = ENOENT; break;
		case -4: errno = EMFILE; break;
		case -5: errno = EACCES; break;
		case -6: errno = EBADF;  break;
		default: errno = EIO;    break;
		}
		return -1;
	}
	return fd;
}
#else
/* 既存の UNIX 用 rc_open */
extern int rc_open(const char *name, redirtype m) {
	if ((unsigned) m >= arraysize(mode_masks))
		panic("bad mode passed to rc_open");
	return open(name, mode_masks[m], 0666);
}
#endif

/* make a file descriptor blocking. return value indicates whether
the descriptor was previously set to non-blocking. */

extern bool makeblocking(int fd) {
	int flags;

	if ((flags = fcntl(fd, F_GETFL)) == -1) {
		uerror("fcntl");
		rc_error(NULL);
	}
	if (! (flags & O_NONBLOCK))
		return FALSE;
	flags &= ~O_NONBLOCK;
	if (fcntl(fd, F_SETFL, (long) flags) == -1) {
		uerror("fcntl");
		rc_error(NULL);
	}
	return TRUE;
}

/* make a file descriptor the same pgrp as us.  Returns TRUE if
it changes anything. */

extern bool makesamepgrp(int fd) {
	pid_t grp;

	grp = getpgrp();

	if (tcgetpgrp(fd) == grp)
		return FALSE;

	if (tcsetpgrp(fd, grp) < 0) {
		uerror("tcsetgrp");
		return FALSE;
	}
	return TRUE;
}

/* rc_close() : wrapper for _dos_close() */
extern int rc_close(int fd) {
#ifdef __human68k__
	int r = _dos_close(fd);
	if (r < 0) {
		errno = (r == -6) ? EBADF : EINVAL;
		return -1;
	}
	return 0;
#else
	return close(fd);
#endif
}