/* redir.c: code for opening files and piping heredocs after fork but before exec. */

#include "rc.h"

#ifdef __human68k__
#include <x68k/dos.h>
#include <errno.h>
static int make_heretmp(const char *data, size_t len, char **out_path);
static void register_tmpfile(int target, char *path);
#endif

/*
   Walk the redirection queue, and open files and dup2 to them. Also,
   here-documents are treated here by dumping them down a pipe. (this
   should make here-documents fast on systems with lots of memory which
   do pipes right. Under sh, a file is copied to /tmp, and then read
   out of /tmp again. I'm interested in knowing how much faster, say,
   shar runs when unpacking when invoked with rc instead of sh. On my
   sun4/280, it runs in about 60-75% of the time of sh for unpacking
   the rc source distribution.)
*/

extern void doredirs() {
	List *fname;
	int fd;
	Rq *r;
	for (r = redirq; r != NULL; r = r->n) {
		switch(r->r->type) {
		default:
			panic("unexpected node in doredirs");
			/* NOTREACHED */
		case nRedir:
			if (r->r->u[0].i == rHerestring) {
				fname = flatten(glom(r->r->u[2].p)); /* fname is really a string */
#ifdef __human68k__
				{
					char *tmppath = NULL;
					const char *str = (fname != NULL) ? fname->w : "";
					fd = make_heretmp(str, strlen(str), &tmppath);
					if (fd < 0) {
						uerror("heredoc");
						rc_error(NULL);
					}
					if (mvfd(fd, r->r->u[1].i) < 0) {
						unlink(tmppath);
						efree(tmppath);
						rc_error(NULL);
					}
					register_tmpfile(r->r->u[1].i, tmppath);
				}
#else
				int p[2];
				if (pipe(p) < 0) {
					uerror("pipe");
					rc_error(NULL);
				}
				if (rc_fork() == 0) { /* child writes to pipe */
					setsigdefaults(FALSE);
					rc_close(p[0]);
					if (fname != NULL)
						writeall(p[1], fname->w, strlen(fname->w));
					exit(0);
				} else {
					rc_close(p[1]);
					if (mvfd(p[0], r->r->u[1].i) < 0)
						rc_error(NULL);
				}
#endif
			} else {
				fname = glob(glom(r->r->u[2].p));
				if (fname == NULL)
					rc_error("null filename in redirection");
				if (fname->n != NULL)
					rc_error("multi-word filename in redirection");
				switch (r->r->u[0].i) {
				default:
					panic("unexpected node in doredirs");
					/* NOTREACHED */
				case rCreate: case rAppend: case rFrom:
					fd = rc_open(fname->w, r->r->u[0].i);
					break;
				}
				if (fd < 0) {
					uerror(fname->w);
					rc_error(NULL);
				}
				if (mvfd(fd, r->r->u[1].i) < 0)
					rc_error(NULL);
			}
			break;
		case nDup:
#ifdef __human68k__
			if (r->r->u[2].i == -1)
				rc_close(r->r->u[1].i);
			else if (r->r->u[2].i != r->r->u[1].i) {
				if (rc_dup2(r->r->u[2].i, r->r->u[1].i) < 0) {
					uerror("dup2");
					rc_error(NULL);
				}
			}
#else
			if (r->r->u[2].i == -1)
				rc_close(r->r->u[1].i);
			else if (r->r->u[2].i != r->r->u[1].i) {
				if (dup2(r->r->u[2].i, r->r->u[1].i) < 0) {
					uerror("dup2");
					rc_error(NULL);
				}
			}
#endif
		}
	}
	redirq = NULL;
}

#ifdef __human68k__
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>

#define MAX_SAVED_FDS 32
#define MAX_REDIR_DEPTH 16

static struct {
	int orig_fd;     /* 元の FD 番号 (0, 1, 2 など) */
	int saved_fd;    /* dup() で退避した番号 (-1 なら元々閉じていた) */
	char *tmpfile;   /* 一時ファイルパス (NULL ならなし) */
} saved_fds[MAX_SAVED_FDS];

static int num_saved_fds = 0;
static int depth_markers[MAX_REDIR_DEPTH];
static int redir_depth = 0;
static unsigned int tmp_seq = 0;

/* 一時ファイルを作成して書き込み、読み取り用 FD を返す */
static int make_heretmp(const char *data, size_t len, char **out_path) {
	const char *tmpdir = getenv("TEMP");
	char path[128];
	int fd;
	size_t dlen;

	if (tmpdir == NULL || *tmpdir == '\0')
		tmpdir = getenv("TMP");

	if (tmpdir != NULL && *tmpdir != '\0') {
		dlen = strlen(tmpdir);
		if (tmpdir[dlen - 1] == '/' || tmpdir[dlen - 1] == '\\')
			snprintf(path, sizeof(path), "%src%04x%02x.tmp", tmpdir, (unsigned int)getpid() & 0xffff, tmp_seq++ & 0xff);
		else
			snprintf(path, sizeof(path), "%s/rc%04x%02x.tmp", tmpdir, (unsigned int)getpid() & 0xffff, tmp_seq++ & 0xff);
	} else {
		snprintf(path, sizeof(path), "rc%04x%02x.tmp", (unsigned int)getpid() & 0xffff, tmp_seq++ & 0xff);
	}

	fd = rc_open(path, rCreate);
	if (fd < 0)
		return -1;

	if (data != NULL && len > 0)
		writeall(fd, (char *)data, len);
	rc_close(fd);

	fd = rc_open(path, rFrom);
	if (fd < 0) {
		unlink(path);
		return -1;
	}

	*out_path = ecpy(path); /* ealloc で確保（エラー時も自動回収される） */
	return fd;
}

