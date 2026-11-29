/* walk.c: walks the parse tree. */

#include "rc.h"

#include <signal.h>
#include <setjmp.h>
#ifndef __human68k__
#include <termios.h>
#else
#include <x68k/dos.h>
#include <limits.h>
#include "spawn.h"
static void dosubshell(Node *);
#endif
#include <unistd.h>

#include "jbwrap.h"
#include "wait.h"

/*
   global which indicates whether rc is executing a test;
   used by rc -e so that if (false) does not exit.
*/
bool cond = FALSE;

static bool haspreredir(Node *);
static bool isallpre(Node *);
#ifndef __human68k__
static bool dofork(bool);
#endif
static void dopipe(Node *);
static void loop_body(Node* n);

/* Tail-recursive version of walk() */

#define WALK(x, y) { n = x; parent = y; goto top; }

/* walk the parse-tree. "obvious". */

extern bool walk(Node *n, bool parent) {
top:	sigchk();
	if (n == NULL) {
		if (!parent)
			exit(0);
		set(TRUE);
		return TRUE;
	}
	switch (n->type) {
	case nArgs: case nBackq: case nConcat: case nCount:
	case nFlat: case nLappend: case nRedir: case nVar:
	case nVarsub: case nWord:
		exec(glob(glom(n)), parent);	/* simple command */
		break;
	case nBody:
		walk(n->u[0].p, TRUE);
		WALK(n->u[1].p, parent);
		/* WALK doesn't fall through */
	case nNowait:
#ifdef __human68k__
		rc_error("background execution is not supported");
		/* NOTREACHED */
#else
	{
		int pid;
		if ((pid = rc_fork()) == 0) {
#if defined(RC_JOB) && defined(SIGTTOU) && defined(SIGTTIN) && defined(SIGTSTP)
			setsigdefaults(FALSE);
			rc_signal(SIGTTOU, SIG_IGN);	/* Berkeleyized version: put it in a new pgroup. */
			rc_signal(SIGTTIN, SIG_IGN);
			rc_signal(SIGTSTP, SIG_IGN);
			setpgid(0, getpid());
#else
			setsigdefaults(TRUE);		/* ignore SIGINT, SIGQUIT, SIGTERM */
#endif
			mvfd(rc_open("/dev/null", rFrom), 0);
			walk(n->u[0].p, FALSE);
			exit(getstatus());
		}
		if (interactive)
			fprint(2, "%d\n", pid);
		varassign("apid", word(nprint("%d", pid), NULL), FALSE);
		redirq = NULL; /* kill pre-redir queue */
		break;
	}
#endif
	case nAndalso: {
		bool oldcond = cond;
		cond = TRUE;
		if (walk(n->u[0].p, TRUE)) {
			cond = oldcond;
			WALK(n->u[1].p, parent);
		} else
			cond = oldcond;
		break;
	}
	case nOrelse: {
		bool oldcond = cond;
		cond = TRUE;
		if (!walk(n->u[0].p, TRUE)) {
			cond = oldcond;
			WALK(n->u[1].p, parent);
		} else
			cond = oldcond;
		break;
	}
	case nBang:
		set(!walk(n->u[0].p, TRUE));
		break;
	case nIf: {
		bool oldcond = cond;
		Node *true_cmd = n->u[1].p, *false_cmd = NULL;
		if (true_cmd != NULL && true_cmd->type == nElse) {
			false_cmd = true_cmd->u[1].p;
			true_cmd = true_cmd->u[0].p;
		}
		cond = TRUE;
		if (!walk(n->u[0].p, TRUE))
			true_cmd = false_cmd; /* run the else clause */
		cond = oldcond;
		WALK(true_cmd, parent);
	}
	case nWhile: {
		Jbwrap break_jb;
		Edata  break_data;
		Estack break_stack;
		bool testtrue;
		const bool oldcond = cond;
		cond = TRUE;
		if (!walk(n->u[0].p, TRUE)) { /* prevent spurious breaks inside test */
			cond = oldcond;
			break;
		}
		cond = oldcond;
		if (sigsetjmp(break_jb.j, 1))
			break;
		break_data.jb = &break_jb;
		except(eBreak, break_data, &break_stack);

		cond = oldcond;
		do {
			Edata  iter_data;
			Estack iter_stack;
			iter_data.b = newblock();
			except(eArena, iter_data, &iter_stack);
			loop_body(n->u[1].p);
			cond = TRUE;
			testtrue = walk(n->u[0].p, TRUE);
			cond = oldcond;
			unexcept(eArena);
		} while (testtrue);
		cond = oldcond;
		unexcept(eBreak);
		break;
	}
	case nForin: {
		List *var = glom(n->u[0].p);
		List *l = listcpy(glob(glom(n->u[1].p)), nalloc);
		Jbwrap break_jb;
		Edata  break_data;
		Estack break_stack;
		if (sigsetjmp(break_jb.j, 1))
			break;
		break_data.jb = &break_jb;
		except(eBreak, break_data, &break_stack);

		for (; l != NULL; l = l->n) {
			Edata  iter_data;
			Estack iter_stack;
			assign(var, word(l->w, NULL), FALSE);
			iter_data.b = newblock();
			except(eArena, iter_data, &iter_stack);
			loop_body(n->u[2].p);
			unexcept(eArena);
		}
		unexcept(eBreak);
		pop_cmdarg(TRUE);
		break;
	}
	case nSubshell:
#ifdef __human68k__
		dosubshell(n);
#else
		if (dofork(TRUE)) {
			setsigdefaults(FALSE);
			walk(n->u[0].p, FALSE);
			rc_exit(getstatus());
		}
#endif
		break;
	case nAssign:
		if (n->u[0].p == NULL)
			rc_error("null variable name");
		assign(glom(n->u[0].p), glob(glom(n->u[1].p)), FALSE);
		pop_cmdarg(TRUE);
		break;
	case nPipe:
		dopipe(n);
		break;
	case nNewfn: {
		List *l = glom(n->u[0].p);
		if (l == NULL)
			rc_error("null function name");
		while (l != NULL) {
			if (dashex)
				prettyprint_fn(2, l->w, n->u[1].p);
			fnassign(l->w, n->u[1].p);
			l = l->n;
		}
		set(TRUE);
		pop_cmdarg(TRUE);
		break;
	}
	case nRmfn: {
		List *l = glom(n->u[0].p);
		while (l != NULL) {
			if (dashex)
				fprint(2, "fn %S\n", l->w);
			fnrm(l->w);
			l = l->n;
		}
		set(TRUE);
		pop_cmdarg(TRUE);
		break;
	}
	case nDup:
		redirq = NULL;
		break; /* Null command */
	case nMatch: {
		List *a = glob(glom(n->u[0].p)), *b = glom(n->u[1].p);
		if (dashex)
			fprint(2, (a != NULL && a->n != NULL) ? "~ (%L) %L\n" : "~ %L %L\n", a, " ", b, " ");
		set(lmatch(a, b));
		pop_cmdarg(TRUE);
		break;
	}
	case nSwitch: {
		List *v = glom(n->u[0].p);
		while (1) {
			do {
				n = n->u[1].p;
				if (n == NULL) {
					pop_cmdarg(TRUE);
					return istrue();
				}
			} while (n->u[0].p == NULL || n->u[0].p->type != nCase);
			if (lmatch(v, glom(n->u[0].p->u[0].p))) {
				for (n = n->u[1].p; n != NULL && (n->u[0].p == NULL || n->u[0].p->type != nCase); n = n->u[1].p)
					walk(n->u[0].p, TRUE);
				break;
			}
		}
		pop_cmdarg(TRUE);
		break;
	}
	case nPre: {
		List *v;
		if (n->u[0].p->type == nRedir || n->u[0].p->type == nDup) {
#ifdef __human68k__
			bool is_outermost = (redirq == NULL);
			qredir(n->u[0].p);
			if (haspreredir(n->u[1].p)) {
				walk(n->u[1].p, parent);
			} else {
				savedirs();
				doredirs();
				walk(n->u[1].p, parent);
			}
			if (is_outermost) {
				undoredirs();
			}
#else
			if (redirq == NULL && !dofork(parent)) /* subshell on first preredir */
				break;
			setsigdefaults(FALSE);
			qredir(n->u[0].p);
			if (!haspreredir(n->u[1].p))
				doredirs(); /* no more preredirs, empty queue */
			walk(n->u[1].p, FALSE);
			rc_exit(getstatus());
			/* NOTREACHED */
#endif
		} else if (n->u[0].p->type == nAssign) {
			if (isallpre(n->u[1].p)) {
				walk(n->u[0].p, TRUE);
				WALK(n->u[1].p, parent);
			} else {
				Estack e;
				Edata var;
				v = glom(n->u[0].p->u[0].p);
				assign(v, glob(glom(n->u[0].p->u[1].p)), TRUE);
				var.name = v->w;
				except(eVarstack, var, &e);
				walk(n->u[1].p, parent);
				varrm(v->w, TRUE);
				unexcept(eVarstack);
				pop_cmdarg(TRUE);
			}
		} else
			panic("unexpected node in preredir section of walk");
		break;
	}
	case nBrace:
		if (n->u[1].p == NULL) {
			WALK(n->u[0].p, parent);
		}
#ifdef __human68k__
		else {
			Node *ep;
			for (ep = n->u[1].p; ep != NULL; ep = ep->u[1].p) {
				qredir(ep->u[0].p);
			}
			savedirs();
			doredirs();
			walk(n->u[0].p, parent);
			undoredirs();
		}
#else
		else if (dofork(parent)) {
			setsigdefaults(FALSE);
			walk(n->u[1].p, TRUE); /* Do redirections */
			redirq = NULL;   /* Reset redirection queue */
			walk(n->u[0].p, FALSE); /* Do commands */
			rc_exit(getstatus());
			/* NOTREACHED */
		}
#endif
		break;
	case nEpilog:
		qredir(n->u[0].p);
		if (n->u[1].p != NULL) {
			WALK(n->u[1].p, parent); /* Do more redirections. */
		} else {
			doredirs();	/* Okay, we hit the bottom. */
		}
		break;
	case nNmpipe:
		rc_error("named pipes cannot be executed as commands");
		/* NOTREACHED */
	default:
		panic("unknown node in walk");
		/* NOTREACHED */
	}
	return istrue();
}

