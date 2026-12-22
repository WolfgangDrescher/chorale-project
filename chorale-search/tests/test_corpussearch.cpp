#include "test_framework.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "CorpusSearch.hpp"
#include "HumdrumChorale.hpp"
#include "PatternRepeat.hpp"
#include "Query.hpp"

using choralesearch::ChoraleIdRange;
using choralesearch::CorpusSearch;
using choralesearch::CountRange;
using choralesearch::HumdrumChorale;
using choralesearch::NoteSection;
using choralesearch::PatternPosition;
using choralesearch::PatternRepeat;
using choralesearch::Query;
using choralesearch::Result;
using choralesearch::SimultaneousGroup;

// Every fixture chorale has exactly 6 soprano fermatas except chor006.krn (added
// for rest-matching coverage) with 4, chor005.krn with 8 and chor008.krn with 9
// (both added for ornament coverage); all three sort between chor001 and chor009.
// Tests below exercise CorpusSearch behaviour (file discovery, aggregation,
// result mapping, limit truncation), not AttributeMatcher.

TEST_CASE(run_one_reports_the_line_of_every_named_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"as", {"$fermata"}}, {"fermata", {"true"}}}}},
    };
    auto results = search.runOne(chorale, q);

    REQUIRE(results.size() == 6u);
    for (const Result& r : results) {
        REQUIRE(r.namedPositionLines.size() == 1u);
        CHECK_EQ(r.namedPositionLines.at("$fermata"), r.endLineNumber);
        CHECK(r.startLineNumber < r.endLineNumber);
    }
}

TEST_CASE(run_one_reports_the_line_of_a_named_position_the_voice_only_holds) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    // Driven by the pair, so the soprano also holds its note where only the bass moves.
    Query q{
        .feature = "hint-14",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"as", {"$note"}}, {"hint-14", {"*"}}}}},
    };
    auto results = search.runOne(chorale, q);

    bool foundHeld = false;
    for (const Result& r : results) {
        CHECK_EQ(r.namedPositionLines.at("$note"), r.startLineNumber);
        foundHeld = foundHeld || chorale.tokenAtLine("kern", 4, static_cast<int>(r.startLineNumber)) == nullptr;
    }
    CHECK(foundHeld);
}

TEST_CASE(run_one_reports_no_line_for_a_named_position_that_repeats) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"as", {"$run"}}, {"!fermata", {"true"}}}, .repeat = PatternRepeat{.min = 1}},
                    PatternPosition{.keys = {{"as", {"$fermata"}}, {"fermata", {"true"}}}}},
    };
    auto results = search.runOne(chorale, q);

    REQUIRE(!results.empty());
    for (const Result& r : results) {
        CHECK(!r.namedPositionLines.contains("$run"));
        CHECK_EQ(r.namedPositionLines.at("$fermata"), r.endLineNumber);
    }
}

TEST_CASE(run_one_populates_result_fields_from_a_real_match) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path()); // corpusRoot is unused by runOne, but the constructor needs one
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    auto results = search.runOne(chorale, q);

    REQUIRE(results.size() == 6u);
    const Result& r = results[0];
    CHECK_EQ(r.choraleId, std::string("chor029"));
    CHECK_EQ(r.feature, std::string("kern"));
    CHECK_EQ(r.voice, std::size_t{4});
    CHECK(r.startLineNumber > 0);
    CHECK_EQ(r.startLineNumber, r.endLineNumber); // single-position pattern
	CHECK_EQ(r.startPosition, std::string("7"));
    CHECK_EQ(r.endPosition, std::string("7"));
}

TEST_CASE(run_one_driven_by_key_finds_each_region_once_over_all_voices) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "key",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"keyChange", {"true"}}}}},
    };
    auto results = search.runOne(chorale, q);

    REQUIRE(results.size() == 4u);
    CHECK_EQ(results[0].voice, std::size_t{4});
    CHECK_EQ(results[0].startPosition, std::string("30"));
    CHECK_EQ(results[0].linkedSections.size(), std::size_t{4});
}

TEST_CASE(run_reports_progress_once_per_chorale_file) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    std::size_t files = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(fixturesDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".krn") ++files;
    }

    CorpusSearch search(fixturesDir);
    std::vector<choralesearch::SearchProgress> reports;
    search.setProgressCallback([&](const choralesearch::SearchProgress& progress) { reports.push_back(progress); });
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    search.run(q);

    REQUIRE(reports.size() == files);
    for (std::size_t i = 0; i < reports.size(); ++i) {
        CHECK_EQ(reports[i].choralesSearched, i + 1);
        CHECK_EQ(reports[i].choralesTotal, files);
    }
}

TEST_CASE(run_one_truncates_results_at_the_query_limit) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
        .limit = 2, // out of 6 available
    };
    auto results = search.runOne(chorale, q);
    CHECK_EQ(results.size(), std::size_t{2});
}

TEST_CASE(run_searches_a_single_file_used_as_the_corpus_root) {
    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    auto results = search.run(q);
    REQUIRE(results.size() == 6u);
    CHECK_EQ(results[0].choraleId, std::string("chor029"));
}

TEST_CASE(run_finds_in_a_loaded_corpus_what_it_finds_in_the_files) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    CorpusSearch fromFiles(fixturesDir);
    CorpusSearch loaded(fixturesDir);
    loaded.loadCorpus();

    const auto expected = fromFiles.run(q);
    for (int run = 0; run < 2; ++run) {
        const auto results = loaded.run(q);
        REQUIRE(results.size() == expected.size());
        for (std::size_t i = 0; i < results.size(); ++i) {
            CHECK_EQ(results[i].choraleId, expected[i].choraleId);
            CHECK_EQ(results[i].startLineNumber, expected[i].startLineNumber);
        }
    }
}

TEST_CASE(a_loaded_corpus_changes_only_when_it_is_loaded_again) {
    namespace fs = std::filesystem;
    const fs::path corpus = minitest::tempFile("corpus");
    fs::create_directories(corpus);
    fs::copy_file(FIXTURE_CHORALE("chor029"), corpus / "chor029.krn");
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    CorpusSearch search(corpus);
    search.loadCorpus();
    CHECK_EQ(search.run(q).size(), std::size_t{6});

    fs::copy_file(FIXTURE_CHORALE("chor001"), corpus / "chor001.krn");
    CHECK_EQ(search.run(q).size(), std::size_t{6});
    search.loadCorpus();
    CHECK_EQ(search.run(q).size(), std::size_t{12});

    // chor006 has 4 fermatas in the soprano.
    const auto before = fs::last_write_time(corpus / "chor029.krn");
    fs::copy_file(FIXTURE_CHORALE("chor006"), corpus / "chor029.krn", fs::copy_options::overwrite_existing);
    fs::last_write_time(corpus / "chor029.krn", before + std::chrono::seconds(1));
    search.loadCorpus();
    CHECK_EQ(search.run(q).size(), std::size_t{10});

    fs::remove(corpus / "chor001.krn");
    search.loadCorpus();
    CHECK_EQ(search.run(q).size(), std::size_t{4});
}

TEST_CASE(run_aggregates_matches_across_every_file_in_a_directory_corpus_root) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    auto results = search.run(q);

    CHECK_EQ(results.size(), std::size_t{51}); // 6 fermatas x 5 fixture chorales, plus chor005's 8, chor006's 4, chor008's 9
    std::vector<std::string> ids;
    for (const auto& r : results) ids.push_back(r.choraleId);
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    CHECK_EQ(ids, (std::vector<std::string>{"chor001", "chor005", "chor006", "chor008", "chor009", "chor029",
                                            "chor039", "chor103"}));
}

