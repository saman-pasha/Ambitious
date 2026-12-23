# Ambitious -- build and gates. Every target sources toolchain/env.sh, which says
# where the toolchain is (AMB_DEPS, default ~/Projects/GitHub; see toolchain/).
#
#   make                the modules and the ambitious binary, in build/
#   make check          the toolchain against toolchain/pins
#   make test           every gate, in order, stopping at the first RED (each gate's tests side by
#                       side, AMB_JOBS at once)
#   make idl            the interfaces' table from the facts of src/script/idl/ (the build does it when they changed)
#   make golden         write tests/golden/ from the current generator and renderer (review the diff)
#   make schema doc     the reasoning schemas and the contracts' references, in build/
#
# Every C unit is built by cicilang in memory (--no-kb: hermetic, and the user's
# ~/.cicilang/KB is left alone) under a time cap, for this machine named
# (--target: the arch's generic CPU, not the host's every feature), with the
# include directory by its absolute path (a relative -I loses a macro file's
# NAME.pl.h). toolchain/env.sh sets AMB_CICILANG_FLAGS; toolchain/REPORT.md says why.
SHELL := /bin/sh
AMB_ROOT := $(CURDIR)
export AMB_ROOT
ENV := . $(AMB_ROOT)/toolchain/env.sh &&
# a compile cut off at 15 minutes: a toolchain fault, not the machine's load (src/js/intl.c, the longest,
# takes about 260 s; toolchain/REPORT.md, finding 45, was found by the cap); one cut off or failed leaves
# no object behind
CAP := timeout 900
.DELETE_ON_ERROR:
AMB_CC := $(ENV) $(CAP) "$$AMB_CICILANG" $$AMB_CICILANG_FLAGS
MODULES := $(basename $(notdir $(wildcard contracts/*.pl)))
GEN := include/amb.pl include/amb.pl.h prolog/amb/gen_c.pl prolog/amb/contract.pl prolog/amb/gen_schema.pl

# the units of the engine: the runtime, then each module's own; the tests link
# these, and the command adds the shell's own
<<<<<<< HEAD
UNITS := rt/amb_rt rt/amb_proc dom/dom html/tokenizer html/tree html/encoding html/forms css/css css/nesting css/cssom css/cssom_decl css/cssmath css/media layout/layout layout/text layout/linebreak layout/ratio layout/floats paint/font paint/shape paint/brotli paint/image paint/webp paint/paint paint/svg net/url net/dict net/zstd net/hpack net/h2 net/cors net/base net/net a11y/a11y \
         js/vm js/compile js/builtins js/regexp js/normalize js/proxy js/typed js/bigint js/intl js/intl_data js/intl_tz js/tz_data js/module js/gc script/script script/view script/links script/parts script/url script/pairs script/location script/names script/attrs script/fragments script/walkers script/texts script/caret script/cors script/fetch script/input script/observe script/sight \
         script/custom script/window script/frames script/cssom script/events script/exception script/abort script/idl script/idl_table script/reflect script/elements shell/document shell/frame
=======
UNITS := rt/amb_rt rt/amb_proc dom/dom html/tokenizer html/tree html/encoding html/forms html/place css/css css/nesting css/cssom css/cssom_decl css/cssmath css/media css/tableattr layout/layout layout/linebreak layout/ratio layout/floats layout/tablerows layout/measure paint/font paint/shape paint/brotli paint/image paint/webp paint/paint paint/svg net/url net/dict net/zstd net/hpack net/h2 net/cors net/net a11y/a11y \
         js/vm js/compile js/builtins js/regexp js/normalize js/proxy js/typed js/bigint js/intl js/intl_data js/intl_tz js/tz_data js/module js/gc js/stack js/json js/fromasync script/script script/view script/cors script/fetch script/input script/observe \
         script/custom script/window script/frames script/cssom script/events script/exception script/abort script/idl script/idl_table script/reflect script/elements shell/frame
>>>>>>> main
OBJS := $(UNITS:%=build/obj/%.o)
# the system libraries the units link with: OpenSSL's, for https: (src/net/net.c);
# the tests' links take them after the units
AMB_LIBS := -lssl -lcrypto
export AMB_OBJS := $(OBJS:%=$(AMB_ROOT)/%) $(AMB_LIBS)

.PHONY: all check test test-contract test-gen test-exec test-js test-safe test-reason test-html test-integ golden schema doc clean bench
all: build/ambitious schema

# what each unit includes, written by the compile that read it: a header's edit rebuilds the units that include it, a
# contract's those whose .d names include/amb.pl (its macros read every contract, through the generator). A unit with no
# .d yet is built; the object is touched last, so that it is never older than its .d
DEPS := $(OBJS:.o=.d) build/obj/shell/main.d
build/obj/%.o: src/%.c build/obj/%.d
	@mkdir -p $(@D)
	$(AMB_CC) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@ < /dev/null
	@touch $@
$(DEPS):
-include $(wildcard $(DEPS))
MACROED := $(patsubst %.d,%.o,$(shell grep -ls 'include/amb\.pl' $(DEPS)))
$(MACROED): $(GEN) $(wildcard contracts/*.pl)

# the interfaces' table and the units' cases (src/script/idl.h), written from the facts of src/script/idl/*.pl and
# Chromium's dump: again when one of them changed, a file whose text is the same left alone
IDL_FACTS := $(wildcard src/script/idl/*.pl)
IDL_FILES := src/script/idl_table.c src/script/idl/interfaces.h $(IDL_FACTS:.pl=.h)
.PHONY: idl
idl: build/idl.stamp
build/idl.stamp: $(IDL_FACTS) tests/chromium.idl tools/gen-idl.pl tools/gen-idl
	@mkdir -p $(@D)
	sh tools/gen-idl src/script
	@touch $@
$(IDL_FILES): build/idl.stamp ;@:

build/ambitious: build/obj/shell/main.o $(OBJS)
	$(AMB_CC) $^ $(AMB_LIBS) -o $@ < /dev/null

check:
	sh toolchain/check.sh

test: test-contract test-gen test-exec test-js test-safe test-reason test-html test-integ

test-contract:
	@$(ENV) $(CAP) "$$AMB_COCOLOG" -s tests/contract/run.pl < /dev/null

test-gen:
	@sh tests/run.sh gen

test-exec: $(OBJS)
	@sh tests/run.sh exec

test-js: build/ambitious
	@sh tests/run.sh js

test-safe:
	@sh tests/run.sh safe

test-reason: schema
	@sh tests/run.sh reason

test-integ: all
	@sh tests/run.sh integ

golden: build/ambitious
	@mkdir -p tests/golden/render
	@for m in $(MODULES); do sh tools/amb ctext $$m > tests/golden/$$m.ctext && sh tools/amb schema $$m > tests/golden/$$m.schema && echo "wrote tests/golden/$$m.ctext and $$m.schema"; done
	@for p in $(basename $(notdir $(wildcard tests/pages/*.html))); do sh bin/ambitious render tests/pages/$$p.html tests/golden/render/$$p.png > /dev/null && echo "wrote tests/golden/render/$$p.png"; done

schema: $(MODULES:%=build/schema/%.pl)
doc: $(MODULES:%=build/doc/%.md)

build/schema/%.pl: contracts/%.pl prolog/amb/contract.pl prolog/amb/gen_schema.pl
	@mkdir -p $(@D)
	sh tools/amb schema $* > $@.tmp && mv $@.tmp $@

build/doc/%.md: contracts/%.pl prolog/amb/contract.pl prolog/amb/gen_schema.pl
	@mkdir -p $(@D)
	sh tools/amb doc $* > $@.tmp && mv $@.tmp $@

clean:
	rm -rf build

test-html: $(OBJS)
	@sh tests/run.sh html

# the performance gate (PLAN.md §11): Ambitious against Chromium, page by page, into docs/benchmark.md's tables;
# axe-core is fetched into build/bench the first time. RUNS=5 by default.
bench: all
	@mkdir -p build/bench
	@test -f build/bench/node_modules/axe-core/axe.min.js || (cd build/bench && npm install --no-save --no-audit --no-fund axe-core@4.14.0 > /dev/null)
	@python3 tools/bench/compare.py $${RUNS:-5} > build/bench/report.md && cat build/bench/report.md
