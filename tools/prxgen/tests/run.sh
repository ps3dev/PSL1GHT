#!/bin/sh
# prxgen tests: run prxgen on the fixtures built by tests/Makefile and check each outcome.
# Usage: sh tests/run.sh <path-to-prxgen>   (from tools/prxgen; `make check' builds the
# fixtures and then runs this)

PRXGEN=$1
HERE=$(cd "$(dirname "$0")" && pwd)
FIX=$HERE/out/fixtures
OUT=$HERE/out
pass=0
fail=0

mkdir -p "$OUT" || exit 1
for f in good noq small tls libc libc-nolibc; do
	if [ ! -f "$FIX/$f.elf" ]; then
		echo "missing $FIX/$f.elf: build the fixtures first (make -C tests fixtures)" >&2
		exit 1
	fi
done

ok()   { pass=$((pass + 1)); echo "  ok    $1"; }
bad()  { fail=$((fail + 1)); echo "  FAIL  $1"; [ -f "$OUT/log" ] && sed 's/^/        /' "$OUT/log"; }

# expect_ok <name> <command...>
expect_ok() {
	name=$1; shift
	if "$@" > "$OUT/log" 2>&1; then ok "$name"; else bad "$name"; fi
}

# expect_fail <name> <message substring> <command...>
expect_fail() {
	name=$1; msg=$2; shift 2
	if "$@" > "$OUT/log" 2>&1; then
		bad "$name (succeeded, expected failure)"
	elif grep -q -- "$msg" "$OUT/log"; then
		ok "$name"
	else
		bad "$name (failed without '$msg')"
	fi
}

# expect_grep <name> <pattern> <file>
expect_grep() {
	if grep -q -- "$2" "$3"; then ok "$1"; else bad "$1 (no '$2')"; fi
}

echo "prxgen tests"

expect_ok   "build good.elf (identity from SYS_MODULE_INFO)" "$PRXGEN" build "$FIX/good.elf" -o "$OUT/good.prx"
expect_grep "  module name and version"         "prxtest v1.2"                  "$OUT/log"
expect_grep "  descriptors filled"              "[0-9][0-9]* .opd entries filled"      "$OUT/log"
expect_grep "  import counts filled"            "1 import record(s) had num_func filled in" "$OUT/log"
expect_ok   "check good.prx"                    "$PRXGEN" check "$OUT/good.prx"
expect_grep "  load simulation"                 "2 layouts: 7 function export(s) and [0-9][0-9]* descriptor(s)" "$OUT/log"
# good.elf links in every function of liblv2, so the count follows its export list
lv2_funcs=$(grep -c '^EXPORT' "$HERE/../../../ppu/sprx/liblv2/exports.h")
expect_grep "  import record"                   "'sysPrxForUser' func $lv2_funcs var 0" "$OUT/log"

expect_ok   "build with matching --name/--version/--attributes" \
	"$PRXGEN" build "$FIX/good.elf" -o "$OUT/good2.prx" --name prxtest --version 1.2 --attributes 0 -q
if cmp -s "$OUT/good.prx" "$OUT/good2.prx"; then ok "  same output as without flags"; else bad "  same output as without flags"; fi

"$PRXGEN" exports "$OUT/good.prx" > "$OUT/exports.h" 2> "$OUT/log"
if grep '^EXPORT' "$OUT/exports.h" | cmp -s - "$HERE/expected/good-exports.txt"; then ok "exports (exports.h)"; else bad "exports (exports.h)"; fi
"$PRXGEN" exports "$OUT/good.prx" --format yaml > "$OUT/exports.yml" 2> "$OUT/log"
"$PRXGEN" exports "$OUT/good.prx" -o "$OUT/exports2.h" --config "$OUT/config.h" > "$OUT/log" 2>&1
expect_grep "exports --config"                  'LIBRARY_NAME		"prxtest"'      "$OUT/config.h"
expect_grep "  collision-free FNID symbol"      "LIBRARY_SYMBOL		__prx_fnids_prxtest" "$OUT/config.h"
expect_grep "exports --format yaml"             "nid: '0x55555555'"             "$OUT/exports.yml"

