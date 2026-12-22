# make
# make all
#     the whole project: ./corpus, ./kern, the webapp content, and the test
#     suite. The chorale-search build they need runs exactly once, because
#     they share it as the `build` prerequisite below rather than each
#     invoking $(MAKE) -C chorale-search for themselves
#
# make build
#     just the chorale-search binaries (forwards to `make -C chorale-search`).
#     Rarely needed on its own -- kern, corpus, fixtures and test all pull it in
#
# make kern
#     generate ./kern (bach-370-chorales scores with modulations and lyrics)
#     from annotations/ -- never committed, always derived.
#     This is the corpus the webapp serves to Verovio for rendering, so it
#     carries no computed spines. Only generated again if the sources, the
#     annotations or chorale-generate changed since the last time (./kern/.generated
#     records when that was), so a make that has nothing to do takes no time.
#     ./positions gets the position of every line of each score with it, for
#     the annotation of modulations in the webapp.
#
# make kern chor001 chor009
#     generate ./kern for only the given chorales
#
# make kern CHORALES="chor001 chor009"
#     same, via variable instead of extra args
#
# make corpus
#     generate ./corpus -- same scores as ./kern, plus the computed spines
#     (**deg, **mint, **metweight, **fb, **hint-xy) baked in. The tools read
#     them as they are instead of computing them, which is what makes a
#     full-corpus search take under a second instead of ~36s. Also never committed.
#     Takes chorale ids the same way `make kern` does, and like it is only
#     generated again if something changed (./corpus/.generated).
#
# make webapp
#     generate chorale-webapp/content/bach-chorales from ./kern with
#     chorale-webapp/scripts/extract-bach-chorales.mjs: one YAML file per chorale
#     with the metadata for the chorale pages. The key, the meter and the
#     length come from chorale-info. Installs the webapp's npm
#     dependencies first if chorale-webapp/node_modules is missing or older
#     than its package-lock.json. Runs only if one of its inputs changed and
#     writes only changed files (see Nuxt Content below). Never committed
#
#     The same for chorale-webapp/content/collection-chorales from the submodules of the
#     collections in chorale-webapp/shared/utils/chorale-collections.js, with
#     chorale-webapp/scripts/extract-collection-chorales.mjs. They are only shown, not searched
#
#     Measures with chorale-webapp/scripts/diminution-progress.mjs how much of
#     annotations/bach-diminutions.json the queries of the diminutions find, for the home
#     page: chorale-webapp/diminution-progress.json
#
# make analyses
#     generate chorale-webapp/content/analysis-results from ./corpus with chorale-group:
#     one JSON file for each analysis in chorale-webapp/analyses,
#     the tables the lessons show. Every group is checked against its own query
#     (--verify), so a table only ever states what its queries find. A table is
#     generated again only if its analysis, the corpus or chorale-group is newer,
#     and replaced only if it differs (see Nuxt Content below);
#     `make -j analyses` generates them side by side. Never committed
#
# make history
#     write the last commit of every content file to chorale-webapp/content-history.json,
#     for builds without git (Docker). Needs the full history. Never committed
#
# make stats
#     check the `stat` of each question in chorale-webapp/content/faq against ./corpus.
#     `node chorale-webapp/scripts/check-learn-stats.mjs --write` corrects the counts
#
# Nuxt Content
#     its dev server rebuilds its whole database for every file in content/ that
#     changes, so the targets above leave unchanged files alone. The .generated
#     markers record when they last ran
#
# make clean
#     remove the generated ./kern, ./corpus and chorale-webapp/content/bach-chorales
#     directories -- only what this Makefile itself produces. The
#     chorale-search build survives, so the next `make kern` does not
#     recompile it; use clean-build for that
#
# make clean-build
#     forwards to `make -C chorale-search clean` (removes its build/)
#
# make clean-deps
#     forwards to `make -C chorale-search clean-deps` (removes its
#     external/, so the next build downloads the pinned libraries again)
#
# make distclean
#     clean plus everything chorale-search generates, i.e. back to a freshly
#     cloned tree. Leaves chorale-webapp/ alone apart from what clean removes
#
# make fixtures
#     wipe chorale-search/tests/fixtures/ and regenerate it (with
#     modulations applied, same as `make kern`) for the chorales listed in
#     FIXTURE_CHORALES below -- these ARE committed, unlike ./kern
#
# make test
#     run the chorale-search test suite (after `build`, via its run-tests
#     target -- so it does not configure and build a second time)
#
# make test-if-changed
#     the same, but only if a test binary or fixture changed since the last
#     passing run. This is what `make all` runs
#
# make test-diminutions
#     check the queries of the diminutions against the chorales annotated in
#     annotations/bach-diminutions.json and the single passages of
#     annotations/bach-diminution-test-cases.json. Not part of `make test`

