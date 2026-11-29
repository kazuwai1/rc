# line editing library: null, edit, editline, readline, vrl, bestline
EDIT = null

CROSS_COMPILE = m68k-xelf-
CC      = $(CROSS_COMPILE)gcc
AS      = $(CROSS_COMPILE)as
LD      = $(CROSS_COMPILE)ld
AR      = $(CROSS_COMPILE)ar
RANLIB  = $(CROSS_COMPILE)ranlib
STRIP   = $(CROSS_COMPILE)strip

# Human68K (newlib) の wait ステータス値の定義
# UNIX互換（8ビットシフト）の場合は STATUS0=0, STATUS1=256
# シフトなし（生値）の場合は STATUS0=0, STATUS1=1
STATUS0 = 0
STATUS1 = 256

srcdir = .
VPATH = $(srcdir)

VERSION = rc-1.7.4-x68k_r1

PREFIX = /usr/local
MANPREFIX = $(PREFIX)/share/man

_CFLAGS = -Wall $(CFLAGS)
_CPPFLAGS = -I. -I$(srcdir) -I$(PREFIX)/include $(CPPFLAGS)
_LDFLAGS = -specs=hupair.specs -L$(PREFIX)/lib $(LDFLAGS)

LDLIBS = libspawn.a

# ホスト側でビルド・実行していた mksignal, mkstatval を BINS から除外
BINS = history tripping
HEADERS = edit.h getgroups.h input.h jbwrap.h proto.h rc.h rlimit.h stat.h \
	wait.h
OBJS = builtins.o edit-$(EDIT).o except.o exec.o fn.o footobar.o getopt.o \
	glob.o glom.o hash.o heredoc.o input.o lex.o list.o main.o match.o \
	nalloc.o open.o parse.o print.o redir.o sigmsgs.o signal.o status.o \
	system.o tree.o utils.o var.o wait.o walk.o which.o missing-human.o

all: rc.x

.PHONY: all check clean distclean install trip
.SUFFIXES:
.SUFFIXES: .c .o .y
$(V).SILENT:

rc.x: $(OBJS) $(LDLIBS)
	@echo "LINK $@"
	[ "$(EDIT)" = "null" ] && ledit="" || ledit="-l$(EDIT)"; \
	$(CC) $(_LDFLAGS) $(_CFLAGS) -o $@ $(OBJS) $$ledit $(LDLIBS)

$(OBJS): Makefile $(HEADERS) config.h
builtins.o fn.o hash.o sigmsgs.o signal.o status.o: sigmsgs.c sigmsgs.h
exec.o: execve.c spawn.h
input.o: develop.c
system.o: system-bsd.c
walk.o: spawn.h

.c.o:
	@echo "CC $@"
	$(CC) $(_CPPFLAGS) $(_CFLAGS) -c -o $@ $<

config.h:
	@echo "GEN $@"
	cp "$(srcdir)/config.def.h" $@

lex.o parse.o: parse.c

.y.c:
	@echo "GEN $@"
	$(YACC) -b $* -d $<
	mv $*.tab.c $*.c
	# mv $*.tab.h $*.h  <- これをコメントアウトまたは削除し、parse.tab.h を残します

# Human68K (elf2x68k) 向けにシグナル定義を静的生成
sigmsgs.c sigmsgs.h: Makefile
	@echo "GEN sigmsgs.c"
	echo '/* Generated statically for Human68K (newlib) */' > sigmsgs.c
	echo '#include "sigmsgs.h"' >> sigmsgs.c
	echo 'Signame signals[] = {' >> sigmsgs.c
	echo '    { 1, "HUP", "hangup" },' >> sigmsgs.c
	echo '    { 2, "INT", "interrupt" },' >> sigmsgs.c
	echo '    { 3, "QUIT", "quit" },' >> sigmsgs.c
	echo '    { 9, "KILL", "killed" },' >> sigmsgs.c
	echo '    { 15, "TERM", "terminated" },' >> sigmsgs.c
	echo '    { -1, 0, 0 }' >> sigmsgs.c
	echo '};' >> sigmsgs.c
	@echo "GEN sigmsgs.h"
	echo '/* Generated statically for Human68K */' > sigmsgs.h
	echo '#ifndef SIGMSGS_H' >> sigmsgs.h
	echo '#define SIGMSGS_H' >> sigmsgs.h
	echo 'typedef struct Signame {' >> sigmsgs.h
	echo '    int n;' >> sigmsgs.h
	echo '    const char *name;' >> sigmsgs.h
	echo '    const char *msg;' >> sigmsgs.h
	echo '} Signame;' >> sigmsgs.h
	echo 'extern Signame signals[];' >> sigmsgs.h
	echo '#define NUMOFSIGNALS 5' >> sigmsgs.h
	echo '#endif' >> sigmsgs.h

status.o: statval.h

# mkstatval の実行結果をシミュレートして静的生成
statval.h: Makefile
	@echo "GEN $@"
	echo "/* Generated statically for Human68K */" > $@
	echo "#define STATUS0 $(STATUS0)" >> $@
	echo "#define STATUS1 $(STATUS1)" >> $@

$(BINS): Makefile rc.h proto.h config.h

main.o: version.h

version.h: Makefile
	@echo "GEN $@"
	@echo '#define VERSION "$(VERSION)"' >$@
#	v="$$(cd $(srcdir) && git describe --always 2>/dev/null || true)"; \
#	echo "#define VERSION \"$${v:-$(VERSION)}\"" >$@

.c:
	@echo "CC $@"
	$(CC) $(_CPPFLAGS) $(_CFLAGS) -o $@ $<

check: trip testhist

trip: rc.x tripping
	@echo "Note: Running human68k executable 'rc.x' directly on host may require an emulator."
	./rc.x -p <"$(srcdir)/trip.rc"

testhist: history
	cd "$(srcdir)/test-history" && make

acutest.h:; wget --compression=gzip https://githubusercontent.com

test-bestline.o: test-bestline.c bestline.h
	@echo "CC $@"
	$(CC) $(_CPPFLAGS) $(_CFLAGS) -c -o $@ $<

clean:
	@echo "CLEAN"
	rm -f rc.x rc.elf rc.x.elf $(OBJS) $(BINS) sigmsgs.c sigmsgs.h statval.h version.h config.h
	rm -f test-bestline.o