/* 現在の階層で退避されている target FD に一時ファイルパスを紐付ける */
static void register_tmpfile(int target, char *path) {
	int i, base = (redir_depth > 0) ? depth_markers[redir_depth - 1] : 0;
	for (i = num_saved_fds - 1; i >= base; i--) {
		if (saved_fds[i].orig_fd == target) {
			if (saved_fds[i].tmpfile != NULL) {
				unlink(saved_fds[i].tmpfile);
				efree(saved_fds[i].tmpfile);
			}
			saved_fds[i].tmpfile = path;
			return;
		}
	}
}

extern void savedirs(void) {
	Rq *r;
	int base;

	if (redir_depth >= MAX_REDIR_DEPTH)
		panic("redirection nesting too deep");

	base = num_saved_fds;
	depth_markers[redir_depth++] = base;

	for (r = redirq; r != NULL; r = r->n) {
		int target = r->r->u[1].i;
		int i;
		bool already = FALSE;

		for (i = base; i < num_saved_fds; i++) {
			if (saved_fds[i].orig_fd == target) {
				already = TRUE;
				break;
			}
		}
		if (already || num_saved_fds >= MAX_SAVED_FDS)
			continue;

		saved_fds[num_saved_fds].orig_fd = target;
		saved_fds[num_saved_fds].saved_fd = rc_dup(target);
		saved_fds[num_saved_fds].tmpfile = NULL;
		num_saved_fds++;
	}
}

extern void undoredirs(void) {
	int i, base;

	if (redir_depth <= 0)
		return;

	base = depth_markers[--redir_depth];

	for (i = num_saved_fds - 1; i >= base; i--) {
		int orig = saved_fds[i].orig_fd;
		int saved = saved_fds[i].saved_fd;
		if (saved >= 0) {
			rc_dup2(saved, orig);
			rc_close(saved);
		} else if (orig > 2) {
			rc_close(orig);
		}
		/* FD を元に戻してクローズした直後に一時ファイルを削除 */
		if (saved_fds[i].tmpfile != NULL) {
			unlink(saved_fds[i].tmpfile);
			efree(saved_fds[i].tmpfile);
			saved_fds[i].tmpfile = NULL;
		}
	}
	num_saved_fds = base;
}

extern void undoredirs_all(void) {
	redirq = NULL;
	while (redir_depth > 0) {
		undoredirs();
	}
}

/* target_fd の現在の向き先を退避し、新規一時ファイル(rCreate)に差し替える。
   復元とファイル削除は通常の undoredirs() / undoredirs_all() で自動実行される。
   戻り値: 0 (成功), -1 (失敗)。out_path には一時ファイルパスが格納される。 */
extern int push_tmp_redir(int target_fd, char **out_path) {
	const char *tmpdir = getenv("TEMP");
	char path[128];
	int fd, saved;
	size_t dlen;

	if (redir_depth >= MAX_REDIR_DEPTH || num_saved_fds >= MAX_SAVED_FDS)
		return -1;

	if (tmpdir == NULL || *tmpdir == '\0')
		tmpdir = getenv("TMP");

	if (tmpdir != NULL && *tmpdir != '\0') {
		dlen = strlen(tmpdir);
		if (tmpdir[dlen - 1] == '/' || tmpdir[dlen - 1] == '\\')
			snprintf(path, sizeof(path), "%src%04x%02x.tmp", tmpdir, (unsigned int)getpid() & 0xffff, tmp_seq++ & 0xff);
		else
			snprintf(path, sizeof(path), "%s/rc%04x%02x.tmp", tmpdir, (unsigned int)getpid() & 0xffff, tmp_seq++ & 0xff);
	} else {
		snprintf(path, sizeof(path), "rc%04x%02x.tmp", (unsigned int)getpid() & 0xffff, tmp_seq++ & 0xff);
	}

	fd = rc_open(path, rCreate);
	if (fd < 0)
		return -1;

	saved = rc_dup(target_fd);
	if (mvfd(fd, target_fd) < 0) {
		if (saved >= 0)
			rc_close(saved);
		unlink(path);
		return -1;
	}

	depth_markers[redir_depth++] = num_saved_fds;
	saved_fds[num_saved_fds].orig_fd = target_fd;
	saved_fds[num_saved_fds].saved_fd = saved;
	saved_fds[num_saved_fds].tmpfile = ecpy(path);
	if (out_path != NULL)
		*out_path = saved_fds[num_saved_fds].tmpfile;
	num_saved_fds++;
	return 0;
}

/* path を rFrom で開き、target_fd の現在の向き先を退避して差し替える。
   undoredirs() で元の FD に戻り、path も自動削除される。 */
extern int push_file_redir(int target_fd, const char *path) {
	int fd, saved;

	if (redir_depth >= MAX_REDIR_DEPTH || num_saved_fds >= MAX_SAVED_FDS)
		return -1;

	fd = rc_open(path, rFrom);
	if (fd < 0)
		return -1;

	saved = rc_dup(target_fd);
	if (mvfd(fd, target_fd) < 0) {
		if (saved >= 0)
			rc_close(saved);
		rc_close(fd);
		return -1;
	}

	depth_markers[redir_depth++] = num_saved_fds;
	saved_fds[num_saved_fds].orig_fd = target_fd;
	saved_fds[num_saved_fds].saved_fd = saved;
	saved_fds[num_saved_fds].tmpfile = ecpy(path);
	num_saved_fds++;
	return 0;
}

extern char *detach_top_tmpfile(void) {
	char *p = NULL;
	if (num_saved_fds > 0) {
		p = saved_fds[num_saved_fds - 1].tmpfile;
		saved_fds[num_saved_fds - 1].tmpfile = NULL;
	}
	return p;
}
#endif