/* checks to see whether there are any pre-redirections left in the tree */

static bool haspreredir(Node *n) {
	while (n != NULL && n->type == nPre) {
		if (n->u[0].p->type == nDup || n->u[0].p->type == nRedir)
			return TRUE;
		n = n->u[1].p;
	}
	return FALSE;
}

/* checks to see whether a subtree is all pre-command directives, i.e., assignments and redirs only */

static bool isallpre(Node *n) {
	while (n != NULL && n->type == nPre)
		n = n->u[1].p;
	return n == NULL || n->type == nRedir || n->type == nAssign || n->type == nDup;
}

#ifndef __human68k__
/*
   A code-saver. Forks, child returns (for further processing in walk()), and the parent
   waits for the child to finish, setting $status appropriately.
*/
static bool dofork(bool parent) {
	int pid, sp;
	struct termios t;

	if (interactive) {
		tcgetattr(0, &t);
	}
	if (!parent || (pid = rc_fork()) == 0)
		return TRUE;
	redirq = NULL; /* clear out the pre-redirection queue in the parent */
	rc_wait4(pid, &sp, TRUE);
	if (interactive && WIFSIGNALED(sp)) {
		tcsetattr(0, TCSANOW, &t);
	}
	setstatus(-1, sp);
	sigchk();
	return FALSE;
}
#endif