// The parallel fifths downwards of chor008, between every pair of voices: both voices of the pair move down into
// the interval the pair has again. A query over all voice pairs (hint-**) is the query of each pair, the pair
// named in the pattern (hint-@pair), in the voices and in the groups, and each result has its pair as feature.
TEST_CASE(a_query_over_all_voice_pairs_finds_what_a_query_for_each_pair_finds_and_says_which_pair) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CorpusSearch search(chorale.path());

    Query all{
        .feature = "hint-**",
        .voices = "@upper",
        .pattern = {PatternPosition{.keys = {{"hint-@pair", {"P5"}}}}, PatternPosition{.keys = {{"hint-@pair", {"P5"}}}}},
        .hintReduceCompound = true,
    };
    for (const char* voice : {"@lower", "@upper"}) {
        SimultaneousGroup group{
            .feature = "mint",
            .voices = voice,
            .pattern = {PatternPosition{.keys = {{"!kern", {"r"}}}}, PatternPosition{.keys = {{"mint", {"-"}}}}},
            .simultaneousAlignment = "end",
        };
        all.simultaneousWith.push_back(group);
    }
    const auto found = search.runOne(chorale, all);
    REQUIRE(!found.empty());
    // The notes of the parallel: a section of each of the two voices of the pair, as its group found it, from the
    // line it attacked its first note on, which can be before the sonority the match starts in, to the line it
    // moved on.
    for (const Result& r : found) {
        REQUIRE(r.linkedSections.size() == 2u);
        std::set<std::size_t> voices;
        for (const NoteSection& section : r.linkedSections) {
            voices.insert(section.voice);
            CHECK(section.startLineNumber <= r.startLineNumber);
            CHECK_EQ(section.endLineNumber, r.endLineNumber);
        }
        CHECK(voices == (std::set<std::size_t>{static_cast<std::size_t>(r.feature[5] - '0'),
                                               static_cast<std::size_t>(r.feature[6] - '0')}));
    }
    CHECK(std::is_sorted(found.begin(), found.end(),
                         [](const Result& a, const Result& b) { return a.startLineNumber < b.startLineNumber; }));

    std::size_t expected = 0;
    for (const std::string pair : {"12", "13", "14", "23", "24", "34"}) {
        Query one = all;
        one.feature = "hint-" + pair;
        one.voices = pair.substr(1);
        one.pattern = {PatternPosition{.keys = {{one.feature, {"P5"}}}}, PatternPosition{.keys = {{one.feature, {"P5"}}}}};
        one.simultaneousWith[0].voices = pair.substr(0, 1);
        one.simultaneousWith[1].voices = pair.substr(1);
        const auto expectedForPair = search.runOne(chorale, one);
        const auto foundForPair = std::count_if(found.begin(), found.end(),
                                                [&](const Result& r) { return r.feature == one.feature; });
        CHECK_EQ(static_cast<std::size_t>(foundForPair), expectedForPair.size());
        expected += expectedForPair.size();
    }
    CHECK_EQ(found.size(), expected);
}

// A value may read the pair a query over voice pairs searches at an earlier position ("#1" under hint-@pair, or
// "#1.hint-@pair"): it is the pair's spine for each pair, as the key is.
TEST_CASE(a_query_over_all_voice_pairs_reads_the_pair_it_searches_at_an_earlier_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CorpusSearch search(chorale.path());

    struct Reading { const char* key; const char* reference; const char* keyOfPair; };
    for (const Reading& reading : {Reading{"hint-@pair", "#1", ""}, Reading{"hint-@pair", "#1.hint-@pair", ""},
                                   Reading{"hint-@pair.number", "#1.hint-@pair.number", ".number"}}) {
        Query all{
            .feature = "hint-**",
            .voices = "@lower",
            .pattern = {PatternPosition{.keys = {{"hint-@pair", {"P5", "P8"}}}}, PatternPosition{.keys = {{reading.key, {reading.reference}}}}},
            .hintReduceCompound = true,
        };
        const auto found = search.runOne(chorale, all);
        REQUIRE(!found.empty());

        std::size_t expected = 0;
        for (const std::string pair : {"12", "13", "14", "23", "24", "34"}) {
            Query one = all;
            one.feature = "hint-" + pair;
            one.voices = pair.substr(0, 1);
            one.pattern = {PatternPosition{.keys = {{one.feature, {"P5", "P8"}}}},
                           PatternPosition{.keys = {{one.feature + reading.keyOfPair, {"#1"}}}}};
            const auto expectedForPair = search.runOne(chorale, one);
            const auto foundForPair = std::count_if(found.begin(), found.end(),
                                                    [&](const Result& r) { return r.feature == one.feature; });
            CHECK_EQ(static_cast<std::size_t>(foundForPair), expectedForPair.size());
            expected += expectedForPair.size();
        }
        CHECK_EQ(found.size(), expected);
    }
}

TEST_CASE(a_query_over_a_set_of_voice_pairs_only_searches_the_pairs_of_the_set_and_honours_the_limit) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CorpusSearch search(chorale.path());

    Query withSoprano{
        .feature = "hint-*4",
        .voices = "@upper",
        .pattern = {PatternPosition{.keys = {{"hint-@pair", {"P8"}}}}},
    };
    const auto found = search.runOne(chorale, withSoprano);
    REQUIRE(found.size() > 2u);
    for (const Result& r : found) {
        CHECK(r.feature == "hint-14" || r.feature == "hint-24" || r.feature == "hint-34");
    }

    withSoprano.limit = 2;
    CHECK_EQ(search.runOne(chorale, withSoprano).size(), std::size_t{2});
}

// A star stands for any voice in its place, the lower voice of a pair first: hint-2* is the tenor with a voice above
// (23, 24), hint-*2 with the bass below (12), and a set that has no pair (hint-4*, the soprano below another voice)
// finds nothing.
TEST_CASE(a_set_of_voice_pairs_is_the_pairs_whose_lower_and_upper_voice_match_the_digits) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CorpusSearch search(chorale.path());

    for (const auto& [set, pairs] : std::vector<std::pair<std::string, std::set<std::string>>>{
             {"hint-2*", {"hint-23", "hint-24"}}, {"hint-*2", {"hint-12"}}, {"hint-1*", {"hint-12", "hint-13", "hint-14"}},
             {"hint-4*", {}}}) {
        Query query{
            .feature = set,
            .voices = "@upper",
            .pattern = {PatternPosition{.keys = {{"hint-@pair", {"*"}}}}},
        };
        std::set<std::string> found;
        for (const Result& r : search.runOne(chorale, query)) found.insert(r.feature);
        CHECK(found == pairs);
    }
}

// The spine of a pair is the same whichever voice reads it: a query over all pairs that names no voice finds each
// interval once.
TEST_CASE(a_query_over_all_voice_pairs_that_names_no_voice_finds_each_interval_once) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CorpusSearch search(chorale.path());

    Query upper{
        .feature = "hint-**",
        .voices = "@upper",
        .pattern = {PatternPosition{.keys = {{"hint-@pair", {"P8"}}}}},
    };
    Query all = upper;
    all.voices = "all";
    const auto expected = search.runOne(chorale, upper);
    REQUIRE(!expected.empty());
    CHECK_EQ(search.runOne(chorale, all).size(), expected.size());
}

// A query over voice pairs that reads all voices reads each pair once, however all voices are written. A set in the
// pattern stays any of its pairs: a fifth of any pair, wherever the soprano sounds with another voice, is found more
// often than a fifth of the pair searched.
TEST_CASE(a_query_over_voice_pairs_reads_each_pair_once_and_keeps_another_set_any_of_its_pairs) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CorpusSearch search(chorale.path());

    Query query{
        .feature = "hint-**",
        .pattern = {PatternPosition{.keys = {{"hint-@pair", {"P8"}}}}},
    };
    const auto once = search.runOne(chorale, query);
    REQUIRE(!once.empty());
    for (const char* voices : {"ALL", "", "1234"}) {
        query.voices = voices;
        CHECK_EQ(search.runOne(chorale, query).size(), once.size());
    }

    Query anyPair{
        .feature = "hint-*4",
        .pattern = {PatternPosition{.keys = {{"hint-@pair", {"*"}}, {"hint-**", {"P5"}}}}},
    };
    Query ownPair = anyPair;
    ownPair.pattern = {PatternPosition{.keys = {{"hint-@pair", {"P5"}}}}};
    CHECK(search.runOne(chorale, anyPair).size() > search.runOne(chorale, ownPair).size());
}

// Over a corpus, a query over voice pairs keeps to the chorales of its filter and to its limit.
TEST_CASE(run_searches_the_voice_pairs_of_the_chorales_of_the_filter_up_to_the_limit) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);

    Query query{
        .feature = "hint-**",
        .pattern = {PatternPosition{.keys = {{"hint-@pair", {"P8"}}}}},
    };
    query.choraleFilter.ids = {ChoraleIdRange{.text = "8", .first = 8, .last = 8}};
    const auto found = search.run(query);
    REQUIRE(!found.empty());
    for (const Result& r : found) CHECK_EQ(r.choraleId, std::string("chor008"));
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CHECK_EQ(found.size(), search.runOne(chorale, query).size());

    query.choraleFilter = {};
    query.limit = 3;
    CHECK_EQ(search.run(query).size(), std::size_t{3});
}

// A result links the sections of notes it is made of, so the page can mark them.
TEST_CASE(a_result_links_the_section_of_the_voice_searched_and_the_sections_of_its_simultaneous_groups) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query fermatas{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    for (const Result& r : search.runOne(chorale, fermatas)) {
        REQUIRE(r.linkedSections.size() == 1u);
        CHECK_EQ(r.linkedSections[0].feature, std::string("kern"));
        CHECK_EQ(r.linkedSections[0].voice, std::size_t{4});
        CHECK_EQ(r.linkedSections[0].startLineNumber, r.startLineNumber);
        CHECK_EQ(r.linkedSections[0].endLineNumber, r.startLineNumber);
        CHECK_EQ(r.linkedSections[0].startPosition, r.startPosition);
    }

    // With the bass under it: the note the bass attacks on the same line.
    SimultaneousGroup bass{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };
    fermatas.simultaneousWith = {bass};
    const auto withBass = search.runOne(chorale, fermatas);
    REQUIRE(!withBass.empty());
    for (const Result& r : withBass) {
        REQUIRE(r.linkedSections.size() == 2u);
        CHECK_EQ(r.linkedSections[0].voice, std::size_t{1});
        CHECK_EQ(r.linkedSections[1].voice, std::size_t{4});
        CHECK_EQ(r.linkedSections[0].startLineNumber, r.startLineNumber);
        CHECK_EQ(r.linkedSections[1].startLineNumber, r.startLineNumber);
    }
}

