/*
 * st_selftest: known-answer tests of st's terminal emulation (st has no upstream test
 * suite). Built with normal flags by build.sh, run by test.sh. Each case feeds a byte
 * stream through the same path as the fuzzers and checks the resulting screen, the
 * replies written back to the tty, or what was handed to the front end.
 * Prints "ok <name>" / "FAIL <name>: ..." per case.
 */
#include <stdint.h>
#include "st_harness.h"

static int rfd = -1, failures;
static char fbuf[BUFSIZ];
static int fbuflen;

static void feed(const char *s)
{
	st_harness_feed((const uint8_t *)s, strlen(s), fbuf, &fbuflen);
}

static void fresh(void) { fbuflen = 0; st_harness_reset(80, 24); }

/* text of visible row y (scrollback-aware, like draw()), trailing blanks trimmed */
static const char *rowtext(int y)
{
	static char out[512];
	int x, n = 0;
	for (x = 0; x < term.col && n < 500; x++)
		n += utf8encode(TLINE(y)[x].u ? TLINE(y)[x].u : ' ', out + n);
	while (n > 0 && out[n-1] == ' ')
		n--;
	out[n] = '\0';
	return out;
}

static const char *reply(void)
{
	static char out[256];
	ssize_t n = read(rfd, out, sizeof(out) - 1);
	out[n < 0 ? 0 : n] = '\0';
	return out;
}

static void check(const char *name, int ok, const char *got, const char *want)
{
	if (ok) {
		printf("ok %s\n", name);
	} else {
		failures++;
		printf("FAIL %s: got [%s] want [%s]\n", name, got ? got : "(null)", want);
	}
}

static void checkstr(const char *name, const char *got, const char *want)
{
	check(name, got && !strcmp(got, want), got, want);
}

int main(void)
{
	int p[2];
	char num[64], *s;

	/* replies go to a pipe the test reads back (the fuzzers use /dev/null) */
	if (pipe(p) < 0)
		return 2;
	fcntl(p[0], F_SETFL, O_NONBLOCK);
	st_harness_init("/dev/null", NULL);
	cmdfd = p[1];
	rfd = p[0];

	fresh(); feed("hello\r\nworld");
	checkstr("print_two_lines_row0", rowtext(0), "hello");
	checkstr("print_two_lines_row1", rowtext(1), "world");
	check("cursor_after_print", term.c.x == 5 && term.c.y == 1, "", "x=5 y=1");

	fresh(); feed("abc\033[2D X");
	checkstr("csi_cursor_back_overwrite", rowtext(0), "a X");

	fresh(); feed("\033[5;10HZ");
	checkstr("csi_cup", rowtext(4), "         Z");

	fresh(); feed("abcdef\033[3G\033[K");
	checkstr("csi_erase_line", rowtext(0), "ab");

	fresh(); feed("abcdef\033[2G\033[2P");
	checkstr("csi_delete_chars", rowtext(0), "adef");

	fresh(); feed("\033[1;31mR\033[0mN");
	check("sgr_red_bold", term.line[0][0].fg == 1 && (term.line[0][0].mode & ATTR_BOLD), "", "fg=1 bold");
	check("sgr_reset", term.line[0][1].fg == defaultfg && !(term.line[0][1].mode & ATTR_BOLD), "", "default");

	fresh(); feed("\033[38;2;1;2;3mT");
	check("sgr_truecolor", term.line[0][0].fg == TRUECOLOR(1, 2, 3), "", "truecolor 1,2,3");

	fresh(); feed("\303\251\342\202\254");
	check("utf8_decode", term.line[0][0].u == 0xE9 && term.line[0][1].u == 0x20AC, "", "U+00E9 U+20AC");

	fresh(); feed("\033[c");
	checkstr("da_reply", reply(), vtiden);

	fresh(); feed("\033[7;12H\033[6n");
	checkstr("dsr_cursor_reply", reply(), "\033[7;12R");

	fresh(); feed("\033]0;my title\007");
	checkstr("osc_title", hook_title, "my title");

	fresh(); feed("\033]52;c;aGVsbG8gd29ybGQ=\007");
	checkstr("osc52_base64", hook_sel, "hello world");

	fresh(); feed("\033]4;1;?\007");
	snprintf(num, sizeof(num), "\033]4;1;rgb:0101/0101/0101\007");
	checkstr("osc4_color_query", reply(), num);

	fresh(); feed("\033]104\007x"); /* upstream fix a0467c802d: OSC 104 with no args */
	checkstr("osc104_no_args", rowtext(0), "x");

	fresh();
	for (int i = 0; i < 30; i++) {
		snprintf(num, sizeof(num), "line %d\r\n", i);
		feed(num);
	}
	checkstr("scroll_top_row", rowtext(0), "line 7");
	{ Arg a = { .i = 3 }; kscrollup(&a); }
	checkstr("kscrollup_history", rowtext(0), "line 4");

	fresh(); feed("keep\033[?1049halt");
	checkstr("altscreen_on", rowtext(0), "    alt");
	feed("\033[?1049l");
	checkstr("altscreen_restore", rowtext(0), "keep");

	fresh(); feed("foo bar baz");
	selstart(4, 0, 0);
	selextend(6, 0, SEL_REGULAR, 0); /* motion, then release (x.c's bmotion/brelease) */
	selextend(6, 0, SEL_REGULAR, 1);
	s = getsel();
	checkstr("selection_getsel", s, "bar");
	free(s);
	selstart(5, 0, SNAP_WORD);
	selextend(5, 0, SEL_REGULAR, 1);
	s = getsel();
	checkstr("selection_snap_word", s, "bar");
	free(s);

	fresh(); feed("a\tb");
	check("tab_stop", term.line[0][8].u == 'b', "", "b at col 8");

	fresh(); feed("12345678901234567890");
	tresize(10, 24);
	checkstr("tresize_keeps_row", rowtext(0), "1234567890");

	printf("st_selftest: %d failure(s)\n", failures);
	return failures != 0;
}
