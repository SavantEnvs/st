#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# st ships no upstream tests; build.sh builds mayhem/harnesses/st_selftest.c, known-answer tests
# that feed byte streams through st.c and check the screen contents, the replies st writes back
# to the tty (DA, DSR, OSC 4), and what it hands the front end (title, OSC 52 clipboard,
# selections). Each case prints "ok <name>" or "FAIL <name>: ..."; the case list below is the
# golden set, so a runner that prints nothing (or skips cases) fails.
runner="$SRC/mayhem/out/st_selftest"
[ -x "$runner" ] || { echo "missing $runner (mayhem/build.sh should have built it)" >&2; emit_ctrf st_selftest 0 1; exit 1; }
cases=(print_two_lines_row0 print_two_lines_row1 cursor_after_print csi_cursor_back_overwrite
  csi_cup csi_erase_line csi_delete_chars sgr_red_bold sgr_reset sgr_truecolor utf8_decode
  da_reply dsr_cursor_reply osc_title osc52_base64 osc4_color_query osc104_no_args
  scroll_top_row kscrollup_history altscreen_on altscreen_restore selection_getsel
  selection_snap_word tab_stop tresize_keeps_row)
out="$("$runner" 2>&1)"; rc=$?
echo "$out"
passed=0; failed=0
for c in "${cases[@]}"; do
  if grep -qx "ok $c" <<<"$out"; then passed=$((passed+1)); else failed=$((failed+1)); echo "not ok: $c"; fi
done
[ "$rc" -eq 0 ] || { echo "st_selftest exited $rc"; [ "$failed" -gt 0 ] || failed=1; }
emit_ctrf st_selftest "$passed" "$failed"