TEST_CASE(a_result_of_a_pair_spine_or_a_hint_voice_key_links_the_voices_of_the_pair) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query pair{
        .feature = "hint-14",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"hint-14", {"*"}}}}, PatternPosition{.keys = {{"hint-14", {"*"}}}}},
    };
    const auto found = search.runOne(chorale, pair);
    REQUIRE(!found.empty());
    for (const Result& r : found) {
        std::set<std::size_t> linked;
        for (const NoteSection& section : r.linkedSections) linked.insert(section.voice);
        CHECK(linked == (std::set<std::size_t>{1, 4}));
        // A section of each voice, over the whole match.
        REQUIRE(r.linkedSections.size() == 2u);
        for (const NoteSection& section : r.linkedSections) {
            CHECK_EQ(section.feature, std::string("hint-14"));
            CHECK_EQ(section.startLineNumber, r.startLineNumber);
            CHECK_EQ(section.endLineNumber, r.endLineNumber);
        }
    }

    // The alto with the tenor: the walked voice and the voice of the key.
    Query key{
        .feature = "kern",
        .voices = "alto",
        .pattern = {PatternPosition{.keys = {{"hint-2", {"*"}}}}},
    };
    const auto withTenor = search.runOne(chorale, key);
    REQUIRE(!withTenor.empty());
    for (const Result& r : withTenor) {
        REQUIRE(r.linkedSections.size() == 2u);
        CHECK_EQ(r.linkedSections[0].voice, std::size_t{2});
        CHECK_EQ(r.linkedSections[0].feature, std::string("hint-2"));
        CHECK_EQ(r.linkedSections[1].voice, std::size_t{3});
        CHECK_EQ(r.linkedSections[1].feature, std::string("kern"));
    }
}

// The soprano is linked at the positions that name it, not at the position in between: three notes of the alto, the
// soprano's octave on the first and the last.
TEST_CASE(a_hint_voice_key_links_the_other_voice_at_the_positions_that_name_it_only) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query query{
        .feature = "kern",
        .voices = "alto",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}, {"hint-4", {"*"}}}}, PatternPosition{.keys = {{"kern", {"*"}}}},
                    PatternPosition{.keys = {{"kern", {"*"}}, {"hint-4", {"*"}}}}},
    };
    const auto found = search.runOne(chorale, query);
    REQUIRE(found.size() > 2u);
    for (const Result& r : found) {
        std::vector<NoteSection> alto;
        std::vector<NoteSection> soprano;
        for (const NoteSection& section : r.linkedSections) (section.voice == 3 ? alto : soprano).push_back(section);
        REQUIRE(alto.size() == 1u);
        REQUIRE(soprano.size() == 2u);
        CHECK_EQ(alto[0].startLineNumber, r.startLineNumber);
        CHECK_EQ(alto[0].endLineNumber, r.endLineNumber);
        CHECK_EQ(soprano[0].feature, std::string("hint-4"));
        CHECK_EQ(soprano[0].startLineNumber, r.startLineNumber);
        CHECK_EQ(soprano[0].endLineNumber, r.startLineNumber);
        CHECK_EQ(soprano[1].startLineNumber, r.endLineNumber);
        CHECK_EQ(soprano[1].endLineNumber, r.endLineNumber);
    }
}

// A group links the notes it found by its own rules: both voices of a pair spine, the voice of a hint-<voice> key, and
// every voice it matched in.
TEST_CASE(a_group_links_the_voices_of_its_pair_its_hint_keys_and_every_voice_it_matched_in) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query fermatas{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    SimultaneousGroup pair{
        .feature = "hint-23",
        .voices = "alto",
        .pattern = {PatternPosition{.keys = {{"hint-23", {"*"}}}}},
    };
    Query withPair = fermatas;
    withPair.simultaneousWith = {pair};
    const auto foundWithPair = search.runOne(chorale, withPair);
    REQUIRE(!foundWithPair.empty());
    for (const Result& r : foundWithPair) {
        std::set<std::size_t> linked;
        for (const NoteSection& section : r.linkedSections) {
            if (section.feature == "hint-23") linked.insert(section.voice);
        }
        CHECK(linked == (std::set<std::size_t>{2, 3}));
    }

    SimultaneousGroup key{
        .feature = "kern",
        .voices = "tenor",
        .pattern = {PatternPosition{.keys = {{"hint-1", {"*"}}}}},
    };
    Query withKey = fermatas;
    withKey.simultaneousWith = {key};
    const auto foundWithKey = search.runOne(chorale, withKey);
    REQUIRE(!foundWithKey.empty());
    for (const Result& r : foundWithKey) {
        std::set<std::size_t> linked;
        for (const NoteSection& section : r.linkedSections) linked.insert(section.voice);
        CHECK(linked == (std::set<std::size_t>{1, 2, 4}));
    }

    SimultaneousGroup everyVoice{
        .feature = "kern",
        .voices = "all",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };
    Query withEveryVoice = fermatas;
    withEveryVoice.simultaneousWith = {everyVoice};
    const auto foundWithEveryVoice = search.runOne(chorale, withEveryVoice);
    REQUIRE(!foundWithEveryVoice.empty());
    std::size_t complete = 0;
    for (const Result& r : foundWithEveryVoice) {
        std::set<std::size_t> linked;
        for (const NoteSection& section : r.linkedSections) linked.insert(section.voice);
        if (linked == std::set<std::size_t>{1, 2, 3, 4}) ++complete;
    }
    CHECK(complete > 0u);
}

// A melodic interval that starts at the note before begins its section at that note, in the voice searched and in a
// group alike.
TEST_CASE(a_result_links_the_voices_a_key_of_another_voice_names) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    CorpusSearch search(chorale.path());
    auto voicesLinkedTo = [&](const std::string& reference) {
        Query query{.feature = "kern", .voices = "soprano", .pattern = {PatternPosition{.keys = {{reference + ":deg", {"*"}}}}}};
        const auto found = search.runOne(chorale, query);
        std::set<std::size_t> voices;
        for (const NoteSection& section : found.front().linkedSections) {
            if (section.feature == reference) voices.insert(section.voice);
        }
        return voices;
    };
    CHECK(voicesLinkedTo("@1") == (std::set<std::size_t>{1}));
    CHECK(voicesLinkedTo("@allBelow") == (std::set<std::size_t>{1, 2, 3}));
    // Which of the voices below matched is not known.
    CHECK(voicesLinkedTo("@anyBelow").empty());
}

TEST_CASE(a_melodic_interval_from_the_note_before_begins_its_section_at_that_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query query{
        .feature = "mint",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"mint", {"+"}}}}},
        .mintStartAtPreviousToken = true,
    };
    SimultaneousGroup bass{
        .feature = "mint",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"mint", {"-"}}}}},
        .simultaneousAlignment = "end",
    };
    query.simultaneousWith = {bass};
    const auto found = search.runOne(chorale, query);
    REQUIRE(!found.empty());
    for (const Result& r : found) {
        REQUIRE(r.linkedSections.size() == 2u);
        for (const NoteSection& section : r.linkedSections) {
            CHECK(section.startLineNumber < section.endLineNumber);
            CHECK_EQ(section.endLineNumber, r.endLineNumber);
            if (section.voice == 4) CHECK_EQ(section.startLineNumber, r.startLineNumber);
        }
    }
}

// An fb key links the voices that make its figure, at the position that names it: in chor029 the bass walks
// 3-4-5-1 into a fermata with a fourth above the 5, which is the alto's g over the D (line 110: D d g a).
TEST_CASE(an_fb_key_links_the_voices_that_make_its_figure_at_the_position_that_names_it) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query query{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"deg", {"3"}}}}, PatternPosition{.keys = {{"deg", {"4"}}}},
                    PatternPosition{.keys = {{"deg", {"5"}}, {"fb", {"4"}}}}, PatternPosition{.keys = {{"deg", {"1"}}, {"fermata", {"true"}}}}},
    };
    const auto found = search.runOne(chorale, query);
    REQUIRE(!found.empty());
    bool foundTheAlto = false;
    for (const Result& r : found) {
        std::vector<NoteSection> figures;
        for (const NoteSection& section : r.linkedSections) {
            if (section.feature == "fb") figures.push_back(section);
        }
        REQUIRE(!figures.empty());
        for (const NoteSection& section : figures) {
            CHECK(section.voice != 1u);
            CHECK_EQ(section.startLineNumber, section.endLineNumber);
            CHECK(section.startLineNumber > r.startLineNumber);
            CHECK(section.startLineNumber < r.endLineNumber);
            if (section.voice == 3 && section.startLineNumber == 110) foundTheAlto = true;
        }
    }
    CHECK(foundTheAlto);

    // An fb key that names no figure links nothing.
    query.pattern[2] = PatternPosition{.keys = {{"deg", {"5"}}, {"fb", {"*"}}}};
    for (const Result& r : search.runOne(chorale, query)) {
        for (const NoteSection& section : r.linkedSections) CHECK(section.feature != std::string("fb"));
    }
}

