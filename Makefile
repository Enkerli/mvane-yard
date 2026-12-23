# Desktop checks for the portable core (core/): no FM-1 toolchain needed.
CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Werror -Wsign-compare
B = build/desktop
.PHONY: clair-cmp mg-cmp mg-tables cushn-cost loud loud-report clp-rebalance loud-test check host fwsc clean clp-cost cushn-measure synth-cmp clp-expr clp-split clp-race clp-bank yard-race yard-render clp-trim clp-names wt-test windcore-cmp windcore-cal windcore-golden windcore-replay take-level glide-test yard-factory
check: $(B)/harmony_demo $(B)/rec_test $(B)/chords_test $(B)/wind_test $(B)/upi_test $(B)/arrange_test $(B)/arrtake_test $(B)/intone_test
	$(B)/harmony_demo
	$(B)/rec_test
	$(B)/chords_test
	$(B)/wind_test
	$(B)/upi_test
	$(B)/arrange_test
	$(B)/arrtake_test
	$(B)/intone_test

# The arranger against the suite's engine (vectors: node tools/gen_arrange_vectors.mjs), at 32 notes so its longest
# phrases fit whole (the FM-1 arranges 16 at a time). The extra warnings catch a
# double sneaking in: the FM-1's FPU is single precision, and base/'s build refuses soft-double code.
$(B)/arrange_test: core/arrange.c core/arrange.h core/port.h core/arrange_vectors.h core/arrange_test.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wdouble-promotion -Wfloat-conversion -DARR_MAX_NOTES=32u -DARR_MAX_CANDS=48u core/arrange.c core/arrange_test.c -o $@

# A recording arranged (the playflow): the chord detection against the suite's (node tools/gen_chord_dict.mjs), a take
# split, arranged, played and saved; at the FM-1's sizes (arrange.h's defaults: 16 notes a chunk, 36 candidates)
$(B)/arrtake_test: core/arrtake.c core/arrtake.h core/chord_dict.h core/chord_vectors.h core/arrtake_test.c core/arrange.c core/arrange.h core/rec.c core/rec.h core/intone.c core/intone.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wdouble-promotion -Wfloat-conversion core/arrtake.c core/arrange.c core/rec.c core/intone.c core/arrtake_test.c -lm -o $@

# Adaptive intonation against the suite's engine (vectors: node tools/gen_intone_vectors.mjs), single precision
$(B)/intone_test: core/intone.c core/intone.h core/port.h core/intone_vectors.h core/intone_test.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wdouble-promotion -Wfloat-conversion core/intone.c core/intone_test.c -lm -o $@

$(B)/harmony_demo: core/harmony.c core/harmony.h core/demo.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) core/harmony.c core/demo.c -o $@

$(B)/rec_test: core/rec.c core/rec.h core/rec_test.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) core/rec.c core/rec_test.c -o $@

$(B)/upi_test: core/upi.c core/upi.h core/upi_vectors.h core/upi_barlow.h core/upi_test.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) core/upi.c core/upi_test.c -o $@

$(B)/chords_test: core/chords.c core/chords.h core/port.h core/chords_test.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) core/chords.c core/chords_test.c -o $@

$(B)/wind_test: core/wind.c core/wind.h core/port.h core/wind_test.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) core/wind.c core/wind_test.c -o $@ -lm

cushn-measure:   # the house reverb's models (0.22: CUSHN) on this computer: cost, decay per octave, echo density, ringing, level, clicks while knobs turn (numpy, scipy)
	@mkdir -p $(B)/cushn
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/cushn_measure.c -o $(B)/cushn_measure -lm
	$(B)/cushn_measure $(B)/cushn 64 60
	python3 tools/cushn_measure.py $(B)/cushn

clp-cost:   # each Clipper sound's cost tier, EZ or HRD, as the FM-1's two cores play a chord (app/clipper/gen/clp_cost.h)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_cost.c -o $(B)/clp_cost -lm
	$(B)/clp_cost app/clipper/gen/clp_cost.h > $(B)/clp_cost.txt
	tail -22 $(B)/clp_cost.txt

host:   # the firmware in the host simulator, and its scripted checks
	./build.sh --host

fwsc:   # the FM-1 package (JieLi toolchain: Linux x86-64, a container, or CI)
	./build.sh

