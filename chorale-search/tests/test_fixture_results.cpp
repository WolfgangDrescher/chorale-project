#include "test_framework.hpp"

#include <filesystem>
#include <iostream>

#include "CorpusSearch.hpp"
#include "HumdrumChorale.hpp"
#include "JsonIO.hpp"
#include "Query.hpp"

using choralesearch::CorpusSearch;
using choralesearch::PatternPosition;
using choralesearch::Query;
using choralesearch::SimultaneousGroup;

// A growing catalog of exact, hand-verified search results against the real
// chorales in tests/fixtures/. Unlike test_attributematcher.cpp (which checks
// the matching *mechanism* in the abstract) and test_corpussearch.cpp (which
// checks CorpusSearch's own plumbing), this file pins down concrete musical
// results: for pattern X, chorale Y's voice Z has a match starting/ending at
// exactly these beat positions.

TEST_CASE(deg_3_2_1) {
    Query q{
        .feature = "deg",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}}},
            PatternPosition{.keys = {{"deg", {"2"}}}},
            PatternPosition{.keys = {{"deg", {"1"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 8u);

    CHECK_RESULT(results[0], "chor029", 1, "25", "26");
    CHECK_RESULT(results[1], "chor029", 1, "36+1/2", "38");
    CHECK_RESULT(results[2], "chor029", 2, "0", "2");
    CHECK_RESULT(results[3], "chor029", 2, "8", "10");
    CHECK_RESULT(results[4], "chor029", 4, "5", "7");
    CHECK_RESULT(results[5], "chor029", 4, "12", "14");
    CHECK_RESULT(results[6], "chor029", 4, "35", "36");
    CHECK_RESULT(results[7], "chor029", 4, "47", "50");
}

TEST_CASE(deg_3_2_1_or_3_2_3_in_soprano) {
    Query q{
        .feature = "deg",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}}},
            PatternPosition{.keys = {{"deg", {"2"}}}},
            PatternPosition{.keys = {{"deg", {"1", "3"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 7u);

    CHECK_RESULT(results[0], "chor029", 4, "5", "7");
    CHECK_RESULT(results[1], "chor029", 4, "12", "14");
    CHECK_RESULT(results[2], "chor029", 4, "20", "22");
    CHECK_RESULT(results[3], "chor029", 4, "29", "32");
    CHECK_RESULT(results[4], "chor029", 4, "35", "36");
    CHECK_RESULT(results[5], "chor029", 4, "45", "47");
    CHECK_RESULT(results[6], "chor029", 4, "47", "50");
}

TEST_CASE(deg_3_2_1_or_3_2_3_in_soprano_fermata) {
    Query q{
        .feature = "deg",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}}},
            PatternPosition{.keys = {{"deg", {"2"}}}},
            PatternPosition{.keys = {{"deg", {"1", "3"}}, {"fermata", {"true"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 4u);

    CHECK_RESULT(results[0], "chor029", 4, "5", "7");
    CHECK_RESULT(results[1], "chor029", 4, "12", "14");
    CHECK_RESULT(results[2], "chor029", 4, "20", "22");
    CHECK_RESULT(results[3], "chor029", 4, "47", "50");
}

TEST_CASE(deg_3_2_1_or_3_2_3_duration) {
    Query q{
        .feature = "deg",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"2"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"1", "3"}}, {"duration", {"4"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 2u);

    CHECK_RESULT(results[0], "chor029", 4, "5", "7");
    CHECK_RESULT(results[1], "chor029", 4, "45", "47");
}

TEST_CASE(deg_3_2_1_or_3_2_3_duration_with_wildcard) {
    Query q{
        .feature = "deg",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"2"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"1", "3"}}, {"duration", {"*"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 6u);

    CHECK_RESULT(results[0], "chor029", 2, "0", "2");
    CHECK_RESULT(results[1], "chor029", 2, "8", "10");
    CHECK_RESULT(results[2], "chor029", 4, "5", "7");
    CHECK_RESULT(results[3], "chor029", 4, "12", "14");
    CHECK_RESULT(results[4], "chor029", 4, "20", "22");
    CHECK_RESULT(results[5], "chor029", 4, "45", "47");
}

TEST_CASE(deg_3_2_1_or_3_2_3_duration_with_wildcard_and_fermata) {
    Query q{
        .feature = "deg",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"2"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"1", "3"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 3u);

    CHECK_RESULT(results[0], "chor029", 4, "5", "7");
    CHECK_RESULT(results[1], "chor029", 4, "12", "14");
    CHECK_RESULT(results[2], "chor029", 4, "20", "22");
}

TEST_CASE(mint_plusM2_plusM2_in_soprano) {
    Query q{
        .feature = "mint",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"+M2"}}}},
            PatternPosition{.keys = {{"mint", {"+M2"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(!results.empty());
    CHECK_RESULT(results[0], "chor029", 4, "1", "2");
}

TEST_CASE(mint_plusM2_plusM2_in_soprano_start_at_previous_token) {
    Query q{
        .feature = "mint",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"+M2"}}}},
            PatternPosition{.keys = {{"mint", {"+M2"}}}},
        },
        .mintStartAtPreviousToken = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(!results.empty());
    CHECK_RESULT(results[0], "chor029", 4, "0", "2");
}

TEST_CASE(mint_direction_only_plus2_plus2_in_soprano) {
    Query q{
        .feature = "mint",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"+2"}}}},
            PatternPosition{.keys = {{"mint", {"+2"}}}},
            PatternPosition{.keys = {{"mint", {"-2"}}}},
        },
        .mintStartAtPreviousToken = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 4u);
    CHECK_RESULT(results[0], "chor029", 4, "0", "3");
    CHECK_RESULT(results[1], "chor029", 4, "9", "12");
    CHECK_RESULT(results[2], "chor029", 4, "16", "19");
    CHECK_RESULT(results[3], "chor029", 4, "42", "44");
}