// In chor029 at quarter 48 (D d g a) only the alto is a fourth (an eleventh) above the bass.
TEST_CASE(a_set_of_voice_pairs_links_the_voices_of_the_pairs_whose_interval_it_names) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query query{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}, {"hint-1*", {"4"}}}}},
        .hintReduceCompound = true,
    };
    const auto found = search.runOne(chorale, query);
    REQUIRE(!found.empty());
    bool foundQuarter48 = false;
    for (const Result& r : found) {
        std::set<std::size_t> linked;
        for (const NoteSection& section : r.linkedSections) {
            if (section.feature != "hint-1*") continue;
            linked.insert(section.voice);
            CHECK_EQ(section.startLineNumber, r.startLineNumber);
            CHECK_EQ(section.endLineNumber, r.startLineNumber);
        }
        CHECK(linked.count(1) == 1u);
        CHECK(linked.count(4) == 0u);
        if (r.startPosition == "48") {
            foundQuarter48 = true;
            CHECK(linked == (std::set<std::size_t>{1, 3}));
        }
    }
    CHECK(foundQuarter48);

    // A negated set links nothing.
    query.pattern = {PatternPosition{.keys = {{"kern", {"*"}}, {"!hint-1*", {"4"}}}}};
    for (const Result& r : search.runOne(chorale, query)) {
        for (const NoteSection& section : r.linkedSections) CHECK(section.feature.find("hint-1*") == std::string::npos);
    }
}

// An fb key in a simultaneousWith entry driven by fb links the voices of its figures, but covers none of them: the
// alto searched keeps its own section where it forms the figure.
TEST_CASE(an_fb_key_of_a_simultaneous_entry_covers_no_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query query{
        .feature = "kern",
        .voices = "alto",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };
    SimultaneousGroup figures{
        .feature = "fb",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fb", {"4"}}}}},
    };
    query.simultaneousWith = {figures};
    const auto found = search.runOne(chorale, query);
    REQUIRE(!found.empty());
    for (const Result& r : found) {
        const bool ownSection = std::any_of(r.linkedSections.begin(), r.linkedSections.end(), [](const NoteSection& s) {
            return s.voice == 3 && s.feature == "kern";
        });
        CHECK(ownSection);
    }
}

// A hint-<pair> key links both voices of the pair at the position that names it: the alto's notes, the outer voices
// an octave apart on the first.
TEST_CASE(a_hint_pair_key_links_both_voices_of_the_pair_at_the_position_that_names_it) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());

    Query query{
        .feature = "kern",
        .voices = "alto",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}, {"hint-14", {"*"}}}}, PatternPosition{.keys = {{"kern", {"*"}}}}},
    };
    const auto found = search.runOne(chorale, query);
    REQUIRE(!found.empty());
    for (const Result& r : found) {
        std::set<std::size_t> pairVoices;
        for (const NoteSection& section : r.linkedSections) {
            if (section.feature != "hint-14") continue;
            pairVoices.insert(section.voice);
            CHECK_EQ(section.startLineNumber, r.startLineNumber);
            CHECK_EQ(section.endLineNumber, r.startLineNumber);
        }
        CHECK(pairVoices == (std::set<std::size_t>{1, 4}));
    }

    // A set of pairs that names no interval names no voices.
    query.pattern[0] = PatternPosition{.keys = {{"kern", {"*"}}, {"hint-*4", {"*"}}}};
    for (const Result& r : search.runOne(chorale, query)) {
        for (const NoteSection& section : r.linkedSections) CHECK_EQ(section.voice, std::size_t{3});
    }
}

TEST_CASE(run_stops_at_the_limit_partway_through_a_later_file) {
    // findChoraleFiles() sorts, so chor001 < chor005 < chor006 < chor008 < chor009 < chor029.
    // chor001 alone has 6 soprano fermatas, so a limit of 8 must exhaust chor001 and then take
    // 2 more from chor005 -- exercising the cross-file accumulate-then-truncate logic that's
    // unique to CorpusSearch::run, not something a single-file test (or AttributeMatcher) can show.
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
        .limit = 8,
    };
    auto results = search.run(q);

    REQUIRE(results.size() == 8u);
    for (std::size_t i = 0; i < 6; ++i) CHECK_EQ(results[i].choraleId, std::string("chor001"));
    for (std::size_t i = 6; i < 8; ++i) CHECK_EQ(results[i].choraleId, std::string("chor005"));
}

TEST_CASE(run_with_a_single_query_never_sets_query_id) {
    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    auto results = search.run(q); // the plain Query overload, not the vector<Query> one

    REQUIRE(!results.empty());
    for (const auto& r : results) CHECK(!r.queryId.has_value());
}

TEST_CASE(run_with_multiple_queries_tags_each_result_with_its_own_id_or_index) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);

    Query withId{
        .id = "sopranoFermatas",
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    Query withoutId{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    auto results = search.run(std::vector<Query>{withId, withoutId});

    std::size_t taggedWithId = 0;
    std::size_t taggedWithIndex = 0;
    for (const auto& r : results) {
        REQUIRE(r.queryId.has_value());
        if (*r.queryId == "sopranoFermatas") ++taggedWithId;
        else if (*r.queryId == "1") ++taggedWithIndex;
    }
    CHECK_EQ(taggedWithId, std::size_t{51});
    CHECK(taggedWithIndex > 0u);
    CHECK_EQ(taggedWithId + taggedWithIndex, results.size());
}

TEST_CASE(run_with_multiple_queries_respects_each_querys_own_limit_independently) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);

    Query capped3{
        .id = "capped3",
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
        .limit = 3,
    };

    Query capped5{
        .id = "capped5",
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
        .limit = 5,
    };

    auto results = search.run(std::vector<Query>{capped3, capped5});

    std::size_t count3 = std::count_if(results.begin(), results.end(),
                                        [](const Result& r) { return *r.queryId == "capped3"; });
    std::size_t count5 = std::count_if(results.begin(), results.end(),
                                        [](const Result& r) { return *r.queryId == "capped5"; });
    CHECK_EQ(count3, std::size_t{3});
    CHECK_EQ(count5, std::size_t{5});
    CHECK_EQ(results.size(), std::size_t{8});
}

TEST_CASE(run_throws_when_the_corpus_root_does_not_exist) {
    CorpusSearch search("/nonexistent/corpus/root");
    Query q{
        .feature = "kern",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };
    CHECK_THROWS(search.run(q));
}

TEST_CASE(simultaneous_with_default_alignment_keeps_matches_that_align_with_the_group) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    q.simultaneousWith = {group};

    auto results = search.runOne(chorale, q);
    CHECK_EQ(results.size(), std::size_t{6}); // same 6 as without the constraint
}

TEST_CASE(simultaneous_with_group_that_never_matches_filters_out_every_result) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "alto",
        .pattern = {PatternPosition{.keys = {{"kern", {"r"}}}}}, // no rests anywhere in this chorale
    };
    q.simultaneousWith = {group};

    auto results = search.runOne(chorale, q);
    CHECK_EQ(results.size(), std::size_t{0});
}

TEST_CASE(simultaneous_with_requires_every_group_to_have_a_match) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    SimultaneousGroup alwaysAligns{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    SimultaneousGroup neverMatches{
        .feature = "kern",
        .voices = "alto",
        .pattern = {PatternPosition{.keys = {{"kern", {"r"}}}}},
    };

    q.simultaneousWith = {alwaysAligns, neverMatches};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0}); // the second group has no match

    q.simultaneousWith = {alwaysAligns};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{6}); // only the aligning group remains
}

TEST_CASE(simultaneous_alignment_start_only_checks_the_matchs_start_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"g"}}}}, PatternPosition{.keys = {{"kern", {"a"}}}}},
        .simultaneousAlignment = "start", // default, set explicitly for clarity
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"G"}}}}},
    };
    q.simultaneousWith = {group};

    auto results = search.runOne(chorale, q);
    REQUIRE(results.size() == 1u);
    CHECK_EQ(results[0].startPosition, std::string("0"));
}

