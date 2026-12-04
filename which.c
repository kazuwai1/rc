/* which.c: check to see if a file is executable.

   This function was originally written with Maarten Litmaath's which.c as
   a template, but was changed in order to accommodate the possibility of
   rc's running setuid or the possibility of executing files not in the
   primary group. Much of this file has been re-vamped by Paul Haahr.
   I re-re-vamped the functions that Paul supplied to correct minor bugs
   and to strip out unneeded functionality.
*/

#include "rc.h"

#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>

#include "getgroups.h"

#define X_USR 0100
#define X_GRP 0010
#define X_OTH 0001
#define X_ALL (X_USR|X_GRP|X_OTH)

#ifndef __human68k__
static bool initialized = FALSE;
static uid_t uid;
static gid_t gid;

#if HAVE_GETGROUPS
static int ngroups;
static GETGROUPS_T *gidset;

/* determine whether gid lies in gidset */

static int ingidset(gid_t g) {
	int i;
	for (i = 0; i < ngroups; ++i)
		if (g == gidset[i])
			return 1;
	return 0;
}
#else
#define ingidset(g) (FALSE)
#endif
#endif

#ifdef __human68k__
/* test バッファ（十分なサイズ確保済み）に対し、そのまま、または拡張子を補完して実行可能ファイルを探す */
static char *find_with_ext(char *test, struct stat *stp) {
	static const char *extletter[] = { ".r", ".R", ".z", ".Z", ".x", ".X", NULL };
	size_t base_len = strlen(test);
	char *base;

	/* 1. 入力された名前のままチェック (例: ls.x や拡張子なしスクリプト) */
	if (rc_access(test, FALSE, stp))
		return test;

	/* ベースネーム（最後の '/', '\\', ':' の後ろ）を特定 */
	base = sjis_basename(test);

	/* 2. ベースネームに拡張子（'.'）がない場合のみ、.r -> .z -> .x を順に付与してチェック */
	if (strchr(base, '.') == NULL) {
		int i;
		for (i = 0; extletter[i] != NULL; i++) {
			strcpy(test + base_len, extletter[i]);
			if (rc_access(test, FALSE, stp))
				return test;
		}
		test[base_len] = '\0'; /* 見つからなければ元に戻す */
	}

	return NULL;
}
#endif

/*
   A home-grown access/stat. Does the right thing for group-executable files.
   Returns a bool instead of this -1 nonsense.
*/

bool rc_access(char *path, bool verbose, struct stat *stp) {
	int mask;
	if (stat(path, stp) != 0) {
		if (verbose) /* verbose flag only set for absolute pathname */
			uerror(path);
		return FALSE;
	}
#ifdef __human68k__
	(void)mask;
	/* Human68K 向け：通常のファイル（かつディレクトリでない）なら全て実行可能とする */
	if ((stp->st_mode & S_IFMT) == S_IFREG)
		return TRUE;
#else
	if (uid == 0)
		mask = X_ALL;
	else if (uid == stp->st_uid)
		mask = X_USR;
	else if (gid == stp->st_gid || ingidset(stp->st_gid))
		mask = X_GRP;
	else
		mask = X_OTH;
	if (((stp->st_mode & S_IFMT) == S_IFREG) && (stp->st_mode & mask))
		return TRUE;
#endif
	errno = EACCES;
	if (verbose)
		uerror(path);
	return FALSE;
}

/* return a full pathname by searching $path, and by checking the status of the file */

extern char *which(char *name, bool verbose) {
	static char *test = NULL;
	static size_t testlen = 0;
	List *path;
	int len;
	struct stat st;
	if (name == NULL)	/* no filename? can happen with "> foo" as a command */
		return NULL;
#ifndef __human68k__
		if (!initialized) {
		initialized = TRUE;
		uid = geteuid();
		gid = getegid();
#if HAVE_GETGROUPS
#if HAVE_POSIX_GETGROUPS
		ngroups = getgroups(0, (GETGROUPS_T *)0);
		if (ngroups < 0) {
			uerror("getgroups");
			rc_exit(1);
		}
#else
		ngroups = NGROUPS;
#endif
		if (ngroups) {	
			gidset = ealloc(ngroups * sizeof(GETGROUPS_T));
			getgroups(ngroups, gidset);
		}
#endif
	}
#endif
#ifdef __human68k__
	len = strlen(name);
	if (isabsolute(name) || sjis_has_pathsep(name)) {
		size_t need = len + 5; /* '\0' + 拡張子分(".x"等) */
		char *found;
		if (testlen < need) {
			efree(test);
			test = ealloc(testlen = need);
		}
		strcpy(test, name);
		found = find_with_ext(test, &st);
		if (found != NULL)
			return found;
		if (verbose)
			uerror(name);
		return NULL;
	}

	/* Human68K 向け $path ファイル探索実装 */
	for (path = varlookup("path"); path != NULL; path = path->n) {
		size_t need = strlen(path->w) + len + 5;
		char *found;
		if (testlen < need) {
			efree(test);
			test = ealloc(testlen = need);
		}
		if (*path->w == '\0') {
			strcpy(test, name);
		} else {
			char last;
			strcpy(test, path->w);
			last = sjis_last_ascii(test);
			if (last != '/' && last != '\\') {
				bool has_backslash = FALSE;
				const char *p = test;
				while (*p != '\0') {
					if (is_sjis_pair(p)) {
						p += 2;
					} else {
						if (*p == '\\')
							has_backslash = TRUE;
						p++;
					}
				}
				strcat(test, has_backslash ? "\\" : "/");
			}
			strcat(test, name);
		}

		found = find_with_ext(test, &st);
		if (found != NULL)
			return found;
	}
#else
	/* 元の UNIX 向け実装 */
	if (isabsolute(name)) /* absolute pathname? */
		return rc_access(name, verbose, &st) ? name : NULL;
	len = strlen(name);
	for (path = varlookup("path"); path != NULL; path = path->n) {
		size_t need = strlen(path->w) + len + 2; /* one for null terminator, one for the '/' */
		if (testlen < need) {
			efree(test);
			test = ealloc(testlen = need);
		}
		if (*path->w == '\0') {
			strcpy(test, name);
		} else {
			strcpy(test, path->w);
			if (!streq(test, "/")) /* "//" is special to POSIX */
				strcat(test, "/");
			strcat(test, name);
		}
		if (rc_access(test, FALSE, &st))
			return test;
	}
#endif

	if (verbose)
		fprint(2, RC "cannot find `%s'\n", name);
	return NULL;
}