static void dopipe(Node *n) {
#ifdef __human68k__
	Node *stages[MAX_PIPELINE];
	int out_fds[MAX_PIPELINE];
	int in_fds[MAX_PIPELINE];
	int statuses[MAX_PIPELINE];
	Node *r;
	int count = 0, k;
	char *prev_tmp = NULL;

	/* 右から左へ繋がっている nPipe チェーンを配列に収集する */
	for (r = n; r != NULL && r->type == nPipe; r = r->u[2].p) {
		if (count + 1 >= MAX_PIPELINE)
			rc_error("pipe too long");
		stages[count] = r->u[3].p;   /* 右側のコマンド */
		out_fds[count] = r->u[0].i;  /* 前段の出力先 FD (通常 1) */
		in_fds[count] = r->u[1].i;   /* この段の入力元 FD (通常 0) */
		count++;
	}
	/* 最左端のコマンドを末尾に格納 */
	stages[count] = r;

	/* 左から右へ (idx = count から 0 まで) 直列実行する */
	for (k = 0; k <= count; k++) {
		int idx = count - k;
		bool has_prev = (k > 0);
		bool has_next = (k < count);
		char *next_tmp = NULL;
		int out_fd = has_next ? out_fds[idx - 1] : 1;
		int in_fd  = has_prev ? in_fds[idx] : 0;

		/* 1. 次の段がある場合は、出力先 FD を新しい一時ファイルに向ける */
		if (has_next) {
			if (push_tmp_redir(out_fd, &next_tmp) < 0) {
				if (prev_tmp != NULL) {
					unlink(prev_tmp);
					efree(prev_tmp);
				}
				uerror("pipe temp");
				rc_error(NULL);
			}
			/* この段の undoredirs() で消されないよう所有権を取り出す */
			next_tmp = detach_top_tmpfile();
		}

		/* 2. 前の段がある場合は、prev_tmp を入力元 FD に割り当てる */
		if (has_prev) {
			if (push_file_redir(in_fd, prev_tmp) < 0) {
				if (has_next)
					undoredirs(); /* out_fd を復元 */
				if (next_tmp != NULL) {
					unlink(next_tmp);
					efree(next_tmp);
				}
				unlink(prev_tmp);
				efree(prev_tmp);
				uerror("pipe input");
				rc_error(NULL);
			}
			/* push_file_redir が prev_tmp の削除責任を引き継いだのでローカルは解放 */
			efree(prev_tmp);
			prev_tmp = NULL;
		}

		/* 3. このステージのコマンドを実行（parent = TRUE でプロセス内実行） */
		redirq = NULL;
		walk(stages[idx], TRUE);
		statuses[k] = getstatus();

		/* 4. 積んだのと逆順（LIFO）で undoredirs() を呼ぶ */
		if (has_prev)
			undoredirs(); /* prev_tmp はここで閉じて自動削除される */
		if (has_next)
			undoredirs(); /* out_fd が復元され、next_tmp は残る */

		prev_tmp = next_tmp;
		sigchk();
	}

	if (prev_tmp != NULL) {
		unlink(prev_tmp);
		efree(prev_tmp);
	}

	/* パイプライン全体の $status 配列を設定 */
	setpipestatuslength(count + 1);
	for (k = 0; k <= count; k++) {
		setpipestatus(k, -1, statuses[k]);
	}
	sigchk();
#else
	int i, j, sp, pid, fd_prev, fd_out, pids[MAX_PIPELINE], p[2];
	bool intr;
	Node *r;
	struct termios t;

	if (interactive) {
		tcgetattr(0, &t);
	}
		fd_prev = fd_out = 1;
	for (r = n, i = 0; r != NULL && r->type == nPipe; r = r->u[2].p, i++) {
		if (i + 1 >= MAX_PIPELINE)
			rc_error("pipe too long");
		if (pipe(p) < 0) {
			uerror("pipe");
			rc_error(NULL);
		}
		if ((pid = rc_fork()) == 0) {
			setsigdefaults(FALSE);
			redirq = NULL; /* clear preredir queue */
			mvfd(p[0], r->u[1].i);
			if (fd_prev != 1)
				mvfd(fd_prev, fd_out);
			rc_close(p[1]);
			walk(r->u[3].p, FALSE);
			exit(getstatus());
		}
		if (fd_prev != 1)
			rc_close(fd_prev); /* parent must close all pipe fd's */
		pids[i] = pid;
		fd_prev = p[1];
		fd_out = r->u[0].i;
		rc_close(p[0]);
	}
	if ((pid = rc_fork()) == 0) {
		setsigdefaults(FALSE);
		mvfd(fd_prev, fd_out);
		walk(r, FALSE);
		exit(getstatus());
		/* NOTREACHED */
	}
	redirq = NULL; /* clear preredir queue */
	rc_close(fd_prev);
	pids[i++] = pid;

	/* collect statuses */

	intr = FALSE;
	setpipestatuslength(i);
	for (j = 0; j < i; j++) {
		rc_wait4(pids[j], &sp, TRUE);
		setpipestatus(j, -1, sp);
		intr |= WIFSIGNALED(sp);
	}
	if (interactive && intr) {
		tcsetattr(0, TCSANOW, &t);
	}
		sigchk();
#endif
}

