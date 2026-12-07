/*
 * st_ops_fuzzer: tty bytes interleaved with the st.h calls the X front end makes on user
 * and window events (x.c): window resize (tresize), mouse selection
 * (selstart/selextend/getsel/selclear), scrollback (kscrollup/kscrolldown), printing
 * (printscreen/printsel/toggleprinter) and redraws. Input is a list of op records:
 * one opcode byte, then that op's argument bytes. Coordinates are clamped to the
 * current screen like x.c's evcol()/evrow() do, sizes to 1..200 like a real window.
 */
#include <stdint.h>
#include "st_harness.h"

static size_t pos, len;
static const uint8_t *in;

static int next(void) { return pos < len ? in[pos++] : 0; }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static int inited;
	static char buf[BUFSIZ];
	int buflen = 0;
	Arg a;

	if (!inited) {
		st_harness_init("/dev/null", "/dev/null");
		inited = 1;
	}
	st_harness_reset(80, 24);
	in = data; len = size; pos = 0;

	while (pos < len) {
		int op = next() % 12;
		switch (op) {
		case 0: case 1: case 2: { /* tty data: length byte + bytes */
			size_t n = (size_t)next() + 1;
			if (n > len - pos)
				n = len - pos;
			st_harness_feed(in + pos, n, buf, &buflen);
			pos += n;
			break;
		}
		case 3: { /* window resize, as x.c's cresize() */
			int c = 1 + next() % 200, r = 1 + next() % 200;
			tresize(c, r); /* ttyresize() only ioctl()s the (here /dev/null) tty */
			break;
		}
		case 4: { /* button press: selstart(col, row, snap) */
			int c = next() % term.col, r = next() % term.row;
			selstart(c, r, next() % 3);
			break;
		}
		case 5: { /* motion / release: selextend(col, row, type, done) */
			int c = next() % term.col, r = next() % term.row;
			int t = next();
			selextend(c, r, (t & 1) ? SEL_RECTANGULAR : SEL_REGULAR, (t >> 1) & 1);
			break;
		}
		case 6: /* copy the selection, as x.c's setsel()/xclipcopy */
			free(getsel());
			break;
		case 7:
			selclear();
			break;
		case 8: /* config.h binds kscrollup to {.i = 1} (wheel, Mod+k) and {.i = -1} (page) */
			a.i = (next() & 1) ? -1 : 1;
			kscrollup(&a);
			break;
		case 9:
			a.i = (next() & 1) ? -1 : 1;
			kscrolldown(&a);
			break;
		case 10:
			switch (next() % 3) {
			case 0: printscreen(&a); break;
			case 1: printsel(&a); break;
			default: toggleprinter(&a); break;
			}
			break;
		default:
			redraw();
			break;
		}
		draw();
	}
	return 0;
}
