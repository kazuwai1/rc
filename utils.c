/* utils.c: functions of general utility */

#include "rc.h"

#include <errno.h>
#include <setjmp.h>

#include "jbwrap.h"

#ifdef __human68k__
#include <x68k/dos.h>
#include <errno.h>
#endif
/* print error with line number on noninteractive shells (i.e., scripts) */

extern void pr_error(char *s, int offset) {
	if (s != NULL) {
		if (interactive)
			fprint(2, RC "%s\n", s);
		else
			fprint(2, RC "line %d: %s\n", lineno + offset, s);
	}
}

/* our perror */

extern void uerror(char *s) {
	char *err;

	err = strerror(errno);
	if (!err) err = "unknown error";

	if (s)
		fprint(2, RC "%s: %s\n", s, err);
	else
		fprint(2, RC "%s\n", err);
}

/* Die horribly. This should never get called. Please let me know if it does. */

#define PANICMSG "rc panic: "

extern void panic(char *s) {
	writeall(2, PANICMSG, conststrlen(PANICMSG));
	writeall(2, s, strlen(s));
	writeall(2, "!\n", 2);
	exit(1);
}

/* ascii -> unsigned conversion routines. -1 indicates conversion error. */

extern int n2u(char *s, unsigned int base) {
	unsigned int i;
	for (i = 0; *s != '\0'; s++) {
		unsigned int j = (unsigned int) *s - '0';
		if (j >= base) /* small hack with unsigned ints -- one compare for range test */
			return -1;
		i = i * base + j;
	}
	return (int) i;
}

/* The last word in portable ANSI: a strcmp wrapper for qsort */

extern int starstrcmp(const void *s1, const void *s2) {
	return strcmp(*(char * const *)s1, *(char * const *)s2);
}

/* tests to see if pathname begins with "/", "./", or "../" */

#ifdef __human68k__
#include <ctype.h>

extern bool isabsolute(char *path) {
	if (isalpha((unsigned char)path[0]) && path[1] == ':')
		return TRUE; /* c:cmd や c:/cmd は $path 検索しない */
	return path[0] == '/' || (path[0] == '.' && (path[1] == '/' || (path[1] == '.' && path[2] == '/')));
}
#else
extern bool isabsolute(char *path) {
	return path[0] == '/' || (path[0] == '.' && (path[1] == '/' || (path[1] == '.' && path[2] == '/')));
}
#endif

/* duplicate a fd and close the old one only if necessary */

#ifdef __human68k__
extern int mvfd(int i, int j) {
	if (i != j) {
		int s = rc_dup2(i, j);
		rc_close(i);
		return s;
	}
	return 0;
}
#else
extern int mvfd(int i, int j) {
	if (i != j) {
		int s = dup2(i, j);
		rc_close(i);
		return s;
	}
	return 0;
}
#endif

#ifdef __human68k__
extern int rc_dup(int fd) {
	int r = _dos_dup(fd);
	if (r < 0) {
		errno = (r == -6) ? EBADF : EINVAL;
		return -1;
	}
	return r;
}

extern int rc_dup2(int oldfd, int newfd) {
	int r;
	if (oldfd == newfd) {
		/* oldfd が有効か確認 */
		int tmp = _dos_dup(oldfd);
		if (tmp < 0) {
			errno = EBADF;
			return -1;
		}
		rc_close(tmp);
		return newfd;
	}
	r = _dos_dup2(oldfd, newfd);
	if (r < 0) {
		errno = (r == -6) ? EBADF : EINVAL;
		return -1;
	}
	return newfd;
}
#else
extern int rc_dup(int fd) {
	return dup(fd);
}

extern int rc_dup2(int oldfd, int newfd) {
	return dup2(oldfd, newfd);
}
#endif