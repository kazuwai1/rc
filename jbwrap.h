#include <setjmp.h>

/* If we have POSIX sigjmp_buf and friends, use them.  If we don't, just
use a jmp_buf.  This probably fails on a traditional SysV machine, where
jmp_bufs don't preserve signal masks.  I'm not worrying about this till
someone reports it as a bug :-). */

#if HAVE_SIGSETJMP
#else
#define sigjmp_buf jmp_buf
#define sigsetjmp(x,y) setjmp(x)
#define siglongjmp(x,y) longjmp(x,y)
#endif /* HAVE_SIGSETJMP */


/* Certain braindamaged environments don't define jmp_buf as an array,
so wrap it in a structure.  Potentially, we could use configure to do
this only where it needs to be done, but the effort is probably not
worth it. */

struct Jbwrap {
#ifdef __human68k__
    jmp_buf j;
#else
    sigjmp_buf j;
#endif
};

#ifdef __human68k__
#undef sigsetjmp
#undef siglongjmp
#define sigsetjmp(env, savemask) setjmp(env)
#define siglongjmp(env, val) longjmp(env, val)
#endif

#if 0
/* missing-human.c の実関数へマッピング */
extern int _missing_sigsetjmp(jmp_buf env, int savemask);
extern void _missing_siglongjmp(jmp_buf env, int val);

#define sigsetjmp(env, savemask) _missing_sigsetjmp(env, savemask)
#define siglongjmp(env, val) _missing_siglongjmp(env, val)
#endif