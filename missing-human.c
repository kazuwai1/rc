/* missing-human.c : Human68K (newlib) で不足している関数の代替・ダミー実装 */
#include <sys/types.h>
#include <sys/stat.h>
#include <setjmp.h>
#include <errno.h>

/* 1. sigsetjmp / siglongjmp -> setjmp / longjmp への置換 */
/* (jbwrap.h での型不整合を回避するため、キャストを伴うマクロか実関数として定義) */
int _missing_sigsetjmp(jmp_buf env, int savemask) {
    return setjmp(env);
}
void _missing_siglongjmp(jmp_buf env, int val) {
    longjmp(env, val);
}

/* 2. umask のダミー化 (Human68Kには存在しないため、常に固定値を返すか何もしない) */
mode_t umask(mode_t mask) {
    return 0;
}

/* 3. ジョブコントロール関連 (setpgid, getpgrp, tcgetpgrp, tcsetpgrp) のダミー化 */
int setpgid(pid_t pid, pid_t pgid) { return 0; }
pid_t getpgrp(void) { return 1; }
pid_t tcgetpgrp(int fd) { return 1; }
int tcsetpgrp(int fd, pid_t pgid) { return 0; }

/* 4. lstat -> stat へのマッピング (Human68Kにはシンボリックリンクがないため) */
int lstat(const char *path, struct stat *buf) {
    return stat(path, buf);
}

/* 5. ユーザ・グループ権限関連 (geteuid, getegid, getgroups) のダミー化 (常にroot、グループなし) */
uid_t geteuid(void) { return 0; }
gid_t getegid(void) { return 0; }
int getgroups(int size, gid_t list[]) { return 0; }

/* 6. sigaction のダミー化 */
int sigaction(int signum, const void *act, void *oldact) { return 0; }

/* 7. pipe のダミー化 (Human68Kのマルチプロセス制限に基づく暫定措置。必要に応じて後ほど要検証) */
int pipe(int pipefd[2]) {
    errno = ENOSYS;
    return -1;
}