# The template module: so small that ld's 256-byte TOC alignment puts
# .TOC. - 0x8000 below the data segment.
expect_ok   "build small.elf (templates/prx)"   "$PRXGEN" build "$FIX/small.elf" -o "$OUT/small.prx" -q
expect_ok   "check small.prx (TOC window below the data segment)" "$PRXGEN" check "$OUT/small.prx"

# A module that uses newlib: builds and passes check with lv2-prx-libc.o; without
# it, newlib's system-call table stays empty, which build must refuse.
expect_ok   "build libc.elf (newlib with lv2-prx-libc.o)" "$PRXGEN" build "$FIX/libc.elf" -o "$OUT/libc.prx" -q
expect_ok   "check libc.prx"                    "$PRXGEN" check "$OUT/libc.prx"
expect_fail "newlib without lv2-prx-libc.o" "not linked with lv2-prx-libc.o" \
	"$PRXGEN" build "$FIX/libc-nolibc.elf" -o "$OUT/x.prx"

expect_fail "name mismatch"     "module name mismatch"       "$PRXGEN" build "$FIX/good.elf" -o "$OUT/x.prx" --name other
expect_fail "version mismatch"  "module version mismatch"    "$PRXGEN" build "$FIX/good.elf" -o "$OUT/x.prx" --version 2.0
expect_fail "rebuild a PRX"     "already a PRX"              "$PRXGEN" build "$OUT/good.prx" -o "$OUT/x.prx"
expect_fail "link without -q"   "link with -Wl,-q"           "$PRXGEN" build "$FIX/noq.elf" -o "$OUT/x.prx"
expect_fail "TLS"               "thread-local storage"       "$PRXGEN" build "$FIX/tls.elf" -o "$OUT/x.prx"
expect_fail "check an ELF"      "want 0xFFA4"                "$PRXGEN" check "$FIX/good.elf"
expect_fail "missing input"     "cannot open"                "$PRXGEN" check "$OUT/does-not-exist.prx"

# NIDs computed from names: values PSL1GHT and VSH already use.
"$PRXGEN" nid malloc _ZN3paf4View4FindEPKc cellVideoOutGetResolution > "$OUT/nid.txt" 2> "$OUT/log"
expect_grep "nid: malloc"                       "0x759E0635  malloc"            "$OUT/nid.txt"
expect_grep "nid: C++ name (paf::View::Find)"   "0xF21655F3  _ZN3paf4View4FindEPKc" "$OUT/nid.txt"
expect_grep "nid: cellVideoOutGetResolution"    "0xE558748D"                    "$OUT/nid.txt"
printf '# list\nstrlen\nsnprintf va 12\nvideoGetResolution = cellVideoOutGetResolution\nnotify 0xA02D46E7  # explicit\n' > "$OUT/t.nids"
expect_ok   "nids list"                         "$PRXGEN" nids "$OUT/t.nids" -o "$OUT/t.h"
expect_grep "  computed"                        "EXPORT(strlen, 0x2f45d39c);"   "$OUT/t.h"
expect_grep "  variadic"                        "EXPORT_VA(snprintf, 0x3a840ae3, 12);" "$OUT/t.h"
printf 'snprintf va 16\n' > "$OUT/va.nids"
expect_fail "nids: va above 12"  "at most 12 arguments"  "$PRXGEN" nids "$OUT/va.nids"
expect_grep "  alias"                           "EXPORT(videoGetResolution, 0xe558748d);" "$OUT/t.h"
expect_grep "  explicit"                        "EXPORT(notify, 0xa02d46e7);  /\* explicit NID \*/" "$OUT/t.h"
printf 'not-an-identifier\n' > "$OUT/bad.nids"
expect_fail "nids: bad name"   "is not a C identifier"  "$PRXGEN" nids "$OUT/bad.nids"

# What upstream prx-gen produces for PSL1GHT descriptors: the compact words are
# neither filled nor relocated.  The module passes every structural check;
# only the load simulation sees that each export resolves to address 0.
expect_ok   "build without descriptor fixup (test-only flag)" \
	"$PRXGEN" build "$FIX/good.elf" -o "$OUT/broken.prx" -q --test-skip-descriptors
expect_fail "check catches unrelocated descriptors" "export NID 0x11111111 resolves to code address 0x0" \
	"$PRXGEN" check "$OUT/broken.prx"

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