TEST_CASE(simultaneous_alignment_end_only_checks_the_matchs_end_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"g"}}}}, PatternPosition{.keys = {{"kern", {"a"}}}}},
        .simultaneousAlignment = "end",
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"F#"}}}}},
    };
    q.simultaneousWith = {group};

    auto results = search.runOne(chorale, q);
    REQUIRE(results.size() == 2u);
    CHECK_EQ(results[0].startPosition, std::string("0"));
    CHECK_EQ(results[1].startPosition, std::string("8"));
}

TEST_CASE(simultaneous_alignment_start_end_requires_both_positions_at_once) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"g"}}}}, PatternPosition{.keys = {{"kern", {"a"}}}}},
        .simultaneousAlignment = "start-end",
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"G"}}}}},
    };
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0});

    group.pattern = {PatternPosition{.keys = {{"kern", {"F#"}}}}};
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0});

    group.pattern = {PatternPosition{.keys = {{"kern", {"G"}}}}, PatternPosition{.keys = {{"kern", {"F#"}}}}};
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{1});
}

TEST_CASE(simultaneous_alignment_start_end_matches_when_both_patterns_are_single_position) {
    // Every fermata in this chorale is single-position, so its start and end position are
    // identical -- "start-end" behaves exactly like the "start" default here.
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
        .simultaneousAlignment = "start-end",
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    q.simultaneousWith = {group};

    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{6});
}

TEST_CASE(simultaneous_with_group_can_override_the_querys_simultaneous_alignment) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"g"}}}}, PatternPosition{.keys = {{"kern", {"a"}}}}},
        .simultaneousAlignment = "end", // would find nothing against bass "G" (see test above)
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"G"}}}}},
        .simultaneousAlignment = "start", // override back to "start" for this group only
    };
    q.simultaneousWith = {group};

    auto results = search.runOne(chorale, q);
    REQUIRE(results.size() == 1u);
    CHECK_EQ(results[0].startPosition, std::string("0"));
}

TEST_CASE(simultaneous_with_group_can_override_kern_ignore_octave) {
    // The bass never has a literal lowercase "g" (specific octave) in this chorale, only
    // uppercase "G" -- so the group's pattern only matches once kernIgnoreOctave folds them
    // together, whether that comes from the group's own override or an inherited query value.
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"g"}}}}, PatternPosition{.keys = {{"kern", {"a"}}}}},
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"g"}}}}},
    };
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0}); // neither overridden nor inherited

    q.simultaneousWith[0].kernIgnoreOctave = true; // group-level override
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{1});

    q.simultaneousWith[0].kernIgnoreOctave.reset();
    q.kernIgnoreOctave = true; // query-level, inherited by the group
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{1});
}

TEST_CASE(simultaneous_with_group_can_override_hint_reduce_compound) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "hint-14",
        .voices = "1",
        .pattern = {PatternPosition{.keys = {{"hint-14", {"*"}}}}},
    };

    SimultaneousGroup group{
        .feature = "hint-14",
        .voices = "1",
        .pattern = {PatternPosition{.keys = {{"hint-14", {"M3"}}}}},
    };
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0}); // neither overridden nor inherited

    q.simultaneousWith[0].hintReduceCompound = true; // group-level override
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{17});

    q.simultaneousWith[0].hintReduceCompound.reset();
    q.hintReduceCompound = true; // query-level, inherited by the group
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{17});
}

TEST_CASE(simultaneous_with_group_can_override_duration_allow_split_notes) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "3",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "3",
        .pattern = {PatternPosition{.keys = {{"kern", {"d"}}, {"duration", {"2"}}}}},
    };
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{3}); // neither overridden nor inherited

    q.simultaneousWith[0].durationAllowSplitNotes = true; // group-level override
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{4});

    q.simultaneousWith[0].durationAllowSplitNotes.reset();
    q.durationAllowSplitNotes = true; // query-level, inherited by the group
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{4});
}

TEST_CASE(simultaneous_with_group_can_override_duration_allow_merged_notes) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "4",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "4",
        // The soprano's two cadences written as a half note a plus the fermata g, asked for as
        // three quarters.
        .pattern = {PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                    PatternPosition{.keys = {{"duration", {"4"}}}},
                    PatternPosition{.keys = {{"kern", {"g"}}, {"duration", {"4"}}, {"fermata", {"true"}}}}},
    };
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0}); // neither overridden nor inherited

    q.simultaneousWith[0].durationAllowMergedNotes = true; // group-level override
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{2});

    q.simultaneousWith[0].durationAllowMergedNotes.reset();
    q.durationAllowMergedNotes = true; // query-level, inherited by the group
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{2});
}

TEST_CASE(simultaneous_with_group_can_override_metweight_skip_unclassified) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor005"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "4",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };

    SimultaneousGroup group{
        .feature = "kern",
        .voices = "4",
        // The soprano's cadence in measure 4 with its offbeat neighbour note folded away, so the
        // two a's it decorates are adjacent -- see test_fixture_results.cpp.
        .pattern = {PatternPosition{.keys = {{"mint", {"*"}}, {"duration", {"4"}}}},
                    PatternPosition{.keys = {{"mint", {"P1"}}, {"duration", {"4"}}}},
                    PatternPosition{.keys = {{"mint", {"-M2"}}, {"duration", {"*"}}, {"fermata", {"true"}}}}},
    };
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0}); // neither overridden nor inherited

    q.simultaneousWith[0].metweightSkipUnclassified = true; // group-level override
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{1});

    q.simultaneousWith[0].metweightSkipUnclassified.reset();
    q.metweightSkipUnclassified = true; // query-level, inherited by the group
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{1});
}

TEST_CASE(simultaneous_with_group_can_override_mint_allow_interval_complementation) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "mint",
        .voices = "1",
        .pattern = {PatternPosition{.keys = {{"mint", {"+4"}}}}},
    };

    SimultaneousGroup group{
        .feature = "mint",
        .voices = "1",
        .pattern = {PatternPosition{.keys = {{"mint", {"-5"}}}}}, // never true where the primary "+4" is
    };
    q.simultaneousWith = {group};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0}); // neither overridden nor inherited
    
    q.simultaneousWith[0].mintAllowIntervalComplementation = {"5"}; // group-level override
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{2});

    q.simultaneousWith[0].mintAllowIntervalComplementation.reset();
    q.mintAllowIntervalComplementation = {"5"}; // query-level, inherited by the group
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{2});

    q.mintAllowIntervalComplementation = {};
    CHECK_EQ(search.runOne(chorale, q).size(), std::size_t{0});
}

TEST_CASE(for_each_match_visits_the_same_matches_run_collects_with_their_chorale) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);
    Query q{
        .id = "fermatas",
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    std::size_t visited = 0;
    bool choraleMatchesResult = true;
    bool queryIdSet = true;
    search.forEachMatch({q}, [&](const HumdrumChorale& chorale, const Result& result) {
        ++visited;
        if (chorale.id() != result.choraleId) choraleMatchesResult = false;
        if (result.queryId != std::string("fermatas")) queryIdSet = false;
    });

    CHECK_EQ(visited, search.run(std::vector<Query>{q}).size());
    CHECK(visited > 0u);
    CHECK(choraleMatchesResult);
    CHECK(queryIdSet);
}

TEST_CASE(a_result_has_the_onset_of_every_position_of_the_pattern) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "deg",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"deg", {"*"}}}}, PatternPosition{.keys = {{"deg", {"*"}}, {"fermata", {"true"}}}}},
    };

    const std::vector<Result> results = search.run(q);
    REQUIRE(!results.empty());
    for (const Result& result : results) {
        REQUIRE(result.positionOnsets.size() == 2u);
        CHECK_EQ(result.positionOnsets[0].line, result.startLineNumber);
        CHECK(result.positionOnsets[0].line < result.positionOnsets[1].line);
        CHECK_EQ(result.positionOnsets[1].line, result.endLineNumber);
        CHECK(result.positionOnsets[1].duration > 0);
    }
}

TEST_CASE(for_each_match_visits_one_file_at_a_time_and_in_file_order) {
    // The files are searched side by side, but `visit` is called for one match at a time, files in
    // order, with the chorale the match was found in.
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    std::atomic<int> visiting{0};
    bool neverTwoAtOnce = true;
    bool choraleMatchesResult = true;
    std::vector<std::string> choraleIds;
    search.forEachMatch({q}, [&](const HumdrumChorale& chorale, const Result& result) {
        if (++visiting != 1) neverTwoAtOnce = false;
        if (chorale.id() != result.choraleId) choraleMatchesResult = false;
        choraleIds.push_back(result.choraleId);
        --visiting;
    });

    CHECK(neverTwoAtOnce);
    CHECK(choraleMatchesResult);
    CHECK_EQ(choraleIds.size(), std::size_t{51});
    CHECK(std::is_sorted(choraleIds.begin(), choraleIds.end()));
}