TEST_CASE(mint_direction_only_plus2_plus2_in_soprano_with_duration) {
    Query q{
        .feature = "mint",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"+2"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"+2"}}}},
            PatternPosition{.keys = {{"mint", {"-2"}}}},
        },
        .mintStartAtPreviousToken = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);


    REQUIRE(results.size() == 3u);
    CHECK_RESULT(results[0], "chor029", 4, "0", "3");
    CHECK_RESULT(results[1], "chor029", 4, "9", "12");
    CHECK_RESULT(results[2], "chor029", 4, "16", "19");
}

TEST_CASE(mint_bare_number_2_or_1_in_soprano) {
    Query q{
        .feature = "mint",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"2", "1"}}}},
        },
        .mintStartAtPreviousToken = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 40u);
}

TEST_CASE(fb_m6_3_in_bass) {
    // fb's 6th figure pinned to minor, 3rd left quality-free -- excludes e.g. line 31's
    // "M6 m3" (major 6th) while accepting every "m6 <any 3rd quality>" chord.
    Query q{
        .feature = "fb",
        .voices = "bass",
        .pattern = {
            PatternPosition{.keys = {{"fb", {"m6 3"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 13u);
    CHECK_RESULT(results[0], "chor029", 1, "1", "1");
    CHECK_RESULT(results[1], "chor029", 1, "5", "5");
    CHECK_RESULT(results[2], "chor029", 1, "9", "9");
    CHECK_RESULT(results[3], "chor029", 1, "12", "12");
    CHECK_RESULT(results[4], "chor029", 1, "17", "17");
    CHECK_RESULT(results[5], "chor029", 1, "19", "19");
    CHECK_RESULT(results[6], "chor029", 1, "28", "28");
    CHECK_RESULT(results[7], "chor029", 1, "35", "35");
    CHECK_RESULT(results[8], "chor029", 1, "36+1/2", "36+1/2");
    CHECK_RESULT(results[9], "chor029", 1, "39", "39");
    CHECK_RESULT(results[10], "chor029", 1, "43", "43");
    CHECK_RESULT(results[11], "chor029", 1, "44", "44");
    CHECK_RESULT(results[12], "chor029", 1, "47", "47");
}

TEST_CASE(fb_component_order_within_a_pattern_value_does_not_matter) {
    Query withOrder{
        .feature = "fb",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fb", {"m6 3"}}}}},
    };

    Query reversed{
        .feature = "fb",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fb", {"3 m6"}}}}},
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto a = search.run(withOrder);
    auto b = search.run(reversed);

    REQUIRE(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        CHECK_EQ(a[i].startPosition, b[i].startPosition);
    }
}

TEST_CASE(mint_mixed_input) {
    Query q{
        .feature = "mint",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"m2"}}}},
            PatternPosition{.keys = {{"mint", {"6"}}}},
            PatternPosition{.keys = {{"mint", {"+2"}}}},
            PatternPosition{.keys = {{"mint", {"-m2"}}}},
            PatternPosition{.keys = {{"mint", {"-2"}}, {"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"P1"}}, {"fermata", {"true"}}}},
        },
        .mintStartAtPreviousToken = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor009"));
    auto results = search.run(q);

    REQUIRE(results.size() == 1u);
    CHECK_RESULT(results[0], "chor009", 4, "32", "39");
}

TEST_CASE(mint_start_at_previous_token_skips_a_rest_back_to_the_last_sounding_note) {
    // chor006's alto has f (whole note, position 13), a quarter rest (position 15), then
    // a (position 16). **mint reports the a as +M3 because the interval is measured across
    // the rest from the f -- so the shifted start must be the f at 13, not the rest at 15.
    Query q{
        .feature = "mint",
        .voices = "alto",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"+M3"}}}},
        },
        .mintStartAtPreviousToken = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor006"));
    auto results = search.run(q);

    REQUIRE(results.size() == 1u);
    CHECK_RESULT(results[0], "chor006", 3, "13", "16");
}

TEST_CASE(fb_6_3_exact_chord_in_bass) {
    // Same "6 3" pattern as a permissive search would use, but with fbCompareExactChord
    // set: chords voiced with an extra component beyond the 6th and 3rd (e.g. an added
    // 9th) no longer qualify, narrowing 19 permissive matches down to these 16.
    Query q{
        .feature = "fb",
        .voices = "bass",
        .pattern = {
            PatternPosition{.keys = {{"fb", {"6 3"}}}},
        },
        .fbCompareExactChord = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 16u);
    CHECK_RESULT(results[0], "chor029", 1, "1", "1");
    CHECK_RESULT(results[1], "chor029", 1, "4+1/2", "4+1/2");
    CHECK_RESULT(results[2], "chor029", 1, "5", "5");
    CHECK_RESULT(results[3], "chor029", 1, "9", "9");
    CHECK_RESULT(results[4], "chor029", 1, "11+1/2", "11+1/2");
    CHECK_RESULT(results[5], "chor029", 1, "12", "12");
    CHECK_RESULT(results[6], "chor029", 1, "17", "17");
    CHECK_RESULT(results[7], "chor029", 1, "19", "19");
    CHECK_RESULT(results[8], "chor029", 1, "28", "28");
    CHECK_RESULT(results[9], "chor029", 1, "34+1/2", "34+1/2");
    CHECK_RESULT(results[10], "chor029", 1, "35", "35");
    CHECK_RESULT(results[11], "chor029", 1, "37", "37");
    CHECK_RESULT(results[12], "chor029", 1, "39", "39");
    CHECK_RESULT(results[13], "chor029", 1, "43", "43");
    CHECK_RESULT(results[14], "chor029", 1, "44", "44");
    CHECK_RESULT(results[15], "chor029", 1, "47", "47");
}

TEST_CASE(fb_4_2_chord_in_bass) {
    Query q{
        .feature = "fb",
        .voices = "bass",
        .pattern = {
            PatternPosition{.keys = {{"fb", {"M2 A4"}}, {"deg", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"-2"}}}},
        },
        .fbCompareExactChord = false,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 2u);
    CHECK_RESULT(results[0], "chor029", 1, "24+1/2", "25");
    CHECK_RESULT(results[1], "chor029", 1, "46", "47");
}

