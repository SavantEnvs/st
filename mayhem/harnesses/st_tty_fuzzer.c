/*
 * st_tty_fuzzer: the byte stream a program running in the terminal sends to st (the pty
 * read side, ttyread() -> twrite() -> tputc()): UTF-8 decoding, C0/C1 controls, ESC/CSI/
 * OSC/DCS/APC parsing (csihandle, strhandle incl. OSC 4/10-12/52/104, base64dec),
 * SGR attributes, modes, scrolling regions, the alternate screen and scrollback.
 */
#include <stdint.h>
#include "st_harness.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static int inited;
	static char buf[BUFSIZ];
	int buflen = 0;

	if (!inited) {
		st_harness_init("/dev/null", "/dev/null");
		inited = 1;
	}
	st_harness_reset(80, 24);
	st_harness_feed(data, size, buf, &buflen);
	return 0;
}