/* From http://en.cppreference.com/w/c/program/setjmp
 * According to the C standard setjmp() must appear only in the following 4 constructs:
 *   1. switch (setjmp(args)) {statements}
 *   2. if (setjmp(args) == Const) {statements} with any of
 *             operators: ==, !=, <, >, <=, >=
 *   3. while (! setjmp(args)) {statements}
 *   4. setjmp(args);
*/
static void loop_body(Node* nd)
{
	Node *volatile n = nd;
	Jbwrap cont_jb;
	Edata  cont_data;
	Estack cont_stack;

	if (sigsetjmp(cont_jb.j, 1) == 0) {
		cont_data.jb = &cont_jb;
		except(eContinue, cont_data, &cont_stack);
		walk(n, TRUE);
		unexcept(eContinue);
	}
}

#ifdef __human68k__
static void dosubshell(Node *n) {
	char *tmpfile = NULL;
	char *rc_path;
	char saved_cwd[256];
	int saved_drv;
	char *av[3];
	int ret;

	/* 1. FD 1 を一時ファイルへ切り替え、変数・関数・AST をダンプ */
	if (push_tmp_redir(1, &tmpfile) < 0) {
		uerror("subshell temp");
		rc_error(NULL);
	}
	whatare_all_vars(TRUE, TRUE);

	/* 親の sigexit ハンドラをサブシェル側で無効化 */
	fprint(1, "fn sigexit\n");

	/* サブシェル内のコマンド本体（AST）を出力 */
	if (n->u[0].p != NULL)
		fprint(1, "%T\n", n->u[0].p);

	/* 一時ファイルパスを取り出し、FD 1 を元に戻す */
	tmpfile = detach_top_tmpfile();
	undoredirs();

	/* 2. 自分自身（rc.x）の実行パスを解決 */
	rc_path = which(rc_progname, FALSE);
	if (rc_path == NULL)
		rc_path = rc_progname;

	/* 3. カレントドライブ・ディレクトリの退避 */
	saved_drv = _dos_curdrv();
	if (getcwd(saved_cwd, sizeof(saved_cwd)) == NULL)
		saved_cwd[0] = '\0';

	/* 4. サブシェルを別プロセスとして同期実行 */
	av[0] = rc_path;
	av[1] = tmpfile;
	av[2] = NULL;
	ret = spawnve(P_WAIT, rc_path, (char * const *)av, (char * const *)makeenv());

	/* 5. カレントドライブ・ディレクトリの復帰と一時ファイル削除 */
	_dos_chgdrv(saved_drv);
	if (saved_cwd[0] != '\0')
		chdir(saved_cwd);

	unlink(tmpfile);
	efree(tmpfile);

	if (ret < 0) {
		uerror(rc_path);
		setstatus(-1, 1 << 8);
	} else {
		setstatus(-1, (ret & 0xFF) << 8);
	}
	sigchk();
}
#endif