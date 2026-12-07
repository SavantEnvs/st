/*
 * Shared scaffolding for the st harnesses: st.c is compiled into the harness TU
 * (unmodified; included so the harness can reset the terminal's static state between
 * inputs), the config.h globals st.c reads are defined with the values from upstream's
 * config.h, and the win.h front-end (x.c, which needs an X server) is stubbed out.
 */
#include "st.c"

/* config.h values (config.h itself also binds keys to x.c functions, so it can't be linked). */
char *utmp = NULL;
char *scroll = NULL;
char *stty_args = ":"; /* ttynew(line) runs system(stty_args); a no-op here */
char *vtiden = "\033[?6c";
char *termname = "st-256color";
wchar_t *worddelimiters = L" ";
int allowaltscreen = 1;
int allowwindowops = 1; /* upstream default is 0; 1 reaches OSC 52 base64dec + window ops */
unsigned int tabspaces = 8;
unsigned int defaultfg = 259;
unsigned int defaultbg = 258;
unsigned int defaultcs = 256;
float alpha = 0.8;
float alphaUnfocus;
const int boxdraw = 1;
const int boxdraw_bold = 0;
const int boxdraw_braille = 0;

/* boxdraw.c's two pure helpers (boxdraw.c itself needs Xft); same logic as upstream. */
int isboxdraw(Rune u)
{
	Rune block = u & ~0xff;
	return (boxdraw && block == 0x2500) ||
	       (boxdraw_braille && block == 0x2800);
}
ushort boxdrawindex(const Glyph *g) { (void)g; return 0; }

/* win.h stubs. Hooks let the test driver observe what the terminal hands the front end. */
static char *hook_title, *hook_sel;
void xbell(void) {}
void xclipcopy(void) {}
void xdrawcursor(int a, int b, Glyph c, int d, int e, Glyph f, Line g, int h)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; }
void xdrawline(Line l, int x1, int y, int x2) { (void)l; (void)x1; (void)y; (void)x2; }
void xfinishdraw(void) {}
void xloadcols(void) {}
int xsetcolorname(int i, const char *n) { (void)n; return i < 0 || i > 259; }
int xgetcolor(int i, unsigned char *r, unsigned char *g, unsigned char *b)
{ *r = *g = *b = (unsigned char)i; return i < 0 || i > 259; }
void xseticontitle(char *s) { (void)s; }
void xsettitle(char *s) { free(hook_title); hook_title = s ? xstrdup(s) : NULL; }
int xsetcursor(int c) { return c < 0 || c > 8; }
void xsetmode(int set, unsigned int flags) { (void)set; (void)flags; }
void xsetpointermotion(int s) { (void)s; }
void xsetsel(char *s) { free(hook_sel); hook_sel = s; } /* x.c owns (and frees) it */
int xstartdraw(void) { return 1; }
void xximspot(int x, int y) { (void)x; (void)y; }

/*
 * One-time setup: the tty is /dev/null (opened through st's own ttynew(line) path), so
 * replies the terminal writes back (DA, DSR, OSC queries) complete at once and never
 * feed back as input. printscreen()/MODE_PRINT output also goes to /dev/null.
 */
static void st_harness_init(const char *line, const char *out)
{
	tnew(80, 24);
	selinit();
	ttynew(line, NULL, out, NULL);
}

/*
 * Per input: start from a fresh terminal, so each input's result depends only on that input.
 * This is tnew(col, row) plus freeing the previous screen, with one shortcut: when the width
 * is unchanged the 2000 scrollback lines are kept allocated and blanked here instead of being
 * re-allocated and filled glyph by glyph in tresize() (the same end state: every history
 * glyph = the default attribute with u = ' '), which made each reset cost ~18 ms under ASan.
 * treset() (called by tnew) re-saves both cursors, the only function-static state involved.
 */
static void st_harness_reset(int col, int row)
{
	static Line hist[HISTSIZE];
	int i, x, reuse = term.maxcol == col;

	for (i = 0; i < term.row; i++) {
		free(term.line[i]);
		free(term.alt[i]);
	}
	free(term.line); free(term.alt); free(term.dirty); free(term.tabs);
	memcpy(hist, term.hist, sizeof(hist));
	if (!reuse) {
		for (i = 0; i < HISTSIZE; i++)
			free(hist[i]);
	}
	/* tnew(col, row): */
	term = (Term){ .c = { .attr = { .fg = defaultfg, .bg = defaultbg } } };
	if (reuse) {
		Glyph blank = term.c.attr;
		blank.u = ' ';
		for (x = 0; x < col; x++)
			hist[0][x] = blank;
		for (i = 1; i < HISTSIZE; i++)
			memcpy(hist[i], hist[0], col * sizeof(Glyph));
		memcpy(term.hist, hist, sizeof(hist));
		term.maxcol = col; /* tresize() then skips the hist fill (mincol == col) */
	}
	tresize(col, row);
	treset();
	selinit();
	memset(&csiescseq, 0, sizeof(csiescseq));
	strreset();
	free(hook_sel); hook_sel = NULL;
	free(hook_title); hook_title = NULL;
}

/* Feed bytes exactly as ttyread() does: BUFSIZ reads, incomplete UTF-8 kept for the next
 * read, a draw() after each read. (ttyread() itself exit()s on EOF, so it can't be the
 * in-process entry.) */
static void st_harness_feed(const uint8_t *data, size_t size, char *buf, int *buflen)
{
	while (size > 0) {
		size_t n = BUFSIZ - *buflen;
		int written;
		if (n > size)
			n = size;
		memcpy(buf + *buflen, data, n);
		data += n; size -= n;
		*buflen += n;
		written = twrite(buf, *buflen, 0);
		*buflen -= written;
		if (*buflen > 0)
			memmove(buf, buf + written, *buflen);
		draw();
	}
}