TEST_CASE(run_throws_for_a_file_that_cannot_be_parsed) {
    auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    auto corpus = std::filesystem::temp_directory_path() / "chorale-search-unparsable-corpus";
    std::filesystem::remove_all(corpus);
    std::filesystem::create_directories(corpus);
    for (const auto& entry : std::filesystem::directory_iterator(fixturesDir)) {
        if (entry.path().extension() == ".krn") std::filesystem::copy_file(entry.path(), corpus / entry.path().filename());
    }
    std::ofstream(corpus / "chor0050.krn") << "this is not humdrum\n";

    CorpusSearch search(corpus);
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    bool threw = false;
    try {
        minitest::SilenceStderr silence; // humlib writes what it cannot parse to stderr
        search.run(q);
    } catch (const std::exception&) {
        threw = true;
    }
    std::filesystem::remove_all(corpus);
    CHECK(threw);
}

TEST_CASE(chorale_filter_without_filters_searches_every_chorale) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    std::vector<std::string> found; // the chorales with a match, in the order of the results

    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found.size(), std::size_t{8});
    CHECK_EQ(search.run(q).size(), std::size_t{51});
}

TEST_CASE(chorale_filter_ids_and_excluded_ids_pick_the_chorales_searched) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    std::vector<std::string> found; // the chorales with a match, in the order of the results

    q.choraleFilter.ids = {ChoraleIdRange{.text = "29", .first = 29, .last = 29}, ChoraleIdRange{.text = "chor039", .first = 39, .last = 39}};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor029", "chor039"}));

    q.choraleFilter = {};
    q.choraleFilter.ids = {ChoraleIdRange{.text = "5-9", .first = 5, .last = 9}};
    q.choraleFilter.excludeIds = {ChoraleIdRange{.text = "006", .first = 6, .last = 6}};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor005", "chor008", "chor009"}));

    q.choraleFilter = {};
    q.choraleFilter.excludeIds = {ChoraleIdRange{.text = "1-100", .first = 1, .last = 100}};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor103"}));

    q.choraleFilter = {};
    q.choraleFilter.ids = {ChoraleIdRange{.text = "2", .first = 2, .last = 2}};
    CHECK(search.run(q).empty());
}

TEST_CASE(chorale_filter_title_finds_a_chorale_by_a_word_of_either_title_without_regard_to_case) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    std::vector<std::string> found; // the chorales with a match, in the order of the results

    // chor103 is "Nun ruhen alle W&auml;lder" in the file
    q.choraleFilter.title = {"W\xC3\x84LDER"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor103"}));

    q.choraleFilter.title = {"depths of my"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor001"}));

    q.choraleFilter.title = {"babylon", "S\xC3\xBCnder"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor005", "chor039"}));
}

TEST_CASE(chorale_filter_meter_and_counts_pick_the_chorales_searched) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    std::vector<std::string> found; // the chorales with a match, in the order of the results

    q.choraleFilter.meter = {"3/4", "2/2"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor001"}));

    q.choraleFilter = {};
    q.choraleFilter.measureCount = CountRange{.min = 17};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor001", "chor005", "chor008"}));

    q.choraleFilter.measureCount = CountRange{.max = 8};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor006"}));

    q.choraleFilter.measureCount = CountRange{.min = 13, .max = 13};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor029"}));

    q.choraleFilter = {};
    q.choraleFilter.phraseCount = CountRange{.min = 8};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor005", "chor008"}));

    q.choraleFilter.phraseCount = CountRange{.min = 4, .max = 4};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor006"}));
}

TEST_CASE(chorale_filter_key_and_mode_are_those_a_chorale_starts_in) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    std::vector<std::string> found; // the chorales with a match, in the order of the results

    // chor001 modulates to e minor, but starts in G major
    q.choraleFilter.startKey = {"G"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor001", "chor005", "chor009", "chor029"}));

    q.choraleFilter = {};
    q.choraleFilter.startMode = {"minor"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor008", "chor039"}));

    // chor008 starts in f minor, its cantus firmus is dorian
    q.choraleFilter = {};
    q.choraleFilter.cantusFirmusMode = {"dorian"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor008"}));

    q.choraleFilter = {};
    q.choraleFilter.startMode = {"dorian", "minor"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor008", "chor039"}));

    q.choraleFilter.startMode = {"phrygian"};
    CHECK(search.run(q).empty());

    q.choraleFilter = {};
    q.choraleFilter.startMode = {"major"};
    q.choraleFilter.phraseCount = CountRange{.min = 6, .max = 6};
    q.choraleFilter.meter = {"4/4"};
    q.choraleFilter.startKey = {"G", "B-"};
    found.clear();
    for (const Result& result : search.run(q)) {
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(found, (std::vector<std::string>{"chor009", "chor029", "chor103"}));
}

TEST_CASE(chorale_filter_leaves_the_matches_of_the_chorales_it_lets_in_as_they_are) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    std::vector<Result> expected;
    for (const Result& result : search.run(q)) {
        if (result.choraleId == "chor008" || result.choraleId == "chor029") expected.push_back(result);
    }

    q.choraleFilter.ids = {ChoraleIdRange{.text = "8", .first = 8, .last = 8}, ChoraleIdRange{.text = "29", .first = 29, .last = 29}};
    std::vector<Result> filtered = search.run(q);
    REQUIRE(filtered.size() == expected.size());
    for (std::size_t i = 0; i < filtered.size(); ++i) {
        CHECK_EQ(filtered[i].choraleId, expected[i].choraleId);
        CHECK_EQ(filtered[i].startLineNumber, expected[i].startLineNumber);
        CHECK_EQ(filtered[i].endPosition, expected[i].endPosition);
    }
}

TEST_CASE(chorale_filter_applies_before_the_limit_counts) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    q.choraleFilter.ids = {ChoraleIdRange{.text = "29-39", .first = 29, .last = 39}};
    q.limit = 8;

    std::vector<Result> results = search.run(q);
    CHECK_EQ(results.size(), std::size_t{8});
    // chor029 has six matches and chor039 the two after them: the limit is not used up by chorales left out
    CHECK_EQ(results.front().choraleId, std::string("chor029"));
    CHECK_EQ(results.back().choraleId, std::string("chor039"));
}

TEST_CASE(every_query_of_a_combined_run_has_a_chorale_filter_of_its_own) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query minor{
        .id = "minor",
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    Query dorian = minor;
    dorian.id = "dorian";
    Query one = minor;
    one.id = "one";
    minor.choraleFilter.startMode = {"minor"};
    dorian.choraleFilter.cantusFirmusMode = {"dorian"};
    one.choraleFilter.ids = {ChoraleIdRange{.text = "103", .first = 103, .last = 103}};

    std::map<std::string, std::vector<std::string>> chorales; // by the id of the query
    for (const Result& result : search.run(std::vector<Query>{minor, dorian, one})) {
        std::vector<std::string>& found = chorales[*result.queryId];
        if (found.empty() || found.back() != result.choraleId) found.push_back(result.choraleId);
    }
    CHECK_EQ(chorales["minor"], (std::vector<std::string>{"chor008", "chor039"}));
    CHECK_EQ(chorales["dorian"], (std::vector<std::string>{"chor008"}));
    CHECK_EQ(chorales["one"], (std::vector<std::string>{"chor103"}));
}

TEST_CASE(chorale_filter_ids_leave_the_other_files_unopened_and_out_of_the_progress) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    std::vector<choralesearch::SearchProgress> reports;
    search.setProgressCallback([&](const choralesearch::SearchProgress& progress) { reports.push_back(progress); });
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };
    q.choraleFilter.ids = {ChoraleIdRange{.text = "1", .first = 1, .last = 1}, ChoraleIdRange{.text = "5", .first = 5, .last = 5}};
    search.run(q);
    REQUIRE(reports.size() == 2u);
    CHECK_EQ(reports[0].choralesTotal, std::size_t{2});
    CHECK_EQ(reports[0].choraleId, std::string("chor001"));
    CHECK_EQ(reports[1].choraleId, std::string("chor005"));

    // The files are only skipped when no query wants them.
    reports.clear();
    Query one = q;
    one.choraleFilter = {};
    one.choraleFilter.ids = {ChoraleIdRange{.text = "1", .first = 1, .last = 1}};
    Query other = q;
    other.choraleFilter = {};
    other.choraleFilter.startMode = {"minor"};
    search.run(std::vector<Query>{one, other});
    CHECK_EQ(reports.size(), std::size_t{8});
}

TEST_CASE(chorale_filter_applies_to_for_each_match_and_to_run_one) {
    CorpusSearch search(std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"fermata", {"true"}}}}},
    };

    Query minor = q;
    minor.choraleFilter.startMode = {"minor"};
    std::vector<std::string> visited;
    search.forEachMatch({minor}, [&](const HumdrumChorale&, const Result& result) {
        if (visited.empty() || visited.back() != result.choraleId) visited.push_back(result.choraleId);
    });
    CHECK_EQ(visited, (std::vector<std::string>{"chor008", "chor039"}));

    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK(!search.runOne(chorale, q).empty());

    q.choraleFilter.ids = {ChoraleIdRange{.text = "29", .first = 29, .last = 29}};
    q.choraleFilter.startMode = {"major"};
    CHECK(!search.runOne(chorale, q).empty());

    q.choraleFilter.ids = {ChoraleIdRange{.text = "30", .first = 30, .last = 30}};
    CHECK(search.runOne(chorale, q).empty());

    q.choraleFilter = {};
    q.choraleFilter.startMode = {"minor"};
    CHECK(search.runOne(chorale, q).empty());
}