TEST_CASE(fb_4_2_exact_chord_in_bass) {
    Query q{
        .feature = "fb",
        .voices = "bass",
        .pattern = {
            PatternPosition{.keys = {{"fb", {"M2 A4"}}, {"deg", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"-2"}}}},
        },
        .fbCompareExactChord = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.empty());
}

TEST_CASE(fb_not_rule_of_the_octave_chords_on_deg_4_in_bass) {
    Query q{
        .feature = "fb",
        .voices = "1",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"4"}}, {"!fb", {"2 4 6", "6 5 3"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 5u);
    CHECK_RESULT(results[0], "chor029", 1, "5+1/2", "5+1/2");
    CHECK_RESULT(results[1], "chor029", 1, "12+1/2", "12+1/2");
    CHECK_RESULT(results[2], "chor029", 1, "36", "36");
    CHECK_RESULT(results[3], "chor029", 1, "40", "40");
    CHECK_RESULT(results[4], "chor029", 1, "47+1/2", "47+1/2");
}

TEST_CASE(fb_excluding_soprano_mint_2_or_1_or_bracketed_first_note) {
    Query q{
        .feature = "fb",
        .voices = "4",
        .pattern = {
            PatternPosition{.keys = {{"!mint", {"2", "1", "[g]"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 6u);

    CHECK_RESULT(results[0], "chor029", 4, "8", "8");
    CHECK_RESULT(results[1], "chor029", 4, "16", "16");
    CHECK_RESULT(results[2], "chor029", 4, "24", "24");
    CHECK_RESULT(results[3], "chor029", 4, "33", "33");
    CHECK_RESULT(results[4], "chor029", 4, "40", "40");
    CHECK_RESULT(results[5], "chor029", 4, "42", "42");
}

TEST_CASE(deg_cadential_soprano_descent_simultaneous_with_bass_3_4_5_1) {
    Query q{
        .feature = "deg",
        .voices = "soprano",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"2"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"1", "3"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
    };
    
    SimultaneousGroup bass{
        .feature = "deg",
        .voices = "bass",
        .pattern = {
            PatternPosition{.keys = {{"deg", {"3"}}, {"duration", {"8"}}}},
            PatternPosition{.keys = {{"deg", {"4"}}, {"duration", {"8"}}}},
            PatternPosition{.keys = {{"deg", {"5"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"deg", {"1"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
    };
    q.simultaneousWith = {bass};
    q.simultaneousAlignment = "start-end";

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    REQUIRE(results.size() == 2u);
    CHECK_RESULT(results[0], "chor029", 4, "5", "7");
    CHECK_RESULT(results[1], "chor029", 4, "12", "14");
}

TEST_CASE(mint_half_note_then_descending_M2_onto_fermata_without_split_notes) {
    Query q{
        .feature = "mint",
        .voices = "4",
        .pattern = {
            PatternPosition{.keys = {{"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"-M2"}}, {"fermata", {"true"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor039"));
    auto results = search.run(q);

    CHECK(results.empty());

    Query q2{
        .feature = "mint",
        .voices = "4",
        .pattern = {
            PatternPosition{.keys = {{"duration", {"*"}}}},
            PatternPosition{.keys = {{"mint", {"-M2"}}, {"fermata", {"true"}}}},
        },
    };
    
    CorpusSearch search2(FIXTURE_CHORALE("chor039"));
    auto results2 = search2.run(q2);
    
    CHECK_EQ(results2.size(), 4u);
}

TEST_CASE(mint_half_note_then_descending_M2_onto_fermata_with_split_notes) {
    Query q{
        .feature = "mint",
        .voices = "4",
        .pattern = {
            PatternPosition{.keys = {{"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"-M2"}}, {"fermata", {"true"}}}},
        },
        .durationAllowSplitNotes = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor039"));
    auto results = search.run(q);

    REQUIRE(results.size() == 4u);
    CHECK_RESULT(results[0], "chor039", 4, "12", "14");
    CHECK_RESULT(results[1], "chor039", 4, "20", "22");
    CHECK_RESULT(results[2], "chor039", 4, "36", "38");
    CHECK_RESULT(results[3], "chor039", 4, "44", "46");
}

TEST_CASE(mint_dominant_split_by_an_octave_onto_the_fermata_needs_both_options) {
    Query q{
        .feature = "mint",
        .voices = "bass",
        .pattern = {
            PatternPosition{.keys = {{"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"-P5"}}, {"fermata", {"true"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor009"));
    CHECK(search.run(q).empty()); // neither option

    q.mintAllowIntervalComplementation = {"*"};
    CHECK(search.run(q).empty()); // the half note still isn't written as one

    q.mintAllowIntervalComplementation.clear();
    q.durationAllowSplitNotes = true;
    CHECK(search.run(q).empty()); // the octave leap still isn't a re-attack

    // ...and the two things complementation does here need their own numbers: "8" (or "1")
    // unlocks the octave re-attack, "5" lets position 1's "-P5" match the written "+P4".
    q.mintAllowIntervalComplementation = {"5"};
    CHECK(search.run(q).empty()); // no octave re-attack, so no half note to begin with
    q.mintAllowIntervalComplementation = {"8"};
    CHECK(search.run(q).empty()); // the run closes now, but "-P5" doesn't reach the "+P4"
    q.mintAllowIntervalComplementation = {"5", "8"};
    CHECK_EQ(search.run(q).size(), 4u); // both, same as the "*" below
}

TEST_CASE(mint_dominant_split_by_an_octave_onto_the_fermata) {
    Query q{
        .feature = "mint",
        .voices = "bass",
        .pattern = {
            PatternPosition{.keys = {{"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"-P5"}}, {"fermata", {"true"}}}},
        },
        .mintAllowIntervalComplementation = {"*"},
        .durationAllowSplitNotes = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor009"));
    auto results = search.run(q);

    REQUIRE(results.size() == 4u);
    CHECK_RESULT(results[0], "chor009", 1, "5", "7");
    CHECK_RESULT(results[1], "chor009", 1, "13", "15");
    CHECK_RESULT(results[2], "chor009", 1, "21", "23");
    CHECK_RESULT(results[3], "chor009", 1, "29", "31");
}

TEST_CASE(kern_three_quarters_onto_a_fermata_without_merged_notes) {
    Query q{
        .feature = "kern",
        .voices = "4",
        .pattern = {
            PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"kern", {"g"}}, {"duration", {"4"}}, {"fermata", {"true"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor009"));
    CHECK(search.run(q).empty());
}

TEST_CASE(kern_three_quarters_onto_a_fermata_with_merged_notes) {
    // chor009's soprano writes both of these cadences as a half note a plus the fermata g,
    // where the lower voices spell the a out as two quarters.
    Query q{
        .feature = "kern",
        .voices = "4",
        .pattern = {
            PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"kern", {"g"}}, {"duration", {"4"}}, {"fermata", {"true"}}}},
        },
        .durationAllowMergedNotes = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor009"));
    auto results = search.run(q);

    REQUIRE(results.size() == 2u);
    CHECK_RESULT(results[0], "chor009", 4, "13", "15");
    CHECK_RESULT(results[1], "chor009", 4, "45", "47");
}

TEST_CASE(mint_dotted_quarter_plus_repeated_eighth_merged_into_a_half_note) {
    // chor029's bass walks into the final fermata as a half note D plus the cadential fifth
    // down to GG. Asked for as a dotted quarter plus a repeated eighth, only merging finds
    // it -- and it has to be found identically whichever feature drives the walk, since the
    // pattern says nothing about the driving feature either way.
    for (const std::string& feature : {"mint", "deg", "kern"}) {
        Query q{
            .feature = feature,
            .voices = "all",
            .pattern = {
                PatternPosition{.keys = {{"mint", {"*"}}, {"duration", {"4."}}}},
                PatternPosition{.keys = {{"mint", {"P1"}}, {"duration", {"8"}}}},
                PatternPosition{.keys = {{"mint", {"-P5"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
            },
            .mintAllowIntervalComplementation = {"*"},
        };

        CorpusSearch search(FIXTURE_CHORALE("chor029"));
        CHECK(search.run(q).empty()); // without the option the half note is just a half note

        q.durationAllowMergedNotes = true;
        auto results = search.run(q);

        REQUIRE(results.size() == 1u);
        CHECK_RESULT(results[0], "chor029", 1, "48", "50");
    }
}

TEST_CASE(kern_cadence_needing_a_split_run_and_a_merged_run_in_the_same_match) {
    // chor103's alto walks into the fermata in measure 4 as: a a | g g | c, where the score writes
    // the two a's out as repeated quarters but the two g's as a single half note. One pattern
    // spelling both pairs out therefore needs each option for a different position of itself:
    //
    //   position 0  "duration": "2"   <- split:  the two written quarter a's, summed
    //   position 1  "mint": "-M2"     <- merged: the written half note g, shared with...
    //   position 2  "mint": "P1"      <- ...this position, the repetition the score merged away
    //   position 3  "mint": "-P5"     <- the fermata c, a fifth below, on its own onset
    //
    // Position 2 is also the case that has to stay independent of the driving feature: "kern"
    // drives here, so its "mint" is a cross-referenced key, and it is judged against the
    // unison the merged-away re-attack would have been rather than against the half note's
    // own token.
    Query q{
        .feature = "kern",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"*"}}, {"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"-M2"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"P1"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"-P5"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
        .mintAllowIntervalComplementation = {"*"},
    };

    CorpusSearch search(FIXTURE_CHORALE("chor103"));

    CHECK(search.run(q).empty()); // neither option

    q.durationAllowSplitNotes = true;
    CHECK(search.run(q).empty()); // the half note g still answers only one position

    q.durationAllowSplitNotes = false;
    q.durationAllowMergedNotes = true;
    CHECK(search.run(q).empty()); // the repeated a's still aren't a half note

    q.durationAllowSplitNotes = true;
    auto results = search.run(q);

    REQUIRE(results.size() == 1u);
    CHECK_RESULT(results[0], "chor103", 3, "11", "15");
}

TEST_CASE(kern_cadence_ornamented_by_a_neighbour_note) {
    // chor005's soprano walks into the fermata in measure 4 as 8a 8g 4a 4g;: a half note's
    // worth of a decorated by a lower neighbour on the offbeat, then the step down to the
    // fermata. The plain skeleton of that -- a quarter, its repetition, the step down -- only
    // reaches it once the neighbour stops counting as a note of its own.
    Query q{
        .feature = "kern",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"*"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"P1"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"-M2"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor005"));
    CHECK(search.run(q).empty());

    q.metweightSkipUnclassified = true;
    auto results = search.run(q);

    REQUIRE(results.size() == 1u);
    CHECK_RESULT(results[0], "chor005", 4, "13", "15");
}

TEST_CASE(kern_cadence_ornamented_by_a_neighbour_note_asked_for_as_one_half_note) {
    // The same measure of chor005, asked for as the half note it really is instead of as two
    // quarters. That needs both options at once: skipping the neighbour is what makes the two
    // written a's adjacent, and only then can a split run sum them into a half note. Measure 17's
    // soprano writes that half note out for real (position 65) and is found either way.
    Query q{
        .feature = "kern",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"*"}}, {"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"-M2"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
        .durationAllowSplitNotes = true,
    };

    CorpusSearch search(FIXTURE_CHORALE("chor005"));
    auto withoutSkipping = search.run(q);
    REQUIRE(withoutSkipping.size() == 1u);
    CHECK_RESULT(withoutSkipping[0], "chor005", 4, "65", "67");

    q.metweightSkipUnclassified = true;
    auto results = search.run(q);

    REQUIRE(results.size() == 2u);
    CHECK_RESULT(results[0], "chor005", 4, "13", "15");
    CHECK_RESULT(results[1], "chor005", 4, "65", "67");
}

TEST_CASE(kern_cadence_ornamented_by_an_anticipation) {
    // chor008's soprano reaches its fermatas in measures 4 and 6 through an anticipation:
    // 4.b- 8a- 2a-; and 4.g 8f 2f;, where the offbeat eighth is already the fermata note,
    // taking its time from the note before it. Skipping it hands that time back, which turns
    // the dotted quarter into the half note the phrase is really made of.
    Query q{
        .feature = "kern",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"*"}}, {"duration", {"2"}}}},
            PatternPosition{.keys = {{"mint", {"-M2"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
    };

    CorpusSearch search(FIXTURE_CHORALE("chor008"));
    CHECK(search.run(q).empty());

    q.metweightSkipUnclassified = true;
    auto results = search.run(q);

    REQUIRE(results.size() == 2u);
    CHECK_RESULT(results[0], "chor008", 4, "12", "14");
    CHECK_RESULT(results[1], "chor008", 4, "20", "22");
}

TEST_CASE(kern_cadence_ornamented_by_a_leap_away_and_back) {
    // A deg 4 5 1 bass cadence, written out twice in chor006: measure 8 plainly (position 27), and
    // measure 6 diminished into 4 2 5 1 (position 21), where an offbeat eighth drops a third away
    // from the 4 and leaps a fourth back up to the 5. The step from 4 to 5 the skeleton asks
    // for is only there once that eighth is out of the way -- the spine's own **mint reads the
    // fourth out of the ornament instead.
    Query q{
        .feature = "kern",
        .voices = "all",
        .pattern = {
            PatternPosition{.keys = {{"mint", {"*"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"+2"}}, {"duration", {"4"}}}},
            PatternPosition{.keys = {{"mint", {"-P5"}}, {"duration", {"*"}}, {"fermata", {"true"}}}},
        },
        .mintAllowIntervalComplementation = {"5"},
    };

    CorpusSearch search(FIXTURE_CHORALE("chor006"));
    auto withoutSkipping = search.run(q);
    REQUIRE(withoutSkipping.size() == 1u);
    CHECK_RESULT(withoutSkipping[0], "chor006", 1, "27", "29");

    q.metweightSkipUnclassified = true;
    auto results = search.run(q);

    REQUIRE(results.size() == 2u);
    CHECK_RESULT(results[0], "chor006", 1, "21", "23");
    CHECK_RESULT(results[1], "chor006", 1, "27", "29");
}

TEST_CASE(deg_major_third_onto_a_fermata_in_a_minor_key) {
    // Picardy thirds, as the one that ends chor039.
    Query q{
        .feature = "deg",
        .voices = "all",
        .pattern = {PatternPosition{.keys = {{"deg", {"3+"}}, {"mode", {"minor"}}, {"phrase", {"end"}}}}},
    };

    CorpusSearch search(FIXTURES_DIR);
    auto results = search.run(q);

    REQUIRE(results.size() == 4u);
    CHECK_RESULT(results[0], "chor005", 2, "55", "55");
    CHECK_RESULT(results[1], "chor008", 3, "55", "55");
    CHECK_RESULT(results[2], "chor008", 3, "79", "79");
    CHECK_RESULT(results[3], "chor039", 2, "46", "46");
}

TEST_CASE(kern_soprano_fermata_in_the_major_dominant) {
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"phrase", {"end"}}, {"keyDeg", {"5"}}, {"mode", {"major"}}}}},
    };

    CorpusSearch search(FIXTURES_DIR);
    auto results = search.run(q);

    REQUIRE(results.size() == 5u);
    CHECK_RESULT(results[0], "chor005", 4, "31", "31");
    CHECK_RESULT(results[1], "chor006", 4, "23", "23");
    CHECK_RESULT(results[2], "chor009", 4, "7", "7");
    CHECK_RESULT(results[3], "chor009", 4, "39", "39");
    CHECK_RESULT(results[4], "chor029", 4, "7", "7");
}

TEST_CASE(deg_soprano_2_1_onto_a_fermata_in_a_minor_key_from_every_position) {
    Query q = choralesearch::queryFromJson(nlohmann::json::parse(R"({
        "feature": "deg",
        "voices": "soprano",
        "everyPosition": { "mode": "minor" },
        "pattern": [{ "deg": "2" }, { "deg": "1", "phrase": "end" }]
    })"));

    CorpusSearch search(FIXTURES_DIR);
    auto results = search.run(q);

    REQUIRE(results.size() == 7u);
    CHECK_RESULT(results[0], "chor005", 4, "46", "47");
    CHECK_RESULT(results[1], "chor005", 4, "54", "55");
    CHECK_RESULT(results[2], "chor008", 4, "37", "38");
    CHECK_RESULT(results[3], "chor008", 4, "45", "46");
    CHECK_RESULT(results[4], "chor009", 4, "22", "23");
    CHECK_RESULT(results[5], "chor039", 4, "21+1/2", "22");
    CHECK_RESULT(results[6], "chor039", 4, "45+1/2", "46");
}

// The lyrics: chor001, chor029 (two verses each, the second only under the repeat), chor005 and chor009
// (four), chor008, chor039 and chor103 (one); chor006 has none.
TEST_CASE(lyrics_the_words_of_each_verse) {
    const auto wordCounts = [](const char* id) {
        choralesearch::HumdrumChorale chorale(FIXTURE_CHORALE(id));
        std::vector<std::size_t> counts;
        for (std::size_t n = 1; n <= chorale.verseCount(); ++n) counts.push_back(chorale.lyrics().verse(n)->words().size());
        return counts;
    };
    CHECK_EQ(wordCounts("chor001"), (std::vector<std::size_t>{28, 6}));
    CHECK_EQ(wordCounts("chor005"), (std::vector<std::size_t>{42, 45, 12, 10}));
    CHECK_EQ(wordCounts("chor006"), (std::vector<std::size_t>{}));
    CHECK_EQ(wordCounts("chor008"), (std::vector<std::size_t>{48}));
    CHECK_EQ(wordCounts("chor009"), (std::vector<std::size_t>{32, 31, 9, 11}));
    CHECK_EQ(wordCounts("chor029"), (std::vector<std::size_t>{28, 10}));
    CHECK_EQ(wordCounts("chor039"), (std::vector<std::size_t>{29}));
    CHECK_EQ(wordCounts("chor103"), (std::vector<std::size_t>{27}));
}

TEST_CASE(word_herr_jesu_christ) {
    Query q{
        .feature = "word",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"word", {"Herr"}}}},
                    PatternPosition{.keys = {{"word", {"Jesu"}}}},
                    PatternPosition{.keys = {{"word", {"Christ"}}}}},
    };

    CorpusSearch search(FIXTURES_DIR);
    auto results = search.run(q);

    // The third verse of chor009, "Du Lebensfürst, Herr Jesu Christ".
    REQUIRE(results.size() == 1u);
    CHECK_RESULT(results[0], "chor009", 4, "4", "7");
    CHECK_EQ(results[0].startLineNumber, std::size_t{30});
    CHECK_EQ(results[0].endLineNumber, std::size_t{36});
    CHECK_EQ(results[0].verses, (std::vector<std::size_t>{3}));
}

TEST_CASE(word_schmerz_and_what_follows) {
    Query q{
        .feature = "word",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"word", {"Schmerz*"}}}}},
    };

    CorpusSearch search(FIXTURES_DIR);
    auto results = search.run(q);

    // "Schmerzen" in the first verse of chor005, "Schmer-" over three notes and "-zen," on the fermata.
    REQUIRE(results.size() == 1u);
    CHECK_RESULT(results[0], "chor005", 4, "13", "15");
    CHECK_EQ(results[0].startLineNumber, std::size_t{47});
    CHECK_EQ(results[0].endLineNumber, std::size_t{50});
    CHECK_EQ(results[0].verses, (std::vector<std::size_t>{1}));

    // Without the star only the word itself.
    q.pattern = {PatternPosition{.keys = {{"word", {"Schmerz"}}}}};
    CHECK(search.run(q).empty());
}

TEST_CASE(word_sung_on_the_same_notes_in_every_verse) {
    Query q{
        .feature = "word",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"word", {"wir"}}}}},
    };

    CorpusSearch search(FIXTURE_CHORALE("chor005"));
    auto results = search.run(q);

    // "wir" three times in verse 1 ("da sassen wir", "wir hingen", "mussten wir") and twice in verse 2 ("als
    // wir", "weinten wir"), once on the same note in both.
    REQUIRE(results.size() == 4u);
    CHECK_RESULT(results[0], "chor005", 4, "1", "1");
    CHECK_EQ(results[0].verses, (std::vector<std::size_t>{2}));
    CHECK_RESULT(results[1], "chor005", 4, "11", "11");
    CHECK_EQ(results[1].verses, (std::vector<std::size_t>{1, 2}));
    CHECK_RESULT(results[2], "chor005", 4, "16", "16");
    CHECK_EQ(results[2].verses, (std::vector<std::size_t>{1}));
    CHECK_RESULT(results[3], "chor005", 4, "51", "51");
    CHECK_EQ(results[3].verses, (std::vector<std::size_t>{1}));
}

TEST_CASE(kern_melisma_initial) {
    Query q{
        .feature = "kern",
        .voices = "soprano",
        .pattern = {PatternPosition{.keys = {{"melisma", {"initial"}}}}},
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    // "-eln" and "e-" over two eighths each, after the repeat.
    REQUIRE(results.size() == 2u);
    CHECK_RESULT(results[0], "chor029", 4, "35", "35");
    CHECK_EQ(results[0].verses, (std::vector<std::size_t>{1}));
    CHECK_RESULT(results[1], "chor029", 4, "42", "42");
    CHECK_EQ(results[1].verses, (std::vector<std::size_t>{1}));
}

TEST_CASE(fb_7_under_a_syllable) {
    Query q{
        .feature = "fb",
        .voices = "bass",
        .pattern = {PatternPosition{.keys = {{"fb", {"7"}}, {"word", {"*"}}}}},
    };

    CorpusSearch search(FIXTURE_CHORALE("chor029"));
    auto results = search.run(q);

    // Every seventh of chor029 is under a syllable: the three under the repeat in both verses, the rest in
    // verse 1 only, whose text goes on after it.
    REQUIRE(results.size() == 12u);
    CHECK_RESULT(results[0], "chor029", 1, "4", "4");
    CHECK_EQ(results[0].verses, (std::vector<std::size_t>{1, 2}));
    CHECK_RESULT(results[1], "chor029", 1, "5+1/2", "5+1/2");
    CHECK_EQ(results[1].verses, (std::vector<std::size_t>{1, 2}));
    CHECK_RESULT(results[2], "chor029", 1, "12+1/2", "12+1/2");
    CHECK_EQ(results[2].verses, (std::vector<std::size_t>{1, 2}));
    CHECK_RESULT(results[3], "chor029", 1, "19+1/2", "19+1/2");
    CHECK_EQ(results[3].verses, (std::vector<std::size_t>{1}));
    CHECK_RESULT(results[11], "chor029", 1, "49+1/2", "49+1/2");
    CHECK_EQ(results[11].verses, (std::vector<std::size_t>{1}));
    for (const auto& r : results) CHECK(!r.verses.empty());
}

TEST_MAIN()