VIBE_SDK ?= ../vibe-fm-sdk-ref/sdk
.PHONY: vibe vibe-cmp                # (vibe is also the folder: always run)
vibe:   # the native VIBE FM firmware (vibe/mvane-yard-native: the Hub's SDK, Zig): build/mvane-yard-native.zip in the SDK, then its check
	sh vibe/build.sh $(VIBE_SDK)
	cd $(VIBE_SDK) && node tools/vibe-check.mjs build/mvane-yard-native.wasm | tail -1

vibe-cmp: vibe   # the port's YARD against the FM-1's, sample for sample (44.1 kHz): should be bit for bit
	@mkdir -p $(B)/vibe
	cd $(VIBE_SDK) && node tools/wasmtest.mjs build/mvane-yard-native.wasm $(CURDIR)/vibe/cmp.json $(CURDIR)/$(B)/vibe 44100 >/dev/null
	$(CC) -O2 -ffp-contract=off -std=c99 -w -Ibase/include tools/vibe_cmp.c -o $(B)/vibe_cmp -lm
	python3 tools/vibe_events.py vibe/cmp.json | $(B)/vibe_cmp $(B)/vibe/native.raw 517
	python3 tools/vibe_cmp.py $(B)/vibe/audio.wav $(B)/vibe/native.raw

loud:   # every sound's loudness, Clipper's (trims on) and YARD's, for the same ordinary phrase (tools/loud_phrase.h)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_loud.c -o $(B)/clp_loud -lm
	$(CC) -O2 -std=c99 -w -Ibase/include tools/yard_loud.c -o $(B)/yard_loud -lm
	$(B)/clp_loud > $(B)/clp_loud.txt
	$(B)/yard_loud > $(B)/yard_loud.txt
	cat $(B)/clp_loud.txt $(B)/yard_loud.txt | awk '{print $$NF, $$0}' | sort -n | cut -d' ' -f2- | sed -n '1,5p;$$p'   # the quietest five, the loudest

loud-test:   # LOUD, the output's compressor (app/loud.h): Clipper's sounds at OFF, +3 DB, +6 DB, nothing clipped
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal -Iapp -Ibase/include tools/loud_test.c -o $(B)/loud_test -lm
	$(B)/loud_test

onset-cal:   # ONSET's levels (app/synth.c's table): each burst's mean peak, the gain to 0.85
	@mkdir -p $(B)
	$(CC) -O2 -std=c99 -w -Ibase/include tools/onset_cal.c -o $(B)/onset_cal -lm
	$(B)/onset_cal

scale-names:   # the known scales' names, for the screen and the page (core/scale_names.h, web/scale_names.json)
	python3 tools/scale_names.py

clean:
	rm -rf build app/build

synth-cmp:   # the saw's filter tables against the exact coefficients: the output's difference and the CPU
	@mkdir -p $(B)
	$(CC) -O2 -std=c99 -Wall -Wextra -Werror -Ibase/include tools/synth_cmp.c -o $(B)/synth_cmp_tab -lm
	$(CC) -O2 -std=c99 -Wall -Wextra -Werror -Ibase/include -DSYNTH_EXACT tools/synth_cmp.c -o $(B)/synth_cmp_exact -lm
	$(B)/synth_cmp_tab $(B)/saw_tab.raw
	$(B)/synth_cmp_exact $(B)/saw_exact.raw
	python3 tools/synth_cmp.py $(B)/saw_tab.raw $(B)/saw_exact.raw 35

clp-expr:   # how each Clipper sound answers pressure and slide (build/desktop/clp_expr.tsv)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal app/clipper/clp.c tools/clp_expr.c -o $(B)/clp_expr -lm
	$(B)/clp_expr $(B)/clp_expr.tsv app/clipper/gen/clp_expr.h
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal app/clipper/clp.c tools/clp_expr.c -o $(B)/clp_expr -lm
	$(B)/clp_expr $(B)/clp_expr.tsv $(B)/clp_expr_again.h check

clp-split:   # the expression slots must leave each Clipper sound's voices split between the cores
	@mkdir -p $(B)
	$(CC) -O1 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_split.c -o $(B)/clp_split -lm
	$(B)/clp_split

ENGINES ?= SAMPLE,WHEEL
clp-race:   # Clipper's voices on two threads under ThreadSanitizer, bit for bit against one core
	@mkdir -p $(B)
	$(CC) -O1 -g -std=gnu99 -w -fsanitize=thread -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_race.c -o $(B)/clp_race -lm -lpthread
	TSAN_OPTIONS=halt_on_error=1 $(B)/clp_race $(ENGINES)