# Single source of truth for "this is a target, not a chorale id". The catch-all
# rule at the bottom means anything missing from this list would silently be
# passed to chorale-generate as a chorale id instead.
TARGETS := all build kern corpus webapp analyses history stats clean clean-build clean-deps distclean fixtures test test-if-changed test-diminutions

.PHONY: $(TARGETS)
.DEFAULT_GOAL := all

CHORALES += $(filter-out $(TARGETS),$(MAKECMDGOALS))

FIXTURE_CHORALES := chor001 chor005 chor006 chor008 chor009 chor029 chor039 chor103

CHORALE_GENERATE := ./chorale-search/build/chorale-generate
CHORALE_GROUP := ./chorale-search/build/chorale-group
CHORALE_INFO := ./chorale-search/build/chorale-info
ANALYSES := $(wildcard chorale-webapp/analyses/*.json)
ANALYSIS_RESULTS_DIR := chorale-webapp/content/analysis-results
ANALYSIS_MARKERS := $(patsubst chorale-webapp/analyses/%.json,$(ANALYSIS_RESULTS_DIR)/.%.generated,$(ANALYSES))
BACH_CHORALES_MARKER := chorale-webapp/content/bach-chorales/.generated
COLLECTION_CHORALES_MARKER := chorale-webapp/content/collection-chorales/.generated
DIMINUTION_PROGRESS := chorale-webapp/diminution-progress.json
LEARN_STATS_MARKER := chorale-webapp/content/.stats-checked
LEARN_STATS_PAGES := $(wildcard chorale-webapp/content/faq/*.md)
CHORALE_SEARCH := ./chorale-search/build/chorale-search
# The submodules of chorale-webapp/shared/utils/chorale-collections.js.
COLLECTION_KERN := $(wildcard kittel-24-chorales/kern/*.krn schiorring-choral-bog/kern/*.krn)
EXTRACT_SCRIPT_MODULES := chorale-webapp/scripts/humdrum-reference-records.mjs chorale-webapp/scripts/write-if-changed.mjs
MODULATIONS := annotations/bach-modulations.json
LYRICS := annotations/bach-lyrics.json
SOURCE_KERN := bach-370-chorales/kern

all: build corpus kern webapp analyses history stats test-if-changed

build:
	$(MAKE) -C chorale-search

# chorale-generate is one of the tools that `build` makes. Saying so lets what is generated depend on
# that file, so it is generated again if `build` changed it, and only then.
$(CHORALE_GENERATE): build ;
$(CHORALE_GROUP): build ;
$(CHORALE_INFO): build ;
$(CHORALE_SEARCH): build ;

# Everything the generated chorales are made of. The marker files record when they were generated
# last, so that generating them again is left out if none of this is newer.
CHORALE_INPUTS := $(wildcard $(SOURCE_KERN)/*.krn) $(MODULATIONS) $(LYRICS) $(CHORALE_GENERATE) $(CHORALE_INFO)

# Without chorale ids the whole of it is generated, if something changed. With ids it is generated
# for just those, which leaves the marker alone, since the rest is not up to date because of it.
ifeq ($(CHORALES),)
kern: kern/.generated
corpus: corpus/.generated
else
kern: build
	$(CHORALE_GENERATE) $(SOURCE_KERN) kern/bach-370-chorales \
		--modulations $(MODULATIONS) \
		--lyrics $(LYRICS) \
		$(CHORALES)
	$(CHORALE_INFO) --positions-dir positions/bach-370-chorales --source-kern-dir $(SOURCE_KERN) $(CHORALES:%=kern/bach-370-chorales/%.krn)

corpus: build
	$(CHORALE_GENERATE) $(SOURCE_KERN) corpus/bach-370-chorales \
		--modulations $(MODULATIONS) \
		--lyrics $(LYRICS) \
		--add-computed-spines \
		$(CHORALES)
endif

kern/.generated: $(CHORALE_INPUTS)
	$(CHORALE_GENERATE) $(SOURCE_KERN) kern/bach-370-chorales \
		--modulations $(MODULATIONS) \
		--lyrics $(LYRICS)
	$(CHORALE_INFO) --positions-dir positions/bach-370-chorales --source-kern-dir $(SOURCE_KERN) kern/bach-370-chorales
	@touch $@

corpus/.generated: $(CHORALE_INPUTS)
	$(CHORALE_GENERATE) $(SOURCE_KERN) corpus/bach-370-chorales \
		--modulations $(MODULATIONS) \
		--lyrics $(LYRICS) \
		--add-computed-spines
	@touch $@

chorale-webapp/node_modules: chorale-webapp/package-lock.json
	npm ci --prefix chorale-webapp
	touch chorale-webapp/node_modules

webapp: kern $(BACH_CHORALES_MARKER) $(COLLECTION_CHORALES_MARKER) $(DIMINUTION_PROGRESS)

$(BACH_CHORALES_MARKER): kern/.generated chorale-webapp/scripts/extract-bach-chorales.mjs $(EXTRACT_SCRIPT_MODULES) $(CHORALE_INFO) chorale-webapp/node_modules
	node chorale-webapp/scripts/extract-bach-chorales.mjs --only-changed
	@touch $@

$(COLLECTION_CHORALES_MARKER): $(COLLECTION_KERN) chorale-webapp/shared/utils/chorale-collections.js chorale-webapp/scripts/extract-collection-chorales.mjs $(EXTRACT_SCRIPT_MODULES) chorale-webapp/node_modules
	node chorale-webapp/scripts/extract-collection-chorales.mjs --only-changed
	@touch $@

$(DIMINUTION_PROGRESS): kern/.generated annotations/bach-diminutions.json annotations/bach-diminution-test-cases.json chorale-search/queries/diminutions.json $(CHORALE_SEARCH) chorale-webapp/scripts/diminution-progress.mjs
	node chorale-webapp/scripts/diminution-progress.mjs

analyses: $(ANALYSIS_MARKERS)

# Written to a temporary file first, so a failing analysis leaves no table behind.
$(ANALYSIS_RESULTS_DIR)/.%.generated: chorale-webapp/analyses/%.json corpus/.generated $(CHORALE_GROUP)
	@mkdir -p $(@D)
	$(CHORALE_GROUP) corpus/bach-370-chorales --verify --query-file $< > $(@D)/$*.json.tmp || { rm -f $(@D)/$*.json.tmp; exit 1; }
	@if cmp -s $(@D)/$*.json.tmp $(@D)/$*.json; then rm $(@D)/$*.json.tmp; else mv $(@D)/$*.json.tmp $(@D)/$*.json; fi
	@touch $@

history:
	node chorale-webapp/scripts/content-history.mjs

stats: $(LEARN_STATS_MARKER)

$(LEARN_STATS_MARKER): $(LEARN_STATS_PAGES) corpus/.generated $(CHORALE_SEARCH) chorale-webapp/scripts/check-learn-stats.mjs chorale-webapp/node_modules
	node chorale-webapp/scripts/check-learn-stats.mjs
	@touch $@

clean:
	rm -rf kern positions corpus chorale-webapp/content/bach-chorales chorale-webapp/content/collection-chorales chorale-webapp/content/analysis-results $(DIMINUTION_PROGRESS)

clean-build:
	$(MAKE) -C chorale-search clean

clean-deps:
	$(MAKE) -C chorale-search clean-deps

distclean: clean
	$(MAKE) -C chorale-search distclean

fixtures: build
	rm -rf chorale-search/tests/fixtures
	mkdir -p chorale-search/tests/fixtures
	$(CHORALE_GENERATE) $(SOURCE_KERN) chorale-search/tests/fixtures \
		--modulations $(MODULATIONS) \
		--lyrics $(LYRICS) \
		$(FIXTURE_CHORALES)

test: build
	$(MAKE) -C chorale-search run-tests

test-if-changed: build
	$(MAKE) -C chorale-search run-tests-if-changed

test-diminutions: build
	$(MAKE) -C chorale-search run-test-diminutions

# lets chorale IDs passed after `kern` (e.g. `make kern chor001`) be picked up
# as $(CHORALES) above instead of make trying to build them as targets.
%:
	@:
