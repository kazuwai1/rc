/* match.c: pattern matching routines */

#include "rc.h"

#ifndef __human68k__
static int rangematch(char *, char);
#endif

/* match() matches a single pattern against a single string. */

#ifdef __human68k__
static unsigned int next_char(const char *s, int *step) {
	unsigned char c1 = (unsigned char)s[0];
	if (c1 == '\0') {
		*step = 0;
		return 0;
	}
	if (is_sjis1(c1) && is_sjis2((unsigned char)s[1])) {
		*step = 2;
		return ((unsigned int)c1 << 8) | (unsigned char)s[1];
	}
	*step = 1;
	return c1;
}

static int rangematch(char *p, unsigned int c) {
	char *orig = p;
	int step;
	unsigned int pc, pc2;
	bool neg = (*p == '~');
	bool matched = FALSE;
	if (neg)
		p++;
	if (*p == ']') {
		p++;
		matched = (c == ']');
	}
	while (*p != ']') {
		if (*p == '\0')
			return c == '[' ? 0 : -1;	/* no right-bracket */
		pc = next_char(p, &step);
		p += step;
		if (*p == '-' && p[1] != ']') { /* check for [..-..] but ignore [..-] */
			p++;
			pc2 = next_char(p, &step);
			p += step;
			if (c >= pc && c <= pc2)
				matched = TRUE;
		} else {
			if (pc == c)
				matched = TRUE;
		}
	}
	if (matched ^ neg)
		return p - orig + 1; /* skip the right-bracket */
	else
		return -1;
}

extern bool match(char *p, char *m, char *s) {
	struct { char *p, *m, *s; } next;
	int pstep, sstep;
	unsigned int pc, sc;
	if (m == NULL)
		return streq(p, s);
	next.s = NULL;
	while (*p || *s) {
		if (*p) {
			pc = next_char(p, &pstep);
			if (!*m) {
				/* ordinary character */
				sc = next_char(s, &sstep);
				if (sc != 0 && sc == pc) {
					p += pstep, m += pstep, s += sstep;
					continue;
				}
			} else switch (*p) {
			case '?':
				sc = next_char(s, &sstep);
				if (sc != 0) {
					p++, m++, s += sstep;
					continue;
				}
				break;
			case '[':
				sc = next_char(s, &sstep);
				if (sc != 0) {
					int r = 1 + rangematch(p + 1, sc);
					if (r > 0) {
						p += r, m += r, s += sstep;
						continue;
					}
				}
				break;
			case '*':
				next.p = p++;
				next.m = m++;
				sc = next_char(s, &sstep);
				next.s = (sc != 0) ? s + sstep : NULL;
				continue;
			default:
				panic("bad metacharacter in match");
				/* NOTREACHED */
			}
		}
		if (next.s != NULL) {
			p = next.p;
			m = next.m;
			s = next.s;
			continue;
		}
		return FALSE;
	}
	return TRUE;
}
#else
extern bool match(char *p, char *m, char *s) {
	struct { char *p, *m, *s; } next;
	if (m == NULL)
		return streq(p, s);
	next.s = NULL;
	while (*p || *s) {
		if (*p) {
			if (!*m) {
				/* ordinary character */
				if (*s == *p) {
					p++, m++, s++;
					continue;
				}
			} else switch (*p) {
			case '?':
				if (*s) {
					p++, m++, s++;
					continue;
				}
				break;
			case '[':
				if (*s) {
					int r = 1 + rangematch(p+1, *s);
					if (r > 0) {
						p += r, m += r, s++;
						continue;
					}
				}
				break;
			case '*':
				next.p = p++;
				next.m = m++;
				next.s = *s ? s+1 : NULL;
				continue;
			default:
				panic("bad metacharacter in match");
				/* NOTREACHED */
			}
		}
		if (next.s != NULL) {
			p = next.p;
			m = next.m;
			s = next.s;
			continue;
		}
		return FALSE;
	}
	return TRUE;
}

/*
   From the ed(1) man pages (on ranges):

	The `-' is treated as an ordinary character if it occurs first
	(or first after an initial ^) or last in the string.

	The right square bracket does not terminate the enclosed string
	if it is the first character (after an initial `^', if any), in
	the bracketed string.

   rangematch() matches a single character against a class, and returns
   an integer offset to the end of the range on success, or -1 on
   failure.
*/

static int rangematch(char *p, char c) {
	char *orig = p;
	bool neg = (*p == '~');
	bool matched = FALSE;
	if (neg)
		p++;
	if (*p == ']') {
		p++;
		matched = (c == ']');
	}
	for (; *p != ']'; p++) {
		if (*p == '\0')
			return c == '[' ? 0 : -1;	/* no right-bracket */
		if (p[1] == '-' && p[2] != ']') { /* check for [..-..] but ignore [..-] */
			if (c >= *p)
				matched |= (c <= p[2]);
			p += 2;
		} else {
			matched |= (*p == c);
		}
	}
	if (matched ^ neg)
		return p - orig + 1; /* skip the right-bracket */
	else
		return -1;
}
#endif