TEST_MAIN()

// A query that reads the lyrics, against chor001 (two verses, the second only under the repeat).
TEST_CASE(a_query_that_reads_the_lyrics_is_run_once_and_its_results_say_the_verses) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"word", {"*"}}}}},
    };
    const auto results = search.run(q);
    // Every soprano note has text in verse 1, the 16 up to the repeat in verse 2 as well.
    REQUIRE(results.size() == 46u);
    for (std::size_t i = 0; i < results.size(); ++i) {
        CHECK_EQ(results[i].verses, i < 16 ? (std::vector<std::size_t>{1, 2}) : (std::vector<std::size_t>{1}));
        CHECK_EQ(results[i].choraleId, std::string("chor001"));
        if (i > 0) CHECK(results[i - 1].startLineNumber < results[i].startLineNumber);
    }
    q.limit = 5;
    CHECK_EQ(search.run(q).size(), std::size_t{5});
    // Driven by word, a word in both verses is one result.
    q.limit = std::nullopt;
    q.feature = "word";
    const auto words = search.run(q);
    REQUIRE(words.size() == 31u);
    CHECK_EQ(words[0].verses, (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(words[2].startLineNumber, std::size_t{27});
    CHECK_EQ(words[2].endLineNumber, std::size_t{30});
    CHECK_EQ(words[2].verses, (std::vector<std::size_t>{1}));
    CHECK_EQ(words[3].startLineNumber, std::size_t{27});
    CHECK_EQ(words[3].endLineNumber, std::size_t{38});
    CHECK_EQ(words[3].verses, (std::vector<std::size_t>{2}));
}

TEST_CASE(a_query_that_reads_no_lyrics_has_results_without_verses) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };
    const auto results = search.run(q);
    CHECK_EQ(results.size(), std::size_t{46});
    for (const Result& r : results) CHECK(r.verses.empty());
}

TEST_CASE(a_group_that_reads_the_lyrics_lines_up_with_the_notes_of_the_words) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}},
    };
    SimultaneousGroup group{
        .feature = "word",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"word", {"Grunde", "Morgenstunde"}}}}},
    };
    q.simultaneousWith = {group};
    const auto results = search.run(q);
    // The bass notes where "Grun-" (verse 1) and "Mor-" (verse 2) start.
    REQUIRE(results.size() == 2u);
    CHECK_EQ(results[0].startLineNumber, std::size_t{27});
    CHECK_EQ(results[1].startLineNumber, std::size_t{32});
}

TEST_CASE(a_group_that_reads_the_lyrics_holds_in_a_verse_the_match_holds_in) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    CorpusSearch search(chorale.path());
    // Line 27 sings "Her-" in verse 1 and "Mor-" in verse 2.
    Query q{
        .feature = "kern",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"kern", {"*"}}, {"syl", {"her"}}}}},
    };
    SimultaneousGroup group{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"syl", {"mor"}}}}},
    };
    q.simultaneousWith = {group};
    CHECK(search.run(q).empty());
    group.pattern = {PatternPosition{.keys = {{"syl", {"her"}}}}};
    q.simultaneousWith = {group};
    q.limit = 1;
    const auto results = search.run(q);
    REQUIRE(results.size() == 1u);
    CHECK_EQ(results[0].startLineNumber, std::size_t{27});
    CHECK_EQ(results[0].verses, (std::vector<std::size_t>{1}));
    // A group alone narrows the verses too.
    q.pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}};
    const auto narrowed = search.run(q);
    REQUIRE(narrowed.size() == 1u);
    CHECK_EQ(narrowed[0].startLineNumber, std::size_t{27});
    CHECK_EQ(narrowed[0].verses, (std::vector<std::size_t>{1}));
}

TEST_CASE(a_chorale_without_lyrics_has_no_matches_for_a_query_that_reads_them) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    CorpusSearch search(chorale.path());
    Query q{
        .feature = "word",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"word", {"*"}}}}},
    };
    CHECK(search.runOne(chorale, q).empty());
    q.feature = "kern";
    CHECK(search.runOne(chorale, q).empty());
    q.pattern = {PatternPosition{.keys = {{"!word", {"*"}}}}};
    CHECK(search.runOne(chorale, q).empty());
    q.pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}};
    CHECK(!search.runOne(chorale, q).empty());
}

// Phrases of the soprano that begin and end in one key and reach another key in between.
TEST_CASE(a_query_with_repeats_finds_the_phrases_that_touch_another_key) {
    const auto fixturesDir = std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path();
    CorpusSearch search(fixturesDir);
    PatternPosition gapInThePhrase{.keys = {{"!phrase", {"end"}}}};
    gapInThePhrase.repeat = choralesearch::PatternRepeat{.min = 0};
    PatternPosition inAnotherKey{.keys = {{"!key", {"$start"}}, {"!phrase", {"end"}}}};
    inAnotherKey.repeat = choralesearch::PatternRepeat{.min = 1};
    Query query;
    query.feature = "kern";
    query.voices = "soprano";
    query.pattern = {PatternPosition{.keys = {{"as", {"$start"}}, {"phrase", {"start"}}}}, gapInThePhrase, inAnotherKey, gapInThePhrase,
                     PatternPosition{.keys = {{"phrase", {"end"}}, {"key", {"$start"}}}}};
    const auto results = search.run(query);
    REQUIRE(!results.empty());
    for (const Result& r : results) {
        HumdrumChorale chorale((fixturesDir / (r.choraleId + ".krn")).string());
        const std::string key = chorale.keyContextAtLine(static_cast<int>(r.startLineNumber))->key;
        CHECK_EQ(chorale.keyContextAtLine(static_cast<int>(r.endLineNumber))->key, key);
        CHECK(chorale.tokenAtLine("kern", 4, static_cast<int>(r.endLineNumber))->hasFermata());
        bool otherKey = false;
        for (std::size_t line = r.startLineNumber; line < r.endLineNumber; ++line) {
            hum::HTp note = chorale.tokenAtLine("kern", 4, static_cast<int>(line));
            if (!note || !note->isData() || note->isNull()) continue;
            CHECK(!note->hasFermata());
            otherKey = otherKey || chorale.keyContextAtLine(static_cast<int>(line))->key != key;
        }
        CHECK(otherKey);
    }
}

TEST_CASE(a_position_that_repeats_links_the_voices_of_its_keys_over_its_run) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    PatternPosition twice{.keys = {{"hint-4", {"*"}}}};
    twice.repeat = choralesearch::PatternRepeat{.min = 2, .max = 2};
    Query query;
    query.feature = "kern";
    query.voices = "alto";
    query.pattern = {PatternPosition{.keys = {{"kern", {"*"}}}}, twice, PatternPosition{.keys = {{"kern", {"*"}}}}};
    const auto found = search.runOne(chorale, query);
    REQUIRE(!found.empty());
    for (const Result& r : found) {
        const auto& run = r.positionOnsets[1];
        std::vector<NoteSection> soprano;
        for (const NoteSection& section : r.linkedSections) {
            if (section.voice == 4) soprano.push_back(section);
        }
        // The soprano at both onsets of the run, each a note of its own.
        REQUIRE(soprano.size() == 2u);
        CHECK_EQ(soprano[0].startLineNumber, run.line);
        CHECK_EQ(soprano[0].endLineNumber, run.line);
        CHECK_EQ(soprano[1].startLineNumber, run.endLine);
        CHECK(run.line < run.endLine);
    }
}

TEST_CASE(a_query_over_voice_pairs_keeps_the_repeats_of_its_pattern) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CorpusSearch search(chorale.path());
    const PatternPosition ofThePair{.keys = {{"hint-@pair", {"*"}}}};
    PatternPosition twoOnsets;
    twoOnsets.repeat = choralesearch::PatternRepeat{.min = 2, .max = 2};
    PatternPosition twoOfThePair;
    twoOfThePair.repeat = choralesearch::PatternRepeat{.min = 1, .max = 1};
    twoOfThePair.subPattern = {ofThePair, ofThePair};
    Query query;
    query.feature = "hint-**";
    query.pattern = {ofThePair, twoOnsets, ofThePair};
    const auto repeated = search.runOne(chorale, query);
    query.pattern = {ofThePair, twoOfThePair, ofThePair};
    const auto repeatedSubPattern = search.runOne(chorale, query);
    query.pattern = {ofThePair, PatternPosition{}, PatternPosition{}, ofThePair};
    const auto written = search.runOne(chorale, query);
    REQUIRE(!written.empty());
    CHECK_EQ(repeated.size(), written.size());
    CHECK_EQ(repeatedSubPattern.size(), written.size());
    CHECK_EQ(repeated[0].endLineNumber, written[0].endLineNumber);
}