clp-bank:   # each Clipper sound's family by how it behaves (app/clipper/gen/clp_bank.h)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal -Iapp -Ibase/include app/clipper/clp.c app/synth.c tools/clp_bank.c -o $(B)/clp_bank -lm
	$(B)/clp_bank app/clipper/gen/clp_bank.h > $(B)/clp_bank.txt
	tail -5 $(B)/clp_bank.txt
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal -Iapp -Ibase/include app/clipper/clp.c app/synth.c tools/clp_bank.c -o $(B)/clp_bank -lm
	$(B)/clp_bank docs/SOUNDS.md list

yard-race:   # YARD's voices on two threads under ThreadSanitizer, bit for bit against one core
	@mkdir -p $(B)
	$(CC) -O1 -g -std=gnu99 -Wall -Wextra -Werror -fsanitize=thread -Ibase/include tools/yard_render.c -o $(B)/yard_race -lm -lpthread
	TSAN_OPTIONS=halt_on_error=1 $(B)/yard_race race

yard-render:   # YARD's sounds to listen to (build/desktop/yard_sounds.wav), and their CPU here
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -Wall -Wextra -Werror -Ibase/include tools/yard_render.c -o $(B)/yard_render -lm -lpthread
	$(B)/yard_render $(B)/yard_sounds.wav

wt-test:   # (0.19) YARD's TABLE: Vane's wavetables play, morph, and stay under Nyquist (tools/wt_test.c)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -Wall -Wextra -Werror -Ibase/include tools/wt_test.c -o $(B)/wt_test -lm
	$(B)/wt_test

VANE ?= ../vane
$(B)/windcore_cmp: core/windcore.c core/windcore.h core/windcore_data.h core/windcore_os1.h tools/windcore_cmp.cpp
	@mkdir -p $(B)
	$(CC) -O2 -std=c99 -Wall -Wextra -Werror -Icore -Ibase/include -c core/windcore.c -o $(B)/windcore.o
	$(CXX) -O2 -std=c++17 -I$(VANE)/WindCore -Icore -Ibase/include tools/windcore_cmp.cpp $(B)/windcore.o -o $@
windcore-cmp: $(B)/windcore_cmp   # (0.19) WindCore's C port against Vane's C++ (needs Vane beside: VANE=../vane)
	$(B)/windcore_cmp $(B)
windcore-cal: $(B)/windcore_cmp   # (0.19) WindCore at one times the rate: its tuning and level per note against Vane's
	$(B)/windcore_cmp --cal > $(B)/windcore_os1.h && mv $(B)/windcore_os1.h core/windcore_os1.h

clp-trim:   # each Clipper sound's trim: a chord of six under the master limiter (app/clipper/gen/clp_trim.h)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_trim.c -o $(B)/clp_trim -lm
	$(B)/clp_trim app/clipper/gen/clp_trim.h
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_trim.c -o $(B)/clp_trim -lm
	$(B)/clp_trim $(B)/clp_trim_again.h check
	$(B)/clp_trim fix app/clipper/gen/clp_trim.h   # (0.17.1) as loaded: a sound limited past 6 dB comes down

clp-names:   # Clipper's names for the computer's side of the user's Clipper sounds (web/clp_names.json)
	@mkdir -p $(B)
	$(CC) -O1 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_names.c -o $(B)/clp_names -lm
	$(B)/clp_names web/clp_names.json

loud-report:   # (0.17.1) every sound under several ways of playing beside its calibration: build/desktop/loud_report.md
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_loud.c -o $(B)/clp_loud -lm
	$(CC) -O2 -std=c99 -w -Ibase/include tools/yard_loud.c -o $(B)/yard_loud -lm
	$(B)/clp_loud --report > $(B)/clp_report.txt
	$(B)/yard_loud --report > $(B)/yard_report.txt
	python3 tools/loud_report.py $(B)/clp_report.txt $(B)/yard_report.txt > $(B)/loud_report.md
	sed -n '/## The spread/,/## Expression/p' $(B)/loud_report.md

clp-rebalance:   # (0.17.1) every sound's level on the maintainer's playing (tools/rebalance.py), then clp-trim's fix, then the report
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_loud.c -o $(B)/clp_loud -lm
	$(CC) -O2 -std=c99 -w -Ibase/include tools/yard_loud.c -o $(B)/yard_loud -lm
	$(B)/clp_loud --real > $(B)/clp_real.txt
	$(B)/yard_loud --real > $(B)/yard_real.txt
	python3 tools/rebalance.py $(B)/clp_real.txt $(B)/yard_real.txt
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/clp_trim.c -o $(B)/clp_trim -lm
	$(B)/clp_trim fix app/clipper/gen/clp_trim.h
	$(MAKE) loud-report

SUITE ?= ../mtilt-suite
clair-cmp:   # (0.22) CLAIR's C port against the suite's C++ (needs the suite beside, on a branch with packages/clair: SUITE=../mtilt-suite)
	@mkdir -p $(B)
	$(CC) -O2 -std=c99 -Wall -Wextra -Werror -DCL_WITH_BANK -Icore -Ibase/include -c core/clair.c -o $(B)/clair.o
	$(CXX) -O2 -std=c++17 -Wall -I$(SUITE)/packages/clair/cpp -Icore -Ibase/include tools/clair_cmp.cpp $(B)/clair.o -o $(B)/clair_cmp
	$(B)/clair_cmp

mg-cmp:   # Menagerie's engines' C port against the suite's C++ (needs the suite beside, on a branch with packages/menagerie/cpp: SUITE=../mtilt-suite)
	@mkdir -p $(B)
	$(CC) -O2 -std=c99 -Wall -Wextra -Werror -Wdouble-promotion -Wfloat-conversion -Icore -Ibase/include -c core/mg.c -o $(B)/mg.o
	$(CXX) -O2 -std=c++17 -Wall -I$(SUITE)/packages/menagerie/cpp -Icore -Ibase/include tools/mg_cmp.cpp $(B)/mg.o -o $(B)/mg_cmp
	$(B)/mg_cmp

MG_ENGINES = subtractive fm phasedist wavefold formant karplus modal
mg-tables:   # core/mg_tables.h again from the suite's engines (SUITE=../mtilt-suite; node)
	node $(SUITE)/packages/menagerie/cpp/build-c-tables.mjs core/mg_tables.h $(MG_ENGINES)

windcore-golden:   # WindCore's output as one hash: the same before and after a change meant to keep the sound exactly
	@mkdir -p $(B)
	$(CC) -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Werror -Icore -Ibase/include tools/windcore_golden.c core/windcore.c -o $(B)/windcore_golden -lm
	$(B)/windcore_golden

TAKE ?= take.mvt
take-level:   # (0.20) a take's loudness, stretch by stretch, through the sounds it changed to (tools/take_level.py)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -Ibase/include tools/take_level.c -o $(B)/take_level -lm
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -DTL_CLP -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal -Ibase/include tools/take_level.c -o $(B)/take_level_clp -lm
	python3 tools/take_level.py $(TAKE)

glide-test:   # (0.20) which sounds glide, and how (the engines' own glide, a note's own bend, the legato glide in mono)
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -w -Ibase/include tools/glide_test.c -o $(B)/glide_test -lm
	$(CC) -O2 -std=gnu99 -w -DPLAT_HOST -DTL_CLP -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal -Ibase/include tools/glide_test.c -o $(B)/glide_test_clp -lm
	$(B)/glide_test
	$(B)/glide_test_clp

SOUND ?= HORN
windcore-replay:   # a take from the FM-1 (the "everything" archive's .mvt) through a sound, timed block by block
	@mkdir -p $(B)
	$(CC) -O2 -std=gnu99 -Wall -Wextra -Ibase/include tools/windcore_replay.c -o $(B)/windcore_replay -lm
	$(B)/windcore_replay $(TAKE) $(SOUND)

yard-factory:   # YARD's factory sounds into the page (web/ysb.js YARD_FACTORY), from app/synth.c (tools/sync_check.py checks them)
	@mkdir -p $(B)
	$(CC) -O1 -std=gnu99 -Ibase/include -Iapp -Icore tools/yard_factory.c -o $(B)/yard_factory -lm
	$(B)/yard_factory > $(B)/yard_factory.js
	python3 -c "import re,sys; p='web/ysb.js'; s=open(p).read(); n=open('$(B)/yard_factory.js').read(); a=s.index('// <yard-factory>'); b=s.index('// </yard-factory>'); open(p,'w').write(s[:a]+'// <yard-factory>\\n'+n+s[b:])"

cushn-cost:   # (0.22) CUSHN's tank and the plate's alone, built as for a small in-order core (-Os, no vectors, no unrolling)
	@mkdir -p $(B)
	$(CC) -Os -fno-vectorize -fno-slp-vectorize -fno-unroll-loops -std=gnu99 -w -DPLAT_HOST -Iapp/clipper -Iapp/clipper/src -Iapp/clipper/gen -Iapp/clipper/hal tools/cushn_cost.c -o $(B)/cushn_cost -lm
	$(B)/cushn_cost