// A group with a gap ends with the match it is beside, not where the gap would have stopped on its own.
TEST_CASE(a_group_that_repeats_a_position_is_searched_to_the_end_of_the_match) {
    // Four voices in unison: c d c d c.
    std::istringstream score("**kern\t**kern\t**kern\t**kern\n4c\t4c\t4c\t4c\n4d\t4d\t4d\t4d\n4c\t4c\t4c\t4c\n4d\t4d\t4d\t4d\n"
                             "4c\t4c\t4c\t4c\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(score, "chor000");
    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    PatternPosition gap;
    gap.repeat = choralesearch::PatternRepeat{.min = 0};
    for (const char* alignment : {"start-end", "end", "start"}) {
        Query query;
        query.feature = "kern";
        query.voices = "soprano";
        query.pattern = {PatternPosition{.keys = {{"kern", {"c"}}}},
                         PatternPosition{.keys = {{"kern", {"d"}}}},
                         PatternPosition{.keys = {{"kern", {"c"}}}},
                         PatternPosition{.keys = {{"kern", {"d"}}}}, PatternPosition{.keys = {{"kern", {"c"}}}}};
        SimultaneousGroup bass;
        bass.feature = "kern";
        bass.voices = "bass";
        bass.pattern = {PatternPosition{.keys = {{"kern", {"c"}}}}, gap, PatternPosition{.keys = {{"kern", {"c"}}}}};
        bass.simultaneousAlignment = alignment;
        query.simultaneousWith = {bass};
        const auto found = search.runOne(chorale, query);
        REQUIRE(found.size() == 1u);
        std::vector<NoteSection> bassSections;
        for (const NoteSection& section : found[0].linkedSections) {
            if (section.voice == 1) bassSections.push_back(section);
        }
        REQUIRE(!bassSections.empty());
        // Only where it begins with the match does the gap stop at the next c.
        CHECK_EQ(bassSections.back().endPosition, std::string(alignment) == "start" ? std::string("2") : found[0].endPosition);
    }
}

// A gap of the query does not stop at the first place the pattern goes on if no group lines up there.
TEST_CASE(a_query_that_repeats_a_position_goes_on_to_where_its_groups_line_up) {
    // Four voices in unison: c e c d c.
    std::istringstream score("**kern\t**kern\t**kern\t**kern\n4c\t4c\t4c\t4c\n4e\t4e\t4e\t4e\n4c\t4c\t4c\t4c\n4d\t4d\t4d\t4d\n"
                             "4c\t4c\t4c\t4c\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(score, "chor000");
    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    PatternPosition gap;
    gap.repeat = choralesearch::PatternRepeat{.min = 0};
    Query query;
    query.feature = "kern";
    query.voices = "soprano";
    query.pattern = {PatternPosition{.keys = {{"kern", {"c"}}}}, gap, PatternPosition{.keys = {{"kern", {"c"}}}}};
    SimultaneousGroup bass;
    bass.feature = "kern";
    bass.voices = "bass";
    bass.pattern = {PatternPosition{.keys = {{"kern", {"d"}}}}, PatternPosition{.keys = {{"kern", {"c"}}}}};
    bass.simultaneousAlignment = "end";
    query.simultaneousWith = {bass};
    const auto found = search.runOne(chorale, query);
    REQUIRE(found.size() == 2u);
    // From the first c past the c after the e, under which the bass does not come from d.
    CHECK_EQ(found[0].endPosition, std::string("4"));
    CHECK_EQ(found[1].endPosition, found[0].endPosition);
}

// A match no group lines up with is none, so the match that begins inside it is found.
TEST_CASE(skipped_overlapping_matches_are_those_inside_a_match_the_groups_line_up_with) {
    // Four voices in unison: c d e f g a.
    std::istringstream score("**kern\t**kern\t**kern\t**kern\n4c\t4c\t4c\t4c\n4d\t4d\t4d\t4d\n4e\t4e\t4e\t4e\n4f\t4f\t4f\t4f\n"
                             "4g\t4g\t4g\t4g\n4a\t4a\t4a\t4a\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(score, "chor000");
    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    Query query;
    query.feature = "kern";
    query.voices = "soprano";
    query.skipOverlappingMatches = true;
    query.pattern = {PatternPosition{.keys = {{"kern", {"*"}}}},
                     PatternPosition{.keys = {{"kern", {"*"}}}},
                     PatternPosition{.keys = {{"kern", {"*"}}}}};
    SimultaneousGroup bass;
    bass.feature = "kern";
    bass.voices = "bass";
    bass.pattern = {PatternPosition{.keys = {{"kern", {"d", "e"}}}}};
    query.simultaneousWith = {bass};
    const auto found = search.runOne(chorale, query);
    REQUIRE(found.size() == 1u);
    CHECK_EQ(found[0].startPosition, std::string("1"));
}

// What a repeat that may be empty took is a gap of the match, and of the section of a group.
TEST_CASE(a_match_and_the_sections_of_its_groups_report_their_gaps) {
    // Four voices in unison: c d e f g.
    std::istringstream score("**kern\t**kern\t**kern\t**kern\n4c\t4c\t4c\t4c\n4d\t4d\t4d\t4d\n4e\t4e\t4e\t4e\n4f\t4f\t4f\t4f\n"
                             "4g\t4g\t4g\t4g\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(score, "chor000");
    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    const auto note = [](const char* pitch) { return PatternPosition{.keys = {{"kern", {pitch}}}}; };
    PatternPosition gap;
    gap.repeat = choralesearch::PatternRepeat{.min = 0};
    PatternPosition run;
    run.repeat = choralesearch::PatternRepeat{.min = 1};
    Query query;
    query.feature = "kern";
    query.voices = "soprano";
    // The first gap takes d and e, the second nothing.
    query.pattern = {note("c"), gap, note("f"), gap, note("g")};
    SimultaneousGroup bass;
    bass.feature = "kern";
    bass.voices = "bass";
    bass.pattern = {note("c"), gap, note("g")};
    bass.simultaneousAlignment = "start-end";
    query.simultaneousWith = {bass};
    auto found = search.runOne(chorale, query);
    REQUIRE(found.size() == 1u);
    // Gaps have lines only: those of the notes the query took, as all voices sing the same.
    const auto& took = found[0].positionOnsets;
    const std::vector<choralesearch::LineRange> matchGaps{{took[1].line, took[1].endLine}};
    // The bass gap takes the f too.
    const std::vector<choralesearch::LineRange> groupGaps{{took[1].line, took[2].line}};
    CHECK(found[0].gaps == matchGaps);
    for (const NoteSection& section : found[0].linkedSections) {
        if (section.voice == 1) CHECK(section.gaps == groupGaps);
        if (section.voice == 4) CHECK(section.gaps == matchGaps);
    }

    // A run the pattern asks for is no gap.
    query.pattern = {note("c"), run, note("g")};
    found = search.runOne(chorale, query);
    REQUIRE(found.size() == 1u);
    CHECK(found[0].gaps.empty());
    // A gap in a subPattern is one too.
    PatternPosition toF;
    toF.repeat = choralesearch::PatternRepeat{.min = 1, .max = 1};
    toF.subPattern = {gap, note("f")};
    query.pattern = {note("c"), toF, note("g")};
    found = search.runOne(chorale, query);
    REQUIRE(found.size() == 1u);
    CHECK(found[0].gaps == matchGaps);
}

TEST_CASE(each_position_of_a_sub_pattern_links_the_voices_of_its_own_keys) {
    std::istringstream score("**kern\t**kern\t**kern\t**kern\n4c\t4c\t4c\t4c\n4d\t4d\t4d\t4d\n4e\t4e\t4e\t4e\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(score, "chor000");
    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    PatternPosition twoPairs;
    twoPairs.repeat = choralesearch::PatternRepeat{.min = 1, .max = 1};
    twoPairs.subPattern = {PatternPosition{.keys = {{"hint-12", {"*"}}}}, PatternPosition{.keys = {{"hint-13", {"*"}}}}};
    Query query;
    query.feature = "kern";
    query.voices = "soprano";
    query.pattern = {PatternPosition{.keys = {{"kern", {"c"}}}}, twoPairs};
    const auto found = search.runOne(chorale, query);
    REQUIRE(found.size() == 1u);
    // hint-12 on the d, hint-13 on the e.
    for (const NoteSection& section : found[0].linkedSections) {
        if (section.feature == "hint-12") CHECK_EQ(section.startPosition, std::string("1"));
        if (section.feature == "hint-13") CHECK_EQ(section.startPosition, std::string("2"));
    }
}
