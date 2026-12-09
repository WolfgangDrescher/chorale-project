#include "test_framework.hpp"

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "AttributeMatcher.hpp"
#include "QueryValidation.hpp"
#include "HumdrumChorale.hpp"
#include "HumdrumUtils.hpp"

using choralesearch::AttributeMap;
using choralesearch::AttributeMatcher;
using choralesearch::HumdrumChorale;
using choralesearch::MatcherOptions;
using choralesearch::PatternPosition;
using choralesearch::PatternValue;
using choralesearch::ComparisonOperator;

// General AttributeMatcher mechanics against chor029.krn: literal/duration/fermata/
// cross-spine matching, wildcards, multi-position patterns, voice scoping. Exhaustive
// exact-result coverage lives in test_fixture_results.cpp instead.

TEST_CASE(matcher_matches_literal_driving_feature_token) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Matching on the driving feature itself decomposes into rhythm+pitch+fermata like any
    // other kern value -- "4D;" requires a quarter-note D with a fermata specifically.
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"kern", {"4D;"}}}}});
    auto matches = matcher.findAll(chorale, 1);
    CHECK(!matches.empty());
    for (const auto& m : matches) CHECK_EQ(m.voice, std::size_t{1});
}

TEST_CASE(matcher_matches_duration_key) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"duration", {"4"}}}}});
    auto matches = matcher.findAll(chorale, 1);
    CHECK(!matches.empty());
}

TEST_CASE(matcher_kern_rhythm_only_value_matches_any_pitch_with_that_rhythm) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher rhythmOnly("kern", {PatternPosition{.keys = {{"kern", {"4"}}}}});
    AttributeMatcher durationKey("kern", {PatternPosition{.keys = {{"duration", {"4"}}}}});
    auto rhythmOnlyMatches = rhythmOnly.findAll(chorale, 2);
    auto durationMatches = durationKey.findAll(chorale, 2);
    CHECK(!rhythmOnlyMatches.empty());
    CHECK_EQ(rhythmOnlyMatches.size(), durationMatches.size());
}

TEST_CASE(matcher_attack_tells_a_note_from_a_rest_and_sustain_holds_on_no_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    const auto count = [&](const char* key, const char* value) {
        return AttributeMatcher("kern", {PatternPosition{.keys = {{key, {value}}}}}).findAll(chorale, 4).size();
    };
    CHECK_EQ(count("attack", "true") + count("attack", "false"), count("kern", "*"));
    CHECK_EQ(count("attack", "false"), count("kern", "r"));
    // An onset of the voice searched is never a note it holds.
    CHECK_EQ(count("sustain", "true"), std::size_t{0});
}

TEST_CASE(matcher_checks_another_voice_at_a_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    const auto count = [&](AttributeMap keys, MatcherOptions options = {}) {
        return AttributeMatcher("kern", {{.keys = std::move(keys)}}, options).findAll(chorale, 4).size();
    };
    // The bass on the scale degree of the soprano is a unison or an octave between them.
    CHECK_EQ(count({{"deg", {"1"}}, {"@1:deg", {"1"}}}),
             count({{"deg", {"1"}}, {"hint-14", {"P1", "P8"}}}, MatcherOptions{.hintReduceCompound = true}));
    // Without its register, a pitch of the bass is that pitch in every octave.
    CHECK_EQ(count({{"@1:kern.pitch", {"G"}}}, MatcherOptions{.kernIgnoreOctave = true}),
             count({{"@1:kern.pitch", {"GG", "G", "g", "gg"}}}));
    CHECK(count({{"@1:fermata", {"true"}}}) > 0);
    // The bass is one of the voices below.
    CHECK(count({{"@anyBelow:deg", {"1"}}}) >= count({{"@1:deg", {"1"}}}));
    // Where both begin a note, the bass has the weight of the soprano; where it holds one, none.
    CHECK_EQ(count({{"@1:metweight", {"s"}}, {"@1:attack", {"true"}}}), count({{"metweight", {"s"}}, {"@1:attack", {"true"}}}));
    CHECK(count({{"@1:metweight", {"s"}}}) > 0);
    CHECK_EQ(count({{"@1:metweight", {"*"}}, {"@1:sustain", {"true"}}}), std::size_t{0});
    // The bass begins a note, holds one or rests, one of the three.
    CHECK_EQ(count({{"@1:attack", {"true"}}}) + count({{"@1:sustain", {"true"}}}) +
                 count({{"@1:attack", {"false"}}, {"@1:sustain", {"false"}}}),
             count({{"kern", {"*"}}}));
}

TEST_CASE(matcher_secondary_tied_kern_note_is_not_a_separate_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Position 2, voice 2 is "[4G" (tie start); position 3 is its tied continuation
    // "8GL]" -- not a new attack, so it must not show up as its own onset.
    AttributeMatcher wildcard("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}});
    auto matches = wildcard.findAll(chorale, 2);
    bool foundPosition3 = std::any_of(matches.begin(), matches.end(),
                                       [](const auto& m) { return m.startPosition == 3; });
    CHECK(!foundPosition3);
}

TEST_CASE(matcher_kern_rhythm_reflects_full_tied_duration) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // "[4G" (position 2) is tied to an eighth note, so it actually sounds for a
    // dotted quarter ("4."), not the plain quarter its own written duration shows.
    AttributeMatcher dottedQuarter("kern", {PatternPosition{.keys = {{"kern", {"4."}}}}});
    AttributeMatcher plainQuarter("kern", {PatternPosition{.keys = {{"kern", {"4"}}}}});
    auto dottedMatches = dottedQuarter.findAll(chorale, 2);
    auto plainMatches = plainQuarter.findAll(chorale, 2);
    bool dottedFoundPosition2 = std::any_of(dottedMatches.begin(), dottedMatches.end(),
                                             [](const auto& m) { return m.startPosition == 2; });
    bool plainFoundPosition2 = std::any_of(plainMatches.begin(), plainMatches.end(),
                                            [](const auto& m) { return m.startPosition == 2; });
    CHECK(dottedFoundPosition2);
    CHECK(!plainFoundPosition2);
}

TEST_CASE(matcher_duration_key_reflects_full_tied_duration) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher dottedQuarter("kern", {PatternPosition{.keys = {{"duration", {"4."}}}}});
    AttributeMatcher plainQuarter("kern", {PatternPosition{.keys = {{"duration", {"4"}}}}});
    auto dottedMatches = dottedQuarter.findAll(chorale, 2);
    auto plainMatches = plainQuarter.findAll(chorale, 2);
    bool dottedFoundPosition2 = std::any_of(dottedMatches.begin(), dottedMatches.end(),
                                             [](const auto& m) { return m.startPosition == 2; });
    bool plainFoundPosition2 = std::any_of(plainMatches.begin(), plainMatches.end(),
                                            [](const auto& m) { return m.startPosition == 2; });
    CHECK(dottedFoundPosition2);
    CHECK(!plainFoundPosition2);
}

TEST_CASE(matcher_kern_rhythm_and_pitch_combination_ignores_fermata_unless_asked) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Posiion 9, voice 1 is "4D;" (fermata); A rhythm+pitch value with no ";"
    // doesn't care about fermata, so "4D" matches all six fermatas; adding ";"
    // narrows it down to just position 7.
    AttributeMatcher rhythmAndPitch("kern", {PatternPosition{.keys = {{"kern", {"4D"}}}}});
    AttributeMatcher rhythmAndPitchWithFermata("kern", {PatternPosition{.keys = {{"kern", {"4D;"}}}}});
    auto rhythmAndPitchMatches = rhythmAndPitch.findAll(chorale, 1);
    auto withFermataMatches = rhythmAndPitchWithFermata.findAll(chorale, 1);
    CHECK_EQ(withFermataMatches.size(), std::size_t{1});
    CHECK_EQ(withFermataMatches.front().startPosition, 7);
    CHECK(rhythmAndPitchMatches.size() > withFermataMatches.size());
    bool foundPosition7 = std::any_of(rhythmAndPitchMatches.begin(), rhythmAndPitchMatches.end(),
                                    [](const auto& m) { return m.startPosition == 7; });
    CHECK(foundPosition7);
}

TEST_CASE(matcher_kern_fermata_only_value_matches_any_pitch_and_rhythm_with_a_fermata) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher fermataOnly("kern", {PatternPosition{.keys = {{"kern", {";"}}}}});
    AttributeMatcher fermataKey("kern", {PatternPosition{.keys = {{"fermata", {"true"}}}}});
    auto fermataOnlyMatches = fermataOnly.findAll(chorale, 1);
    auto fermataKeyMatches = fermataKey.findAll(chorale, 1);
    CHECK_EQ(fermataOnlyMatches.size(), fermataKeyMatches.size()); // both see all 6 fermatas
    bool foundPosition7 = std::any_of(fermataOnlyMatches.begin(), fermataOnlyMatches.end(),
                                    [](const auto& m) { return m.startPosition == 7; });
    CHECK(foundPosition7);
}

TEST_CASE(matcher_kern_rhythm_and_fermata_combine_in_one_value) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // "4;" requires a quarter note AND a fermata -- narrower than either alone.
    AttributeMatcher rhythmAndFermata("kern", {PatternPosition{.keys = {{"kern", {"4;"}}}}});
    AttributeMatcher rhythmOnly("kern", {PatternPosition{.keys = {{"kern", {"4"}}}}});
    AttributeMatcher fermataOnly("kern", {PatternPosition{.keys = {{"kern", {";"}}}}});
    auto combinedMatches = rhythmAndFermata.findAll(chorale, 1);
    CHECK(!combinedMatches.empty());
    CHECK(combinedMatches.size() < rhythmOnly.findAll(chorale, 1).size());
    CHECK(combinedMatches.size() < fermataOnly.findAll(chorale, 1).size());
    bool foundPosition7 = std::any_of(combinedMatches.begin(), combinedMatches.end(),
                                    [](const auto& m) { return m.startPosition == 7; });
    CHECK(foundPosition7);
}

TEST_CASE(matcher_kern_pitch_and_fermata_combine_in_one_value) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // "D;" requires pitch D AND a fermata -- sees past the fermata marker to the pitch,
    // and past everything else to the fermata, at the same time.
    AttributeMatcher pitchAndFermata("kern", {PatternPosition{.keys = {{"kern", {"D;"}}}}});
    AttributeMatcher pitchOnly("kern", {PatternPosition{.keys = {{"kern", {"D"}}}}});
    auto combinedMatches = pitchAndFermata.findAll(chorale, 1);
    CHECK(!combinedMatches.empty());
    CHECK(combinedMatches.size() < pitchOnly.findAll(chorale, 1).size());
    bool foundPosition7 = std::any_of(combinedMatches.begin(), combinedMatches.end(),
                                    [](const auto& m) { return m.startPosition == 7; });
    CHECK(foundPosition7);
}

TEST_CASE(matcher_reads_the_degree_of_a_held_note_of_another_voice_in_the_key_of_the_line) {
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "*g:\t*g:\t*g:\t*g:\n"
        "=1\t=1\t=1\t=1\n"
        "[2G\t2B-\t2d\t2gg\n"
        "*c:\t*c:\t*c:\t*c:\n"
        "2G]\t4Bn\t2d\t4gg\n"
        ".\t4c\t.\t4ff\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "held-into-a-key-test");
    const auto count = [&](const char* degree) {
        return AttributeMatcher("kern", {PatternPosition{.keys = {{"@1:deg", {degree}}}}}).findAll(chorale, 4).size();
    };
    CHECK_EQ(count("1"), std::size_t{1});
    CHECK_EQ(count("5"), std::size_t{2});
}

TEST_CASE(matcher_fermata_of_a_held_note_is_the_fermata_of_the_whole_note) {
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "4C\t2G\t[2e\t4cc\n"
        "4D\t.\t.\t4dd\n"
        "4E\t2G;\t2e;]\t4cc\n"
        "4F\t.\t.\t4b\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "held-fermata-test");
    const auto count = [&](const char* feature, std::size_t voice, const char* key, const char* fermata) {
        return AttributeMatcher(feature, {PatternPosition{.keys = {{key, {fermata}}}}}).findAll(chorale, voice).size();
    };
    // The alto ties its note into a fermata: all four lines of the bass hear a note with one.
    CHECK_EQ(count("hint-13", 3, "fermata", "true"), std::size_t{4});
    CHECK_EQ(count("kern", 1, "@3:fermata", "true"), std::size_t{4});
    CHECK_EQ(count("kern", 3, "fermata", "true"), std::size_t{1});
    // The tenor has a note without and a note with a fermata, each held over a line.
    CHECK_EQ(count("hint-12", 2, "fermata", "false"), std::size_t{2});
    CHECK_EQ(count("hint-12", 2, "fermata", "true"), std::size_t{2});
}

TEST_CASE(matcher_fermata_of_a_tied_note_is_on_any_of_its_parts) {
    struct Case {
        std::vector<std::string> alto;
        std::size_t withFermata;
        std::size_t withoutFermata;
    };
    const std::vector<Case> cases = {
        {{"[4g", "4g];"}, 2, 0},
        {{"[4g", "4g;]"}, 2, 0},
        {{"[4g;", "4g]"}, 2, 0},
        {{"[4g", "4g_", "4g];", "4a"}, 3, 1},
        {{"[4g", "4g]", "4a;"}, 1, 2},
        {{"4f", "4g;"}, 1, 1},
        {{"[4g", "=2", "4g];", "4a"}, 2, 1},
    };
    for (const Case& c : cases) {
        std::string score = "**kern\t**kern\t**kern\t**kern\n*M4/4\t*M4/4\t*M4/4\t*M4/4\n=1\t=1\t=1\t=1\n";
        for (const std::string& token : c.alto) {
            score += token[0] == '=' ? "=2\t=2\t=2\t=2\n" : "4C\t4G\t" + token + "\t4cc\n";
        }
        std::istringstream contents(score + "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
        HumdrumChorale chorale(contents, "tied-fermata-test");
        const auto count = [&](const char* fermata) {
            return AttributeMatcher("kern", {PatternPosition{.keys = {{"@3:fermata", {fermata}}}}}).findAll(chorale, 1).size();
        };
        CHECK_EQ(count("true"), c.withFermata);
        CHECK_EQ(count("false"), c.withoutFermata);
    }
}

TEST_CASE(matcher_kern_value_without_natural_sign_matches_a_token_with_one) {
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "2C\t2G\t2e\t2ccnX\n"
        "2D\t2A\t2f\t2dd\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "natural-sign-in-token-test");
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"cc"}}}}}).findAll(chorale, 4).size(), std::size_t{1});
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"2cc"}}}}}).findAll(chorale, 4).size(), std::size_t{1});
}

TEST_CASE(matcher_kern_value_with_natural_sign_matches_a_token_without_one) {
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "2C\t2G\t2e\t2cc\n"
        "2D\t2A\t2f\t2dd\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "natural-sign-in-value-test");
    MatcherOptions ignoreOctave{.kernIgnoreOctave = true};
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"ccn"}}}}}).findAll(chorale, 4).size(), std::size_t{1});
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"cn"}}}}}, ignoreOctave).findAll(chorale, 4).size(), std::size_t{1});
}

TEST_CASE(matcher_kern_pitch_ignores_natural_signs) {
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "2C\t2G\t2e\t2ccn\n"
        "2C\t2G\t2e\t2cc\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "natural-sign-kern-pitch-test");
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern.pitch", {"cc"}}}}}).findAll(chorale, 4).size(), std::size_t{2});
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern.pitch", {"ccn"}}}}}).findAll(chorale, 4).size(), std::size_t{2});
}

TEST_CASE(matcher_position_reference_ignores_natural_signs) {
    // The soprano repeats its c: with a natural sign, without one, and with one again.
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "4C\t4G\t4e\t4ccn\n"
        "4C\t4G\t4e\t4cc\n"
        "2C\t2G\t2e\t2ccn\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "natural-sign-position-reference-test");
    const PatternPosition anyNote{.keys = {{"kern", {"*"}}}};
    CHECK_EQ(AttributeMatcher("kern", {anyNote, PatternPosition{.keys = {{"kern.pitch", {"#1"}}}}}).findAll(chorale, 4).size(), std::size_t{2});
    // The whole note has its rhythm too, which only the first two share.
    auto sameNote = AttributeMatcher("kern", {anyNote, PatternPosition{.keys = {{"kern", {"#1"}}}}}).findAll(chorale, 4);
    REQUIRE(sameNote.size() == 1u);
    CHECK_EQ(sameNote[0].startPosition, 0);
}

TEST_CASE(matcher_voice_reference_ignores_natural_signs) {
    // Alto and soprano meet on the same c, written with a natural sign in the soprano alone.
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "2C\t2G\t2cc\t2ccn\n"
        "2D\t2A\t2f\t2dd\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "natural-sign-voice-reference-test");
    for (const char* key : {"kern", "kern.pitch"}) {
        CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{key, {"@3"}}}}}).findAll(chorale, 4).size(), std::size_t{1});
        CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{key, {"@4"}}}}}).findAll(chorale, 3).size(), std::size_t{1});
    }
}

TEST_CASE(matcher_duration_split_ignores_natural_signs) {
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "4C\t4G\t4e\t4ccn\n"
        "4D\t4A\t4f\t4cc\n"
        "2E\t2B\t2g\t2dd\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "natural-sign-split-note-test");
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};
    auto matches = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"cc"}}, {"duration", {"2"}}}}}, splitOptions).findAll(chorale, 4);
    REQUIRE(matches.size() == 1u);
    CHECK_EQ(matches[0].startPosition, 0);
    CHECK_EQ(matches[0].endPosition, 1);
}

TEST_CASE(matcher_kern_rest_value_matches_any_rest_regardless_of_decoration) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    // Position 15 is a full-measure rest: "4r" in bass/soprano, "4ry" in tenor/alto -- the
    // trailing "y" (an editorial/invisible marker) doesn't stop it from being a rest.
    AttributeMatcher restOnly("kern", {PatternPosition{.keys = {{"kern", {"r"}}}}});
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto matches = restOnly.findAll(chorale, voice);
        bool foundPosition15 = std::any_of(matches.begin(), matches.end(),
                                        [](const auto& m) { return m.startPosition == 15; });
        CHECK(foundPosition15);
    }
}

TEST_CASE(matcher_kern_rhythm_and_rest_combine_in_one_value) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    // "4r" requires a quarter rest specifically -- narrower than "4" (any quarter note or
    // rest) or "r" (any rest, any rhythm) alone.
    AttributeMatcher rhythmAndRest("kern", {PatternPosition{.keys = {{"kern", {"4r"}}}}});
    AttributeMatcher rhythmOnly("kern", {PatternPosition{.keys = {{"kern", {"4"}}}}});
    AttributeMatcher restOnly("kern", {PatternPosition{.keys = {{"kern", {"r"}}}}});
    auto combinedMatches = rhythmAndRest.findAll(chorale, 1);
    CHECK(!combinedMatches.empty());
    CHECK(combinedMatches.size() < rhythmOnly.findAll(chorale, 1).size());
    CHECK(combinedMatches.size() <= restOnly.findAll(chorale, 1).size());
    bool foundPosition15 = std::any_of(combinedMatches.begin(), combinedMatches.end(),
                                    [](const auto& m) { return m.startPosition == 15; });
    CHECK(foundPosition15);
}

TEST_CASE(matcher_kern_rest_value_never_overlaps_a_pitch_value) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    AttributeMatcher restOnly("kern", {PatternPosition{.keys = {{"kern", {"r"}}}}});
    AttributeMatcher pitchOnly("kern", {PatternPosition{.keys = {{"kern", {"g"}}}}});
    auto restMatches = restOnly.findAll(chorale, 4);
    auto pitchMatches = pitchOnly.findAll(chorale, 4);
    CHECK(!restMatches.empty());
    CHECK(!pitchMatches.empty());
    for (const auto& m : restMatches) {
        bool overlap = std::any_of(pitchMatches.begin(), pitchMatches.end(),
                                    [&](const auto& other) { return other.startPosition == m.startPosition; });
        CHECK(!overlap);
    }
}

// The lines of every match, to compare what two matchers find.
std::vector<int> matchedLines(const AttributeMatcher& matcher, const HumdrumChorale& chorale, std::size_t voice) {
    std::vector<int> lines;
    for (const auto& m : matcher.findAll(chorale, voice)) lines.push_back(m.startLineNumber);
    return lines;
}

TEST_CASE(matcher_kern_accidental_alone_matches_every_pitch_letter_spelled_with_it) {
    // chor009 is in G major and modulates, so it has sharps on several letters; chor008 (f dorian)
    // has flats on several letters. An accidental alone finds the same notes as every pitch
    // letter spelled with it, in any register.
    MatcherOptions ignoreOctave{.kernIgnoreOctave = true};
    struct Case { const char* chorale; std::string accidental; };
    for (const Case& c : {Case{"chor009", "#"}, Case{"chor008", "-"}}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(c.chorale));
        std::vector<PatternValue> spelled;
        for (const char* letter : {"C", "D", "E", "F", "G", "A", "B"}) spelled.push_back(letter + c.accidental);
        AttributeMatcher accidentalAlone("kern", {PatternPosition{.keys = {{"kern", {c.accidental}}}}});
        AttributeMatcher everyLetter("kern", {PatternPosition{.keys = {{"kern", spelled}}}}, ignoreOctave);
        for (std::size_t voice = 1; voice <= 4; ++voice) {
            auto lines = matchedLines(accidentalAlone, chorale, voice);
            CHECK(!lines.empty());
            CHECK(lines == matchedLines(everyLetter, chorale, voice));
        }
    }
}

TEST_CASE(matcher_kern_accidental_alone_tells_a_double_sharp_from_a_sharp) {
    // Measures 12 and 13 of chor278 (E major): the alto has f## on line 10, the bass F## on line 13.
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*k[f#c#g#d#]\t*k[f#c#g#d#]\t*k[f#c#g#d#]\t*k[f#c#g#d#]\n"
        "*E:\t*E:\t*E:\t*E:\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=12\t=12\t=12\t=12\n"
        "2E;\t2G#;\t2B;\t2e;\n"
        "4C#\t8c#L\t4g#\t4ee\n"
        ".\t8BJ\t.\t.\n"
        "4D#\t4A#\t4f##\t4dd#\n"
        "=13\t=13\t=13\t=13\n"
        "8E#L\t4G#\t4g#\t4cc#\n"
        "8F##J\t.\t.\t.\n"
        "4G#\t4d#\t8g#L\t4b\n"
        ".\t.\t8f#XJ\t.\n"
        "8C#L\t4c#\t4enX\t4a\n"
        "8D#J\t.\t.\t.\n"
        "4E\t4B\t4e\t4g#\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "chor278-excerpt");
    auto lines = [&](const std::string& value, std::size_t voice) {
        return matchedLines(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {value}}}}}), chorale, voice);
    };
    CHECK(lines("##", 1) == std::vector<int>{13});
    CHECK(lines("##", 3) == std::vector<int>{10});
    CHECK(lines("##", 2).empty());
    CHECK(lines("##", 4).empty());
    // A double sharp is no sharp, and the other way round.
    CHECK(lines("#", 1) == (std::vector<int>{8, 10, 12, 14, 16, 17}));
    CHECK(lines("#", 3) == (std::vector<int>{8, 12, 14, 15}));
    // Rhythm and fermata combine with an accidental alone the way they do with a pitch.
    CHECK(lines("8##", 1) == std::vector<int>{13});
    CHECK(lines("4##", 1).empty());
    CHECK(lines("#;", 2) == std::vector<int>{7});
    CHECK(lines("#;", 1).empty());
    // A natural alters nothing, and a mixed run alters nothing as a whole: neither is an
    // accidental to search for, so both fall back to the literal comparison and find nothing.
    CHECK(lines("n", 3).empty());
    CHECK(lines("#-", 3).empty());
}

TEST_CASE(matcher_deg_alteration_alone_matches_every_degree_altered_by_as_much) {
    // chor009 modulates between G, D, a and e and so has raised degrees; chor008 (f dorian) has
    // lowered ones. An alteration alone finds the same notes as every degree with it.
    struct Case { const char* chorale; std::string alteration; };
    for (const Case& c : {Case{"chor009", "+"}, Case{"chor008", "-"}}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(c.chorale));
        std::vector<PatternValue> altered;
        for (const char* degree : {"1", "2", "3", "4", "5", "6", "7"}) altered.push_back(degree + c.alteration);
        AttributeMatcher alterationAlone("deg", {PatternPosition{.keys = {{"deg", {c.alteration}}}}});
        AttributeMatcher everyDegree("deg", {PatternPosition{.keys = {{"deg", altered}}}});
        bool foundAny = false;
        for (std::size_t voice = 1; voice <= 4; ++voice) {
            auto lines = matchedLines(alterationAlone, chorale, voice);
            foundAny = foundAny || !lines.empty();
            CHECK(lines == matchedLines(everyDegree, chorale, voice));
        }
        CHECK(foundAny);
    }
}

TEST_CASE(matcher_deg_raised_alone_finds_raised_sevenths_but_no_doubly_raised_degree) {
    // chor009 modulates to a and e minor, whose leading tones are raised 7ths against the natural
    // minor scale Tool_deg reckons by: "+" finds them, and a single "+" no "++".
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    AttributeMatcher raised("deg", {PatternPosition{.keys = {{"deg", {"+"}}}}});
    AttributeMatcher raisedSeventh("deg", {PatternPosition{.keys = {{"deg", {"7+"}}}}});
    AttributeMatcher doublyRaised("deg", {PatternPosition{.keys = {{"deg", {"++"}}}}});
    bool foundLeadingTone = false;
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto raisedLines = matchedLines(raised, chorale, voice);
        for (int line : matchedLines(raisedSeventh, chorale, voice)) {
            foundLeadingTone = true;
            CHECK(std::find(raisedLines.begin(), raisedLines.end(), line) != raisedLines.end());
        }
        for (int line : matchedLines(doublyRaised, chorale, voice)) {
            CHECK(std::find(raisedLines.begin(), raisedLines.end(), line) == raisedLines.end());
        }
    }
    CHECK(foundLeadingTone);
}

TEST_CASE(matcher_deg_alteration_alone_does_not_match_a_rest) {
    // chor006 has a full-measure rest at position 15 in every voice.
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    for (const std::string& alteration : {"+", "-"}) {
        for (std::size_t voice = 1; voice <= 4; ++voice) {
            for (const auto& m : AttributeMatcher("deg", {PatternPosition{.keys = {{"deg", {alteration}}}}}).findAll(chorale, voice)) {
                CHECK(m.startPosition != 15);
            }
        }
    }
}

TEST_CASE(matcher_kern_fermata_only_value_does_not_match_a_rest) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    // Fermatas fall on real notes in this piece (lines 30, 41, 58, 68); the "4r"/"4ry"
    // rests at line 42 have none.
    AttributeMatcher fermataOnly("kern", {PatternPosition{.keys = {{"kern", {";"}}}}});
    auto matches = fermataOnly.findAll(chorale, 1);
    CHECK(!matches.empty());
    bool foundPosition15 = std::any_of(matches.begin(), matches.end(),
                                    [](const auto& m) { return m.startPosition == 15; });
    CHECK(!foundPosition15);
}

TEST_CASE(matcher_duration_pattern_accepts_an_or_list_of_values) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher quarterOnly("kern", {PatternPosition{.keys = {{"duration", {"4"}}}}});
    AttributeMatcher quarterOrEighth("kern", {PatternPosition{.keys = {{"duration", {"4", "8"}}}}});
    auto quarterCount = quarterOnly.findAll(chorale, 1).size();
    auto eitherCount = quarterOrEighth.findAll(chorale, 1).size();
    CHECK(eitherCount > 0);
    CHECK(eitherCount >= quarterCount); // OR-list can only match more, never fewer
}

TEST_CASE(matcher_matches_fermata_key) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"fermata", {"true"}}}}});
    auto matches = matcher.findAll(chorale, 1);
    CHECK_EQ(matches.size(), std::size_t{6}); // one per phrase ending
    for (const auto& m : matches) CHECK_EQ(m.startLineNumber, m.endLineNumber);
}

TEST_CASE(matcher_wildcard_matches_every_onset_in_the_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher wildcard("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}});
    AttributeMatcher unfiltered("kern", {PatternPosition{}});
    auto wildcardCount = wildcard.findAll(chorale, 1).size();
    auto unfilteredCount = unfiltered.findAll(chorale, 1).size();
    CHECK(wildcardCount > 0);
    CHECK_EQ(wildcardCount, unfilteredCount);
}

TEST_CASE(matcher_looks_up_a_different_feature_spine) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Scale degree "1" (tonic) in the bass -- looked up via **deg, a
    // separate spine from the **kern the matcher is driven off of.
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"deg", {"1"}}}}});
    auto matches = matcher.findAll(chorale, 1);
    CHECK(matches.size() > 1);
}

TEST_CASE(matcher_two_position_pattern_finds_a_real_fermata_cadence) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // A fermata-marked bass note followed immediately by the next onset:
    // 5 of the 6 fermatas qualify -- the 6th is the piece's final note, so
    // there's no following onset for a 2-position window to end on.
    std::vector<PatternPosition> pattern = {
        PatternPosition{.keys = {{"fermata", {"true"}}}},
        PatternPosition{.keys = {{"kern", {"*"}}}},
    };
    AttributeMatcher matcher("kern", pattern);
    auto matches = matcher.findAll(chorale, 1);
    CHECK_EQ(matches.size(), std::size_t{5});
    for (const auto& m : matches) CHECK(m.endLineNumber > m.startLineNumber);
}

TEST_CASE(matcher_distinguishes_voices_by_literal_token) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"kern", {"4G"}}}}});
    auto bassMatches = matcher.findAll(chorale, 1);
    auto tenorMatches = matcher.findAll(chorale, 2);
    auto hasOnsetAtStart = [](const auto& matches) {
        return std::any_of(matches.begin(), matches.end(),
                            [](const auto& m) { return m.startPosition == 0; });
    };
    CHECK(hasOnsetAtStart(bassMatches));
    CHECK(!hasOnsetAtStart(tenorMatches));
}

TEST_CASE(matcher_pattern_position_referencing_an_unknown_feature_matches_nothing) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"nonexistentfeature", {"anything"}}}}});
    CHECK(matcher.findAll(chorale, 1).empty());
}

TEST_CASE(matcher_returns_empty_for_an_unknown_driving_feature) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("nonexistentfeature", {PatternPosition{.keys = {{"kern", {"*"}}}}});
    CHECK(matcher.findAll(chorale, 1).empty());
}

TEST_CASE(matcher_returns_empty_when_the_pattern_is_longer_than_the_voice_has_onsets) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    std::vector<PatternPosition> pattern(1000, PatternPosition{.keys = {{"kern", {"*"}}}});
    AttributeMatcher matcher("kern", pattern);
    CHECK(matcher.findAll(chorale, 1).empty());
}

TEST_CASE(matcher_mint_start_at_previous_token_shifts_the_same_whichever_feature_is_walked) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // kern, deg, mint and metweight have the same onsets, so they shift to the same note.
    std::vector<PatternPosition> pattern = {PatternPosition{.keys = {{"mint", {"-2"}}}}, PatternPosition{.keys = {{"mint", {"-2"}}}}};
    MatcherOptions shift{.mintStartAtPreviousToken = true};
    auto starts = [&](const char* feature, std::size_t voice) {
        std::vector<std::size_t> lines;
        for (const auto& m : AttributeMatcher(feature, pattern, shift).findAll(chorale, voice)) lines.push_back(m.startLineNumber);
        return lines;
    };

    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto byMint = starts("mint", voice);
        for (const char* feature : {"kern", "deg", "metweight"}) CHECK(starts(feature, voice) == byMint);
    }
    // Without the option a kern walk starts one note later.
    auto unshifted = AttributeMatcher("kern", pattern).findAll(chorale, 4);
    auto shifted = AttributeMatcher("kern", pattern, shift).findAll(chorale, 4);
    REQUIRE(!unshifted.empty());
    REQUIRE(shifted.size() == unshifted.size());
    CHECK(shifted[0].startLineNumber < unshifted[0].startLineNumber);
}

TEST_CASE(matcher_mint_start_at_previous_token_shifts_every_start_back_by_one_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Positions left empty rather than an explicit {"mint": "*"} -- position 0 pinning
    // the driving feature (wildcard or not) is exactly the escape hatch that disables
    // the shift, which would make this test check nothing.
    std::vector<PatternPosition> pattern = {PatternPosition{}, PatternPosition{}};
    AttributeMatcher withoutShift("mint", pattern);
    MatcherOptions withShiftOptions{.mintStartAtPreviousToken = true};
    AttributeMatcher withShift("mint", pattern, withShiftOptions);

    auto unshifted = withoutShift.findAll(chorale, 4);
    auto shifted = withShift.findAll(chorale, 4);

    // A wildcard-only 2-position pattern matches every consecutive onset pair, so
    // both matchers produce one match per window, in the same order.
    REQUIRE(unshifted.size() > 1u);
    REQUIRE(shifted.size() == unshifted.size());

    // The very first window has nothing earlier to shift to.
    CHECK_EQ(shifted[0].startLineNumber, unshifted[0].startLineNumber);

    // Every later window's shifted start lands exactly on the previous window's
    // (unshifted) start -- that's what "one onset earlier" means for a sliding window.
    for (std::size_t i = 1; i < shifted.size(); ++i) {
        CHECK_EQ(shifted[i].startLineNumber, unshifted[i - 1].startLineNumber);
        CHECK_EQ(shifted[i].endLineNumber, unshifted[i].endLineNumber); // end is never touched
    }
}

TEST_CASE(matcher_mint_start_at_previous_token_is_a_noop_after_an_explicit_wildcard) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The pattern's own first position already pins the driving feature (even though,
    // as a wildcard, it accepts any value) -- that position's onset is the intended
    // start already, so the flag must not shift past it.
    std::vector<PatternPosition> pattern = {
        PatternPosition{.keys = {{"mint", {"*"}}}},
        PatternPosition{.keys = {{"mint", {"*"}}}},
        PatternPosition{.keys = {{"mint", {"*"}}}},
    };
    AttributeMatcher withoutFlag("mint", pattern);
    MatcherOptions withFlagOptions{.mintStartAtPreviousToken = true};
    AttributeMatcher withFlag("mint", pattern, withFlagOptions);

    auto without = withoutFlag.findAll(chorale, 4);
    auto with = withFlag.findAll(chorale, 4);

    REQUIRE(!without.empty());
    REQUIRE(with.size() == without.size());
    for (std::size_t i = 0; i < with.size(); ++i) {
        CHECK_EQ(with[i].startLineNumber, without[i].startLineNumber);
    }
}

TEST_CASE(matcher_mint_pattern_can_omit_quality_to_match_any_quality) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher exact("mint", {PatternPosition{.keys = {{"mint", {"+M2"}}}}});
    AttributeMatcher directionOnly("mint", {PatternPosition{.keys = {{"mint", {"+2"}}}}});

    auto exactMatches = exact.findAll(chorale, 4);
    auto directionOnlyMatches = directionOnly.findAll(chorale, 4);

    REQUIRE(!exactMatches.empty());
    // Every exact "+M2" match must also satisfy the quality-agnostic "+2".
    for (const auto& m : exactMatches) {
        bool found = std::any_of(directionOnlyMatches.begin(), directionOnlyMatches.end(),
                                  [&](const auto& d) { return d.startLineNumber == m.startLineNumber; });
        CHECK(found);
    }
    CHECK(directionOnlyMatches.size() >= exactMatches.size());
}

TEST_CASE(matcher_mint_pattern_can_omit_sign_and_quality_to_match_any_direction) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher ascending("mint", {PatternPosition{.keys = {{"mint", {"+2"}}}}});
    AttributeMatcher descending("mint", {PatternPosition{.keys = {{"mint", {"-2"}}}}});
    AttributeMatcher either("mint", {PatternPosition{.keys = {{"mint", {"2"}}}}});

    auto ascendingMatches = ascending.findAll(chorale, 4);
    auto descendingMatches = descending.findAll(chorale, 4);
    auto eitherMatches = either.findAll(chorale, 4);

    REQUIRE(!ascendingMatches.empty());
    REQUIRE(!descendingMatches.empty());
    CHECK_EQ(eitherMatches.size(), ascendingMatches.size() + descendingMatches.size());
}

TEST_CASE(matcher_mint_pattern_can_omit_quality_and_number_to_match_any_interval_in_that_direction) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher up("mint", {PatternPosition{.keys = {{"mint", {"+"}}}}});
    AttributeMatcher down("mint", {PatternPosition{.keys = {{"mint", {"-"}}}}});
    AttributeMatcher upSecond("mint", {PatternPosition{.keys = {{"mint", {"+2"}}}}});
    AttributeMatcher downThird("mint", {PatternPosition{.keys = {{"mint", {"-3"}}}}});

    auto upMatches = up.findAll(chorale, 4);
    auto downMatches = down.findAll(chorale, 4);
    auto upSecondMatches = upSecond.findAll(chorale, 4);
    auto downThirdMatches = downThird.findAll(chorale, 4);

    REQUIRE(!upMatches.empty());
    REQUIRE(!downMatches.empty());
    REQUIRE(!upSecondMatches.empty());
    REQUIRE(!downThirdMatches.empty());

    // Every specific-interval match in a given direction must also satisfy the
    // direction-only, any-interval-size, any-quality pattern for that same direction.
    for (const auto& m : upSecondMatches) {
        bool found = std::any_of(upMatches.begin(), upMatches.end(),
                                  [&](const auto& u) { return u.startLineNumber == m.startLineNumber; });
        CHECK(found);
    }
    for (const auto& m : downThirdMatches) {
        bool found = std::any_of(downMatches.begin(), downMatches.end(),
                                  [&](const auto& d) { return d.startLineNumber == m.startLineNumber; });
        CHECK(found);
    }
    CHECK(upMatches.size() >= upSecondMatches.size());
    CHECK(downMatches.size() >= downThirdMatches.size());

    // "+" and "-" never overlap -- no onset is both ascending and descending at once.
    for (const auto& m : upMatches) {
        bool alsoDown = std::any_of(downMatches.begin(), downMatches.end(),
                                     [&](const auto& d) { return d.startLineNumber == m.startLineNumber; });
        CHECK(!alsoDown);
    }
}

TEST_CASE(matcher_mint_pattern_mixes_partial_and_exact_values_across_positions) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    std::vector<PatternPosition> pattern = {
        PatternPosition{.keys = {{"mint", {"+2"}}}},
        PatternPosition{.keys = {{"mint", {"+M2"}}}},
    };
    AttributeMatcher matcher("mint", pattern);
    CHECK(!matcher.findAll(chorale, 4).empty());
}

TEST_CASE(matcher_mint_does_not_match_complementary_intervals_by_default) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher fifthDown("mint", {PatternPosition{.keys = {{"mint", {"-5"}}}}});
    AttributeMatcher fourthUp("mint", {PatternPosition{.keys = {{"mint", {"+4"}}}}});

    auto fifthDownMatches = fifthDown.findAll(chorale, 1);
    auto fourthUpMatches = fourthUp.findAll(chorale, 1);

    REQUIRE(!fifthDownMatches.empty());
    REQUIRE(!fourthUpMatches.empty());
    // Without the option the two are strictly separate result sets -- no onset is in both.
    for (const auto& m : fifthDownMatches) {
        bool alsoFourthUp = std::any_of(fourthUpMatches.begin(), fourthUpMatches.end(),
                                         [&](const auto& other) { return other.startLineNumber == m.startLineNumber; });
        CHECK(!alsoFourthUp);
    }
}

TEST_CASE(matcher_mint_allow_interval_complementation_also_matches_the_complementary_interval) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher fifthDown("mint", {PatternPosition{.keys = {{"mint", {"-5"}}}}});
    AttributeMatcher fourthUp("mint", {PatternPosition{.keys = {{"mint", {"+4"}}}}});
    MatcherOptions complementFifths{.mintAllowIntervalComplementation = {"5"}};
    AttributeMatcher fifthDownOrItsComplement("mint", {PatternPosition{.keys = {{"mint", {"-5"}}}}}, complementFifths);

    auto fifthDownMatches = fifthDown.findAll(chorale, 1);
    auto fourthUpMatches = fourthUp.findAll(chorale, 1);
    auto complementedMatches = fifthDownOrItsComplement.findAll(chorale, 1);

    REQUIRE(!fifthDownMatches.empty());
    REQUIRE(!fourthUpMatches.empty());
    CHECK_EQ(complementedMatches.size(), fifthDownMatches.size() + fourthUpMatches.size());
    for (const auto& m : fourthUpMatches) {
        bool found = std::any_of(complementedMatches.begin(), complementedMatches.end(),
                                  [&](const auto& c) { return c.startLineNumber == m.startLineNumber; });
        CHECK(found);
    }
}

TEST_CASE(matcher_mint_allow_interval_complementation_inverts_the_quality_too) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // A major 2nd up complements to a *minor* 7th down, not a major one.
    AttributeMatcher majorSecondUp("mint", {PatternPosition{.keys = {{"mint", {"+M2"}}}}});
    AttributeMatcher minorSeventhDown("mint", {PatternPosition{.keys = {{"mint", {"-m7"}}}}});
    AttributeMatcher majorSeventhDown("mint", {PatternPosition{.keys = {{"mint", {"-M7"}}}}});
    MatcherOptions complementedOptions{.mintAllowIntervalComplementation = {"2"}};
    AttributeMatcher complemented("mint", {PatternPosition{.keys = {{"mint", {"+M2"}}}}}, complementedOptions);

    auto majorSecondUpMatches = majorSecondUp.findAll(chorale, 1);
    auto minorSeventhDownMatches = minorSeventhDown.findAll(chorale, 1);
    auto complementedMatches = complemented.findAll(chorale, 1);

    REQUIRE(!majorSecondUpMatches.empty());
    REQUIRE(!minorSeventhDownMatches.empty());
    CHECK(majorSeventhDown.findAll(chorale, 1).empty()); // nothing a wrong inversion could pick up
    CHECK_EQ(complementedMatches.size(), majorSecondUpMatches.size() + minorSeventhDownMatches.size());
}

TEST_CASE(matcher_mint_allow_interval_complementation_only_opts_in_the_listed_numbers) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher fifthDown("mint", {PatternPosition{.keys = {{"mint", {"-5"}}}}});
    // The number as written in the pattern is what opts in, so a pattern of "-5" is untouched
    // by a list of {"4"} -- that one opts in patterns written as a 4th instead.
    MatcherOptions listedFourOptions{.mintAllowIntervalComplementation = {"4"}};
    AttributeMatcher listedFour("mint", {PatternPosition{.keys = {{"mint", {"-5"}}}}}, listedFourOptions);
    MatcherOptions listedThreeAndFiveOptions{.mintAllowIntervalComplementation = {"3", "5"}};
    AttributeMatcher listedThreeAndFive("mint", {PatternPosition{.keys = {{"mint", {"-5"}}}}}, listedThreeAndFiveOptions);

    auto fifthDownMatches = fifthDown.findAll(chorale, 1);
    auto listedFourMatches = listedFour.findAll(chorale, 1);
    auto listedThreeAndFiveMatches = listedThreeAndFive.findAll(chorale, 1);

    REQUIRE(!fifthDownMatches.empty());
    CHECK_EQ(listedFourMatches.size(), fifthDownMatches.size());
    CHECK(listedThreeAndFiveMatches.size() > fifthDownMatches.size()); // "5" is in the list here
}

TEST_CASE(matcher_mint_allow_interval_complementation_wildcard_opts_in_every_number) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    MatcherOptions listedFiveOptions{.mintAllowIntervalComplementation = {"5"}};
    AttributeMatcher listedFive("mint", {PatternPosition{.keys = {{"mint", {"-P5"}}}}}, listedFiveOptions);
    MatcherOptions wildcardOptions{.mintAllowIntervalComplementation = {"*"}};
    AttributeMatcher wildcard("mint", {PatternPosition{.keys = {{"mint", {"-P5"}}}}}, wildcardOptions);

    auto listedFiveMatches = listedFive.findAll(chorale, 1);
    auto wildcardMatches = wildcard.findAll(chorale, 1);

    REQUIRE(!listedFiveMatches.empty());
    CHECK_EQ(wildcardMatches.size(), listedFiveMatches.size());
}

TEST_CASE(matcher_mint_allow_interval_complementation_ignores_values_without_an_interval_number) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // "+" pins down a direction but no interval size, so there's nothing to complement --
    // complementing it would otherwise quietly turn it into "any motion at all".
    AttributeMatcher up("mint", {PatternPosition{.keys = {{"mint", {"+"}}}}});
    MatcherOptions complementEverything{.mintAllowIntervalComplementation = {"*"}};
    AttributeMatcher upWithComplementation("mint", {PatternPosition{.keys = {{"mint", {"+"}}}}}, complementEverything);

    auto upMatches = up.findAll(chorale, 1);
    auto upWithComplementationMatches = upWithComplementation.findAll(chorale, 1);

    REQUIRE(!upMatches.empty());
    CHECK_EQ(upWithComplementationMatches.size(), upMatches.size());
}

TEST_CASE(matcher_mint_allow_interval_complementation_applies_to_a_cross_referenced_mint_key) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Driven by kern, with mint only checked alongside it: the option is about the "mint" key,
    // not about mint being the driving feature.
    AttributeMatcher plain("kern", {PatternPosition{.keys = {{"mint", {"-5"}}}}});
    MatcherOptions complementedOptions{.mintAllowIntervalComplementation = {"5"}};
    AttributeMatcher complemented("kern", {PatternPosition{.keys = {{"mint", {"-5"}}}}}, complementedOptions);

    auto plainMatches = plain.findAll(chorale, 1);
    auto complementedMatches = complemented.findAll(chorale, 1);

    REQUIRE(!plainMatches.empty());
    CHECK(complementedMatches.size() > plainMatches.size());
}

TEST_CASE(matcher_mint_allow_interval_complementation_composes_with_negation) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Negation still flips the whole position's result, so the negated set is the complement
    // (in the set sense) of the positive one, over the same total onset count.
    AttributeMatcher total("mint", {PatternPosition{}});
    MatcherOptions positiveOptions{.mintAllowIntervalComplementation = {"5"}};
    AttributeMatcher positive("mint", {PatternPosition{.keys = {{"mint", {"-5"}}}}}, positiveOptions);
    MatcherOptions negatedOptions{.mintAllowIntervalComplementation = {"5"}};
    AttributeMatcher negated("mint", {PatternPosition{.keys = {{"!mint", {"-5"}}}}}, negatedOptions);

    auto totalMatches = total.findAll(chorale, 1);
    auto positiveMatches = positive.findAll(chorale, 1);
    auto negatedMatches = negated.findAll(chorale, 1);

    REQUIRE(!positiveMatches.empty());
    CHECK_EQ(positiveMatches.size() + negatedMatches.size(), totalMatches.size());
}

TEST_CASE(matcher_fb_as_driving_feature_gives_identical_matches_for_every_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("fb", {PatternPosition{}});
    auto bass = matcher.findAll(chorale, 1);
    auto tenor = matcher.findAll(chorale, 2);
    auto alto = matcher.findAll(chorale, 3);
    auto soprano = matcher.findAll(chorale, 4);

    REQUIRE(!bass.empty());
    REQUIRE(tenor.size() == bass.size());
    REQUIRE(alto.size() == bass.size());
    REQUIRE(soprano.size() == bass.size());
    for (std::size_t i = 0; i < bass.size(); ++i) {
        CHECK_EQ(tenor[i].startLineNumber, bass[i].startLineNumber);
        CHECK_EQ(alto[i].startLineNumber, bass[i].startLineNumber);
        CHECK_EQ(soprano[i].startLineNumber, bass[i].startLineNumber);
    }
}

TEST_CASE(matcher_fb_as_cross_referenced_key_resolves_the_same_regardless_of_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Driving off kern in voice 4, constrained on a literal (non-wildcard) fb value so the
    // cross-spine lookup actually runs. fb's only spine is index 1 (bass); without voice
    // remapping, chorale.spine("fb", 4) would be out of range and this would fail.
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"fb", {"P5 M3"}}}}});
    CHECK(!matcher.findAll(chorale, 4).empty());
}

// fb pattern values can omit quality per figure, and can list several figures that
// must all be present in the chord -- checked structurally (superset relationships),
// exact real-music results live in test_fixture_results.cpp.

TEST_CASE(matcher_fb_pattern_can_omit_quality_on_one_figure_but_not_another) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher exact("fb", {PatternPosition{.keys = {{"fb", {"m6 m3"}}}}});
    AttributeMatcher mixed("fb", {PatternPosition{.keys = {{"fb", {"6 m3"}}}}}); // 6th free, 3rd pinned
    AttributeMatcher any("fb", {PatternPosition{.keys = {{"fb", {"6 3"}}}}}); // both free

    auto exactMatches = exact.findAll(chorale, 1);
    auto mixedMatches = mixed.findAll(chorale, 1);
    auto anyMatches = any.findAll(chorale, 1);

    REQUIRE(!exactMatches.empty());
    // Every exact "m6 m3" match must also satisfy the looser patterns.
    for (const auto& m : exactMatches) {
        auto hasLine = [&](const auto& matches) {
            return std::any_of(matches.begin(), matches.end(),
                                [&](const auto& x) { return x.startPosition == m.startPosition; });
        };
        CHECK(hasLine(mixedMatches));
        CHECK(hasLine(anyMatches));
    }
    CHECK(mixedMatches.size() >= exactMatches.size());
    CHECK(anyMatches.size() >= mixedMatches.size());
}

TEST_CASE(matcher_fb_pattern_requires_every_listed_figure_present_in_the_chord) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher sixOnly("fb", {PatternPosition{.keys = {{"fb", {"6"}}}}});
    AttributeMatcher sixAndThree("fb", {PatternPosition{.keys = {{"fb", {"6 3"}}}}});

    auto sixOnlyMatches = sixOnly.findAll(chorale, 1);
    auto sixAndThreeMatches = sixAndThree.findAll(chorale, 1);

    REQUIRE(!sixOnlyMatches.empty());
    // Requiring an additional figure can only narrow the result set, never widen it.
    CHECK(sixAndThreeMatches.size() <= sixOnlyMatches.size());
    for (const auto& m : sixAndThreeMatches) {
        bool alsoInSixOnly = std::any_of(sixOnlyMatches.begin(), sixOnlyMatches.end(),
                                          [&](const auto& x) { return x.startLineNumber == m.startLineNumber; });
        CHECK(alsoInSixOnly);
    }
}

TEST_CASE(matcher_kern_ignore_octave_matches_every_register_of_a_pitch_class) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Soprano's G-pitch-class notes are all written lowercase ("g"); plain "G" (uppercase,
    // a different register) matches none of them without the flag.
    AttributeMatcher upperCaseOnly("kern", {PatternPosition{.keys = {{"kern", {"G"}}}}});
    AttributeMatcher lowerCaseOnly("kern", {PatternPosition{.keys = {{"kern", {"g"}}}}});
    MatcherOptions ignoreOctave{.kernIgnoreOctave = true};
    AttributeMatcher upperCaseIgnoringOctave("kern", {PatternPosition{.keys = {{"kern", {"G"}}}}}, ignoreOctave);

    auto upperCaseMatches = upperCaseOnly.findAll(chorale, 4);
    auto lowerCaseMatches = lowerCaseOnly.findAll(chorale, 4);
    auto ignoringOctaveMatches = upperCaseIgnoringOctave.findAll(chorale, 4);

    CHECK(upperCaseMatches.empty());
    REQUIRE(!lowerCaseMatches.empty());
    REQUIRE(ignoringOctaveMatches.size() == lowerCaseMatches.size());
    for (std::size_t i = 0; i < ignoringOctaveMatches.size(); ++i) {
        CHECK_EQ(ignoringOctaveMatches[i].startLineNumber, lowerCaseMatches[i].startLineNumber);
    }
}

TEST_CASE(matcher_kern_ignore_octave_still_honors_rhythm_and_fermata_in_the_same_value) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // "4D;" (bass, position 7) is a quarter-note D with a fermata -- ignoring octave must
    // still require the rhythm and fermata components, just not the D's own register.
    MatcherOptions matcherOptions{.kernIgnoreOctave = true};
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"kern", {"4D;"}}}}}, matcherOptions);
    auto matches = matcher.findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK_EQ(matches.front().startPosition, 7);
}

TEST_CASE(matcher_kern_ignore_octave_does_not_conflate_rests_with_pitches) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    MatcherOptions restOnlyOptions{.kernIgnoreOctave = true};
    AttributeMatcher restOnly("kern", {PatternPosition{.keys = {{"kern", {"r"}}}}}, restOnlyOptions);
    MatcherOptions pitchOnlyOptions{.kernIgnoreOctave = true};
    AttributeMatcher pitchOnly("kern", {PatternPosition{.keys = {{"kern", {"g"}}}}}, pitchOnlyOptions);
    auto restMatches = restOnly.findAll(chorale, 4);
    auto pitchMatches = pitchOnly.findAll(chorale, 4);
    CHECK(!restMatches.empty());
    CHECK(!pitchMatches.empty());
    for (const auto& m : restMatches) {
        bool overlap = std::any_of(pitchMatches.begin(), pitchMatches.end(),
                                    [&](const auto& other) { return other.startPosition == m.startPosition; });
        CHECK(!overlap);
    }
}

TEST_CASE(matcher_fb_compare_exact_chord_rejects_chords_with_extra_figures) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher permissive("fb", {PatternPosition{.keys = {{"fb", {"6 3"}}}}});
    MatcherOptions exactOptions{.fbCompareExactChord = true};
    AttributeMatcher exact("fb", {PatternPosition{.keys = {{"fb", {"6 3"}}}}}, exactOptions);

    auto permissiveMatches = permissive.findAll(chorale, 1);
    auto exactMatches = exact.findAll(chorale, 1);

    REQUIRE(!permissiveMatches.empty());
    // Exact-chord matching can only narrow the permissive (default) result set.
    CHECK(exactMatches.size() <= permissiveMatches.size());
    for (const auto& m : exactMatches) {
        bool alsoInPermissive = std::any_of(permissiveMatches.begin(), permissiveMatches.end(),
                                             [&](const auto& x) { return x.startLineNumber == m.startLineNumber; });
        CHECK(alsoInPermissive);
    }
}

TEST_CASE(matcher_metweight_accepts_abbreviation_full_word_or_number_for_the_same_value) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher abbreviation("metweight", {PatternPosition{.keys = {{"metweight", {"s"}}}}});
    AttributeMatcher fullWord("metweight", {PatternPosition{.keys = {{"metweight", {"strong"}}}}});
    AttributeMatcher number("metweight", {PatternPosition{.keys = {{"metweight", {"1"}}}}});

    auto abbreviationMatches = abbreviation.findAll(chorale, 4);
    auto fullWordMatches = fullWord.findAll(chorale, 4);
    auto numberMatches = number.findAll(chorale, 4);

    REQUIRE(!abbreviationMatches.empty());
    REQUIRE(fullWordMatches.size() == abbreviationMatches.size());
    REQUIRE(numberMatches.size() == abbreviationMatches.size());
    for (std::size_t i = 0; i < abbreviationMatches.size(); ++i) {
        CHECK_EQ(fullWordMatches[i].startPosition, abbreviationMatches[i].startPosition);
        CHECK_EQ(numberMatches[i].startPosition, abbreviationMatches[i].startPosition);
    }
}

TEST_CASE(matcher_metweight_half_strong_also_accepts_its_full_word_and_number) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher abbreviation("metweight", {PatternPosition{.keys = {{"metweight", {"hs"}}}}});
    AttributeMatcher fullWord("metweight", {PatternPosition{.keys = {{"metweight", {"half-strong"}}}}});
    AttributeMatcher number("metweight", {PatternPosition{.keys = {{"metweight", {"2"}}}}});

    auto abbreviationMatches = abbreviation.findAll(chorale, 4);
    REQUIRE(!abbreviationMatches.empty());
    CHECK_EQ(fullWord.findAll(chorale, 4).size(), abbreviationMatches.size());
    CHECK_EQ(number.findAll(chorale, 4).size(), abbreviationMatches.size());
}

TEST_CASE(matcher_metweight_as_driving_feature_partitions_into_the_weight_classes) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher total("metweight", {PatternPosition{.keys = {{"metweight", {"*"}}}}});
    AttributeMatcher strong("metweight", {PatternPosition{.keys = {{"metweight", {"strong"}}}}});
    AttributeMatcher halfStrong("metweight", {PatternPosition{.keys = {{"metweight", {"half-strong"}}}}});
    AttributeMatcher weak("metweight", {PatternPosition{.keys = {{"metweight", {"weak"}}}}});
    AttributeMatcher unclassified("metweight", {PatternPosition{.keys = {{"metweight", {"unclassified"}}}}});

    auto totalCount = total.findAll(chorale, 4).size();
    REQUIRE(totalCount > 0u);
    CHECK_EQ(strong.findAll(chorale, 4).size() + halfStrong.findAll(chorale, 4).size() +
                 weak.findAll(chorale, 4).size() + unclassified.findAll(chorale, 4).size(),
             totalCount);
}

TEST_CASE(matcher_metweight_works_as_a_cross_referenced_key) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Driving off kern, constrained on a literal metweight value -- exercises the
    // cross-spine lookup path, not metweight as the driving feature.
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"metweight", {"strong"}}}}});
    CHECK(!matcher.findAll(chorale, 4).empty());
}

TEST_CASE(matcher_metweight_compare_negative_matches_with_positive) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher positive("metweight", {PatternPosition{.keys = {{"metweight", {"strong", "half-strong", "weak"}}}}});
    AttributeMatcher negative("metweight", {PatternPosition{.keys = {{"!metweight", {"unclassified"}}}}});

    auto positiveMatches = positive.findAll(chorale, 4);
    auto negativeMatches = negative.findAll(chorale, 4);
    REQUIRE(!positiveMatches.empty());
    CHECK_EQ(positiveMatches.size(), negativeMatches.size());
}

// A "!" prefix on a pattern key negates that whole position (De Morgan's over the
// OR-list) -- checked by partitioning: count("!key") + count("key") must equal the
// total onset count, for the plain, mint, and fb comparators alike.

TEST_CASE(matcher_negated_key_partitions_plain_comparator_matches) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher total("deg", {PatternPosition{}});
    AttributeMatcher positive("deg", {PatternPosition{.keys = {{"deg", {"3", "5"}}}}});
    AttributeMatcher negated("deg", {PatternPosition{.keys = {{"!deg", {"3", "5"}}}}});

    auto totalMatches = total.findAll(chorale, 1);
    auto positiveMatches = positive.findAll(chorale, 1);
    auto negatedMatches = negated.findAll(chorale, 1);

    REQUIRE(!totalMatches.empty());
    CHECK_EQ(positiveMatches.size() + negatedMatches.size(), totalMatches.size());

    // No overlap between the two partitions.
    for (const auto& m : negatedMatches) {
        bool alsoInPositive = std::any_of(positiveMatches.begin(), positiveMatches.end(),
                                           [&](const auto& x) { return x.startLineNumber == m.startLineNumber; });
        CHECK(!alsoInPositive);
    }
}

TEST_CASE(matcher_negated_key_partitions_mint_comparator_matches) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher total("mint", {PatternPosition{}});
    AttributeMatcher positive("mint", {PatternPosition{.keys = {{"mint", {"+2"}}}}});
    AttributeMatcher negated("mint", {PatternPosition{.keys = {{"!mint", {"+2"}}}}});

    auto totalMatches = total.findAll(chorale, 4);
    auto positiveMatches = positive.findAll(chorale, 4);
    auto negatedMatches = negated.findAll(chorale, 4);

    REQUIRE(!totalMatches.empty());
    CHECK_EQ(positiveMatches.size() + negatedMatches.size(), totalMatches.size());
}

TEST_CASE(matcher_negated_key_partitions_fb_comparator_matches) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher total("fb", {PatternPosition{}});
    AttributeMatcher positive("fb", {PatternPosition{.keys = {{"fb", {"6"}}}}});
    AttributeMatcher negated("fb", {PatternPosition{.keys = {{"!fb", {"6"}}}}});

    auto totalMatches = total.findAll(chorale, 1);
    auto positiveMatches = positive.findAll(chorale, 1);
    auto negatedMatches = negated.findAll(chorale, 1);

    REQUIRE(!totalMatches.empty());
    CHECK_EQ(positiveMatches.size() + negatedMatches.size(), totalMatches.size());
}

TEST_CASE(matcher_reports_the_onset_each_position_matched) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}},
                                      PatternPosition{.keys = {{"kern", {"*"}}}},
                                      PatternPosition{.keys = {{"kern", {"*"}}}}});
    const auto matches = matcher.findAll(chorale, 4);
    REQUIRE(!matches.empty());
    for (const auto& m : matches) {
        REQUIRE(m.positionOnsets.size() == 3u);
        CHECK_EQ(m.positionOnsets.front().line, m.startLineNumber);
        CHECK_EQ(m.positionOnsets.back().line, m.endLineNumber);
        CHECK(m.positionOnsets.front().position == m.startPosition);
        CHECK(m.positionOnsets.back().position == m.endPosition);
        CHECK(m.positionOnsets[0].line < m.positionOnsets[1].line);
        CHECK(m.positionOnsets[1].line < m.positionOnsets[2].line);
    }
}

TEST_CASE(matcher_hint_pair_as_driving_feature_gives_identical_matches_for_every_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("hint-14", {PatternPosition{}});
    auto bass = matcher.findAll(chorale, 1);
    auto tenor = matcher.findAll(chorale, 2);
    auto alto = matcher.findAll(chorale, 3);
    auto soprano = matcher.findAll(chorale, 4);

    REQUIRE(!bass.empty());
    REQUIRE(tenor.size() == bass.size());
    REQUIRE(alto.size() == bass.size());
    REQUIRE(soprano.size() == bass.size());
    for (std::size_t i = 0; i < bass.size(); ++i) {
        CHECK_EQ(tenor[i].startLineNumber, bass[i].startLineNumber);
        CHECK_EQ(alto[i].startLineNumber, bass[i].startLineNumber);
        CHECK_EQ(soprano[i].startLineNumber, bass[i].startLineNumber);
    }
}

TEST_CASE(matcher_hint_pair_as_cross_referenced_key_resolves_the_same_regardless_of_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"hint-14", {"P8"}}}}});
    CHECK(!matcher.findAll(chorale, 2).empty());
}

TEST_CASE(matcher_hint_pair_pattern_can_omit_quality_to_match_any_quality) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher major("hint-12", {PatternPosition{.keys = {{"hint-12", {"M3"}}}}});
    AttributeMatcher minor("hint-12", {PatternPosition{.keys = {{"hint-12", {"m3"}}}}});
    AttributeMatcher either("hint-12", {PatternPosition{.keys = {{"hint-12", {"3"}}}}});

    auto majorMatches = major.findAll(chorale, 1);
    auto minorMatches = minor.findAll(chorale, 1);
    auto eitherMatches = either.findAll(chorale, 1);

    REQUIRE(!majorMatches.empty());
    REQUIRE(!minorMatches.empty());
    CHECK_EQ(eitherMatches.size(), majorMatches.size() + minorMatches.size());
}

TEST_CASE(matcher_hint_pair_wildcard_key_matches_if_any_pair_satisfies) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher wildcard("kern", {PatternPosition{.keys = {{"hint-*4", {"M6"}}}}});
    AttributeMatcher tenorSoprano("kern", {PatternPosition{.keys = {{"hint-24", {"M6"}}}}});
    AttributeMatcher altoSoprano("kern", {PatternPosition{.keys = {{"hint-34", {"M6"}}}}});

    auto wildcardMatches = wildcard.findAll(chorale, 1);
    auto tenorSopranoMatches = tenorSoprano.findAll(chorale, 1);
    auto altoSopranoMatches = altoSoprano.findAll(chorale, 1);

    REQUIRE(!tenorSopranoMatches.empty());
    REQUIRE(!altoSopranoMatches.empty());
    for (const auto& m : tenorSopranoMatches) {
        bool found = std::any_of(wildcardMatches.begin(), wildcardMatches.end(),
                                  [&](const auto& x) { return x.startLineNumber == m.startLineNumber; });
        CHECK(found);
    }
    for (const auto& m : altoSopranoMatches) {
        bool found = std::any_of(wildcardMatches.begin(), wildcardMatches.end(),
                                  [&](const auto& x) { return x.startLineNumber == m.startLineNumber; });
        CHECK(found);
    }
}

TEST_CASE(matcher_hint_relative_key_resolves_to_the_concrete_pair_relative_to_the_walked_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher relative("kern", {PatternPosition{.keys = {{"hint-2", {"P5"}}}}});
    AttributeMatcher concrete("kern", {PatternPosition{.keys = {{"hint-23", {"P5"}}}}});

    auto relativeMatches = relative.findAll(chorale, 3);
    auto concreteMatches = concrete.findAll(chorale, 3);

    REQUIRE(!relativeMatches.empty());
    REQUIRE(relativeMatches.size() == concreteMatches.size());
    for (std::size_t i = 0; i < relativeMatches.size(); ++i) {
        CHECK_EQ(relativeMatches[i].startLineNumber, concreteMatches[i].startLineNumber);
    }
}

TEST_CASE(matcher_hint_relative_key_never_matches_when_it_equals_the_walked_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("kern", {PatternPosition{.keys = {{"hint-2", {"P1"}}}}});
    CHECK(matcher.findAll(chorale, 2).empty());
}

TEST_CASE(matcher_hint_relative_key_wildcard_bypasses_the_self_reference_check) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher wildcard("kern", {PatternPosition{.keys = {{"hint-2", {"*"}}}}});
    AttributeMatcher total("kern", {PatternPosition{}});
    CHECK_EQ(wildcard.findAll(chorale, 2).size(), total.findAll(chorale, 2).size());
}

TEST_CASE(matcher_hint_reduce_compound_folds_both_pattern_and_actual_to_within_an_octave) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher withoutReduce("hint-14", {PatternPosition{.keys = {{"hint-14", {"M3"}}}}});
    AttributeMatcher m10("hint-14", {PatternPosition{.keys = {{"hint-14", {"M10"}}}}});
    AttributeMatcher m17("hint-14", {PatternPosition{.keys = {{"hint-14", {"M17"}}}}});
    MatcherOptions withReduceOptions{.hintReduceCompound = true};
    AttributeMatcher withReduce("hint-14", {PatternPosition{.keys = {{"hint-14", {"M3"}}}}}, withReduceOptions);

    CHECK(withoutReduce.findAll(chorale, 1).empty());
    auto m10Matches = m10.findAll(chorale, 1);
    auto m17Matches = m17.findAll(chorale, 1);
    auto reducedMatches = withReduce.findAll(chorale, 1);

    REQUIRE(!m10Matches.empty());
    REQUIRE(!m17Matches.empty());
    CHECK_EQ(reducedMatches.size(), m10Matches.size() + m17Matches.size());
}

TEST_CASE(matcher_hint_reduce_compound_folds_a_compound_mint_interval_to_within_an_octave) {
    // The bass leaps a twelfth up, from C to the g above.
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "=1\t=1\t=1\t=1\n"
        "2C\t2g\t2e\t2cc\n"
        "2g\t2g\t2e\t2cc\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "mint-compound-test");
    MatcherOptions reduceOptions{.hintReduceCompound = true};
    AttributeMatcher twelfth("mint", {PatternPosition{.keys = {{"mint", {"+P12"}}}}});
    AttributeMatcher fifth("mint", {PatternPosition{.keys = {{"mint", {"+P5"}}}}});
    AttributeMatcher fifthReduced("mint", {PatternPosition{.keys = {{"mint", {"+P5"}}}}}, reduceOptions);

    CHECK_EQ(twelfth.findAll(chorale, 1).size(), std::size_t{1});
    CHECK(fifth.findAll(chorale, 1).empty());
    CHECK_EQ(fifthReduced.findAll(chorale, 1).size(), std::size_t{1});
}

TEST_CASE(matcher_wildcard_on_another_feature_asks_for_a_value) {
    // The soprano rests against the first bass note and sounds against the second.
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*clefF4\t*clefGv2\t*clefG2\t*clefG2\n"
        "*M4/4\t*M4/4\t*M4/4\t*M4/4\n"
        "*C:\t*C:\t*C:\t*C:\n"
        "=1\t=1\t=1\t=1\n"
        "2C\t2G\t2e\t2r\n"
        "2D\t2A\t2f\t2dd\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "wildcard-test");
    auto sounding = AttributeMatcher("kern", {PatternPosition{.keys = {{"hint-14", {"*"}}}}}).findAll(chorale, 1);
    REQUIRE(sounding.size() == 1u);
    CHECK_EQ(sounding[0].startPosition, 2);
    auto resting = AttributeMatcher("kern", {PatternPosition{.keys = {{"!hint-14", {"*"}}}}}).findAll(chorale, 1);
    REQUIRE(resting.size() == 1u);
    CHECK_EQ(resting[0].startPosition, 0);
    // A feature every note has a value of keeps matching every note.
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"deg", {"*"}}}}}).findAll(chorale, 1).size(), std::size_t{2});
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}}).findAll(chorale, 1).size(), std::size_t{2});
}

TEST_CASE(matcher_negated_key_partitions_hint_comparator_matches) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher total("hint-14", {PatternPosition{}});
    AttributeMatcher positive("hint-14", {PatternPosition{.keys = {{"hint-14", {"P8"}}}}});
    AttributeMatcher negated("hint-14", {PatternPosition{.keys = {{"!hint-14", {"P8"}}}}});

    auto totalMatches = total.findAll(chorale, 1);
    auto positiveMatches = positive.findAll(chorale, 1);
    auto negatedMatches = negated.findAll(chorale, 1);

    REQUIRE(!totalMatches.empty());
    CHECK_EQ(positiveMatches.size() + negatedMatches.size(), totalMatches.size());
}

TEST_CASE(matcher_negated_key_as_a_cross_referenced_constraint) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Driving off kern, negating a cross-referenced deg constraint -- not just the
    // driving feature itself.
    AttributeMatcher total("kern", {PatternPosition{}});
    AttributeMatcher positive("kern", {PatternPosition{.keys = {{"deg", {"1"}}}}});
    AttributeMatcher negated("kern", {PatternPosition{.keys = {{"!deg", {"1"}}}}});

    auto totalMatches = total.findAll(chorale, 1);
    auto positiveMatches = positive.findAll(chorale, 1);
    auto negatedMatches = negated.findAll(chorale, 1);

    REQUIRE(!totalMatches.empty());
    CHECK_EQ(positiveMatches.size() + negatedMatches.size(), totalMatches.size());
}

TEST_CASE(matcher_duration_split_matches_a_note_written_as_repeated_shorter_notes) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // The alto opens on a quarter d (pickup) that is re-attacked as another quarter d in
    // measure 1 -- a half note's worth of d, but never written as one.
    PatternPosition position{.keys = {{"kern", {"d"}}, {"duration", {"2"}}}};
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};
    AttributeMatcher withoutSplits("kern", {position});
    AttributeMatcher withSplits("kern", {position}, splitOptions);

    auto plainMatches = withoutSplits.findAll(chorale, 3);
    auto splitMatches = withSplits.findAll(chorale, 3);

    REQUIRE(!plainMatches.empty());
    CHECK_EQ(splitMatches.size(), plainMatches.size() + 1);
    // The extra match is the split one, and it spans both onsets of the run.
    CHECK_EQ(splitMatches[0].startPosition, 0);
    CHECK_EQ(splitMatches[0].endPosition, 1);
}

TEST_CASE(matcher_duration_split_requires_the_onsets_to_be_the_same_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // Two quarters also add up to a half note when they're different notes (the alto's
    // d-e in measure 1) -- that isn't one logical note and must not match.
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};
    AttributeMatcher withSplits("kern", {PatternPosition{.keys = {{"duration", {"2"}}}}}, splitOptions);

    for (const auto& m : withSplits.findAll(chorale, 3)) {
        CHECK(m.endPosition - m.startPosition < 2); // no run of two quarters d + e
    }
}

TEST_CASE(matcher_duration_split_continues_the_pattern_after_the_run) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // The repeated d's are followed by a quarter e: the split position consumes two onsets,
    // the next position is checked against the third.
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"kern", {"d"}}, {"duration", {"2"}}}},
                                          PatternPosition{.keys = {{"kern", {"e"}}, {"duration", {"4"}}}}};
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};

    CHECK(AttributeMatcher("kern", pattern).findAll(chorale, 3).empty());
    auto splitMatches = AttributeMatcher("kern", pattern, splitOptions).findAll(chorale, 3);
    REQUIRE(splitMatches.size() == 1u);
    CHECK_EQ(splitMatches[0].startPosition, 0);
    CHECK_EQ(splitMatches[0].endPosition, 2);
    // The split position sounds as long as both of its quarters.
    REQUIRE(splitMatches[0].positionOnsets.size() == 2u);
    CHECK(splitMatches[0].positionOnsets[0].duration == 2);
    CHECK(splitMatches[0].positionOnsets[1].duration == 1);
}

TEST_CASE(matcher_duration_split_leaves_a_wildcard_duration_alone) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // Nothing to sum towards, so the position stays a plain one-onset check.
    PatternPosition position{.keys = {{"duration", {"*"}}}};
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};

    CHECK_EQ(AttributeMatcher("kern", {position}, splitOptions).findAll(chorale, 3).size(),
              AttributeMatcher("kern", {position}).findAll(chorale, 3).size());
}

TEST_CASE(matcher_duration_split_works_off_a_mint_driving_feature) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // **mint writes a unison for a re-attacked note, which is how a split run is recognised
    // when mint is the feature being walked.
    PatternPosition position{.keys = {{"mint", {"+2"}}, {"duration", {"2"}}}};
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};

    auto plainMatches = AttributeMatcher("mint", {position}).findAll(chorale, 3);
    auto splitMatches = AttributeMatcher("mint", {position}, splitOptions).findAll(chorale, 3);
    REQUIRE(!plainMatches.empty());
    CHECK_EQ(splitMatches.size(), plainMatches.size() + 1);
}

TEST_CASE(matcher_duration_split_takes_an_octave_leap_for_a_re_attack_under_complementation) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // The bass leaps GG -> G over the first barline (**mint "+P8"): the same note an octave
    // up, twice a quarter. P8 is P1's complement, so the run only closes over it once the
    // query has opted into interval complementation.
    PatternPosition position{.keys = {{"duration", {"2"}}}};
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};
    MatcherOptions splitAndComplementOptions = splitOptions;
    splitAndComplementOptions.mintAllowIntervalComplementation = {"1"};

    auto splitMatches = AttributeMatcher("mint", {position}, splitOptions).findAll(chorale, 1);
    auto complementMatches = AttributeMatcher("mint", {position}, splitAndComplementOptions).findAll(chorale, 1);

    auto startsAtZero = [](const auto& matches) {
        return std::any_of(matches.begin(), matches.end(), [](const auto& m) {
            return m.startPosition == 0 && m.endPosition == 1;
        });
    };
    CHECK(!startsAtZero(splitMatches));
    CHECK(startsAtZero(complementMatches));
    CHECK_EQ(complementMatches.size(), splitMatches.size() + 1);
}

TEST_CASE(matcher_duration_split_octave_re_attack_needs_the_unison_octave_pair_opted_in) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // Only "1", "8" or "*" unlock the octave re-attack -- opting in an unrelated number says
    // nothing about octaves and leaves the run exactly as it was without the option.
    PatternPosition position{.keys = {{"duration", {"2"}}}};
    MatcherOptions options{.durationAllowSplitNotes = true};
    auto matchesWith = [&](std::vector<std::string> complementation) {
        options.mintAllowIntervalComplementation = std::move(complementation);
        return AttributeMatcher("mint", {position}, options).findAll(chorale, 1).size();
    };

    std::size_t withoutOctaves = matchesWith({});
    CHECK_EQ(matchesWith({"5"}), withoutOctaves);
    CHECK_EQ(matchesWith({"2", "3"}), withoutOctaves);
    CHECK_EQ(matchesWith({"1"}), withoutOctaves + 1);
    CHECK_EQ(matchesWith({"8"}), withoutOctaves + 1);
    CHECK_EQ(matchesWith({"*"}), withoutOctaves + 1);
    CHECK_EQ(matchesWith({"5", "8"}), withoutOctaves + 1);
}

TEST_CASE(matcher_duration_split_octave_re_attack_applies_whichever_feature_is_walked) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // The same GG -> G leap holds the run in the other walks too.
    PatternPosition position{.keys = {{"duration", {"2"}}}};
    MatcherOptions options{.durationAllowSplitNotes = true};
    auto startsAtZero = [&](const char* feature) {
        auto matches = AttributeMatcher(feature, {position}, options).findAll(chorale, 1);
        return std::any_of(matches.begin(), matches.end(), [](const auto& m) { return m.startPosition == 0; });
    };

    for (const char* feature : {"kern", "deg", "metweight"}) {
        options.mintAllowIntervalComplementation = {};
        CHECK(!startsAtZero(feature));
        options.mintAllowIntervalComplementation = {"*"};
        CHECK(startsAtZero(feature));
    }
}

TEST_CASE(matcher_duration_split_run_is_the_same_note_whichever_feature_is_walked) {
    // kern, deg, mint and metweight have the same onsets, so they find the same runs.
    MatcherOptions split{.durationAllowSplitNotes = true};
    const std::vector<AttributeMap> positions = {
        {{"duration", {"1"}}},
        {{"mint", {"+2"}}, {"duration", {"2"}}},
        {{"metweight", {"s"}}, {"duration", {"2"}}},
        {{"kern", {"4d"}}, {"duration", {"2"}}},
        {{"deg", {"1"}}, {"duration", {"2"}}},
    };
    auto starts = [&](const HumdrumChorale& chorale, const char* feature, const AttributeMap& keys, std::size_t voice) {
        std::vector<hum::HumNum> found;
        for (const auto& m : AttributeMatcher(feature, {{.keys = keys}}, split).findAll(chorale, voice)) found.push_back(m.startPosition);
        return found;
    };

    for (const char* id : {"chor001", "chor005", "chor006", "chor008", "chor009", "chor029", "chor039", "chor103"}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(id));
        for (const AttributeMap& position : positions) {
            for (std::size_t voice = 1; voice <= 4; ++voice) {
                auto byKern = starts(chorale, "kern", position, voice);
                for (const char* feature : {"deg", "mint", "metweight"}) CHECK(starts(chorale, feature, position, voice) == byKern);
            }
        }
    }
}

TEST_CASE(matcher_duration_split_does_not_join_a_scale_degree_repeated_an_octave_away) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    // Soprano f (half note), then ff twice: the same degree, but no whole note.
    MatcherOptions split{.durationAllowSplitNotes = true};
    auto matches = AttributeMatcher("deg", {PatternPosition{.keys = {{"duration", {"1"}}}}}, split).findAll(chorale, 4);
    CHECK(std::none_of(matches.begin(), matches.end(), [](const auto& m) { return m.startPosition == 46; }));
}

TEST_CASE(matcher_duration_split_keeps_every_plain_match_it_had_without_the_option) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    PatternPosition position{.keys = {{"duration", {"2"}}}};
    MatcherOptions splitOptions{.durationAllowSplitNotes = true};

    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto plainMatches = AttributeMatcher("kern", {position}).findAll(chorale, voice);
        auto splitMatches = AttributeMatcher("kern", {position}, splitOptions).findAll(chorale, voice);
        for (const auto& plain : plainMatches) {
            bool kept = std::any_of(splitMatches.begin(), splitMatches.end(), [&](const auto& s) {
                return s.startPosition == plain.startPosition;
            });
            CHECK(kept);
        }
    }
}

TEST_CASE(matcher_duration_merge_matches_positions_written_as_one_longer_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // Measure 4's soprano is a half note a followed by the fermata g -- what the other three
    // voices spell out as a, a, g. Asked for as three quarters, only merging finds it.
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                          PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                          PatternPosition{.keys = {{"kern", {"g"}}, {"duration", {"4"}}, {"fermata", {"true"}}}}};
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    CHECK(AttributeMatcher("kern", pattern).findAll(chorale, 4).empty());
    auto mergedMatches = AttributeMatcher("kern", pattern, mergeOptions).findAll(chorale, 4);
    REQUIRE(mergedMatches.size() == 2u);
    // The first two positions share the half note, so the match spans two onsets, not three.
    CHECK_EQ(mergedMatches[0].startPosition, 13);
    CHECK_EQ(mergedMatches[0].endPosition, 15);
    // The half note sounds at the first of its positions; the second attacks nothing.
    CHECK(mergedMatches[0].positionOnsets[0].duration == 2);
    CHECK(mergedMatches[0].positionOnsets[1].duration == 0);
    CHECK(mergedMatches[0].positionOnsets[2].duration == 1);
}

TEST_CASE(matcher_duration_merge_requires_the_positions_to_add_up_exactly) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // A quarter plus a half overshoots a half note, so no run of these two positions can
    // divide one up -- and no onset in the voice is a dotted whole either.
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"duration", {"4"}}}}, PatternPosition{.keys = {{"duration", {"2"}}}}};

    auto plainMatches = AttributeMatcher("kern", pattern).findAll(chorale, 4);
    auto mergedMatches = AttributeMatcher("kern", pattern, mergeOptions).findAll(chorale, 4);
    CHECK_EQ(mergedMatches.size(), plainMatches.size());
}

TEST_CASE(matcher_duration_merge_continues_the_pattern_after_the_run) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // The merged run consumes the half note alone; the position after it is checked against
    // the next onset, the fermata g.
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"duration", {"4"}}}},
                                          PatternPosition{.keys = {{"duration", {"4"}}}},
                                          PatternPosition{.keys = {{"kern", {"g"}}, {"fermata", {"true"}}}}};
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    auto mergedMatches = AttributeMatcher("kern", pattern, mergeOptions).findAll(chorale, 4);
    bool foundBar4 = std::any_of(mergedMatches.begin(), mergedMatches.end(),
                                  [](const auto& m) { return m.startPosition == 13 && m.endPosition == 15; });
    CHECK(foundBar4);
}

TEST_CASE(matcher_duration_merge_leaves_a_wildcard_duration_alone) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // Nothing to divide the onset up by, so the position stays a plain one-onset check.
    PatternPosition position{.keys = {{"duration", {"*"}}}};
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    CHECK_EQ(AttributeMatcher("kern", {position}, mergeOptions).findAll(chorale, 4).size(),
              AttributeMatcher("kern", {position}).findAll(chorale, 4).size());
}

TEST_CASE(matcher_duration_merge_checks_every_other_key_against_the_merged_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // Both positions of the run describe the same single onset, so a fermata asked for by
    // either of them is the one that onset carries -- measure 4's half note has none.
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                          PatternPosition{.keys = {{"duration", {"4"}}, {"fermata", {"true"}}}}};

    CHECK(AttributeMatcher("kern", pattern, mergeOptions).findAll(chorale, 4).empty());
}

TEST_CASE(matcher_duration_merge_holds_a_kern_continuation_to_the_merged_notes_pitch) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // A merged run re-articulates the note it started on, so a "kern" pitch on a later
    // position is that same pitch. Asking for a different one must not simply be waved
    // through -- the whole run would otherwise collapse onto one note of the wrong shape.
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    std::vector<PatternPosition> samePitch{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                            PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}}};
    std::vector<PatternPosition> otherPitch{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                             PatternPosition{.keys = {{"kern", {"b"}}, {"duration", {"4"}}}}};

    // Both patterns also match plain pairs of written quarters, so it is the matches that
    // collapse onto a single onset -- the merged ones -- that this is about.
    auto onOneOnset = [](const auto& m) { return m.startPosition == m.endPosition; };
    auto samePitchMatches = AttributeMatcher("kern", samePitch, mergeOptions).findAll(chorale, 4);
    auto otherPitchMatches = AttributeMatcher("kern", otherPitch, mergeOptions).findAll(chorale, 4);
    CHECK_EQ(std::count_if(samePitchMatches.begin(), samePitchMatches.end(), onOneOnset), 3);
    CHECK_EQ(std::count_if(otherPitchMatches.begin(), otherPitchMatches.end(), onOneOnset), 0);
}

TEST_CASE(matcher_duration_merge_does_not_let_a_whole_pattern_collapse_onto_one_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor039"));
    // Every position of the pattern adding up to a single onset's duration is a legitimate
    // run, but only if the onset really answers all of them. A pattern whose last position
    // asks for a different pitch than its first cannot be one note, however neatly the
    // durations divide it.
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                          PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                          PatternPosition{.keys = {{"kern", {"g"}}, {"duration", {"4"}}, {"fermata", {"true"}}}}};

    for (std::size_t voice = 1; voice <= 4; ++voice) {
        for (const auto& m : AttributeMatcher("kern", pattern, mergeOptions).findAll(chorale, voice)) {
            CHECK(m.endPosition > m.startPosition); // never all three positions on one onset
        }
    }
}

TEST_CASE(matcher_duration_merge_ignores_only_the_rhythm_of_a_kern_continuation) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // The rhythm spelled into a "kern" value is the one thing a merged onset cannot answer
    // for a later position: its duration is the whole note's, not that position's share of
    // it. That component is dropped -- "duration" is what constrains the share -- while the
    // pitch beside it still has to hold.
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    std::vector<PatternPosition> withRhythm{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                             PatternPosition{.keys = {{"kern", {"4a"}}, {"duration", {"4"}}}}};
    std::vector<PatternPosition> withRhythmWrongPitch{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                                       PatternPosition{.keys = {{"kern", {"4b"}}, {"duration", {"4"}}}}};

    // Same merged runs as the bare "a"/"b" above: the "4" changed nothing, the pitch did.
    auto onOneOnset = [](const auto& m) { return m.startPosition == m.endPosition; };
    auto rhythmMatches = AttributeMatcher("kern", withRhythm, mergeOptions).findAll(chorale, 4);
    auto wrongPitchMatches = AttributeMatcher("kern", withRhythmWrongPitch, mergeOptions).findAll(chorale, 4);
    CHECK_EQ(std::count_if(rhythmMatches.begin(), rhythmMatches.end(), onOneOnset), 3);
    CHECK_EQ(std::count_if(wrongPitchMatches.begin(), wrongPitchMatches.end(), onOneOnset), 0);
}

TEST_CASE(matcher_duration_merge_checks_a_non_driving_features_continuation_against_the_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // Everything that isn't "mint" or "kern" describes the merged note itself, which a
    // re-attack of it shares -- so a later position's "deg" is judged against the onset like
    // any other key, whether or not "deg" happens to drive the walk.
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    auto onOneOnset = [](const auto& m) { return m.startPosition == m.endPosition; };
    for (const std::string& feature : {"kern", "deg"}) {
        auto degOf = [&](const std::string& deg) {
            return std::vector<PatternPosition>{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                                 PatternPosition{.keys = {{"deg", {deg}}, {"duration", {"4"}}}}};
        };
        auto matching = AttributeMatcher(feature, degOf("2"), mergeOptions).findAll(chorale, 4);
        auto mismatching = AttributeMatcher(feature, degOf("7"), mergeOptions).findAll(chorale, 4);
        // the merged a's are scale degree 2 in G
        CHECK_EQ(std::count_if(matching.begin(), matching.end(), onOneOnset), 2);
        CHECK_EQ(std::count_if(mismatching.begin(), mismatching.end(), onOneOnset), 0);
    }
}

TEST_CASE(matcher_duration_merge_judges_a_mint_continuation_as_a_re_attack_under_any_feature) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The bass's half note D before the final fermata, asked for as a dotted quarter plus a
    // repeated eighth. Position 1's "mint" describes the step into a re-attack the merged
    // note doesn't have, so it is judged against the unison such a re-attack would be -- and
    // that has to hold no matter which feature drives the walk.
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"duration", {"4."}}}},
                                          PatternPosition{.keys = {{"mint", {"P1"}}, {"duration", {"8"}}}},
                                          PatternPosition{.keys = {{"mint", {"-P5"}}, {"fermata", {"true"}}}}};
    MatcherOptions mergeOptions{
        .mintAllowIntervalComplementation = {"*"},
        .durationAllowMergedNotes = true,
    };

    for (const std::string& feature : {"deg", "mint", "kern"}) {
        auto matches = AttributeMatcher(feature, pattern, mergeOptions).findAll(chorale, 1);
        REQUIRE(matches.size() == 1u);
        CHECK_EQ(matches[0].startPosition, 48);
        CHECK_EQ(matches[0].endPosition, 50);
    }
}

TEST_CASE(matcher_duration_merge_rejects_a_mint_continuation_that_is_no_re_attack) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Nothing inside a merged note can be a descending fifth -- there is no second attack for
    // the interval to be measured into.
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"duration", {"4."}}}},
                                          PatternPosition{.keys = {{"mint", {"-P5"}}, {"duration", {"8"}}}},
                                          PatternPosition{.keys = {{"mint", {"-P5"}}, {"fermata", {"true"}}}}};
    MatcherOptions mergeOptions{
        .mintAllowIntervalComplementation = {"*"},
        .durationAllowMergedNotes = true,
    };

    for (const std::string& feature : {"deg", "mint", "kern"}) {
        CHECK(AttributeMatcher(feature, pattern, mergeOptions).findAll(chorale, 1).empty());
    }
}

TEST_CASE(matcher_duration_merge_takes_an_octave_mint_continuation_only_when_opted_in) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // An octave leap passes for a re-attack on the same terms durationAllowSplitNotes gives
    // it: the unison-octave pair has to be opted into complementation.
    std::vector<PatternPosition> pattern{PatternPosition{.keys = {{"duration", {"4."}}}},
                                          PatternPosition{.keys = {{"mint", {"P8"}}, {"duration", {"8"}}}},
                                          PatternPosition{.keys = {{"mint", {"-P5"}}, {"fermata", {"true"}}}}};
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    mergeOptions.mintAllowIntervalComplementation = {"5"}; // enough for position 2, not for the octave
    CHECK(AttributeMatcher("deg", pattern, mergeOptions).findAll(chorale, 1).empty());

    mergeOptions.mintAllowIntervalComplementation = {"5", "8"};
    CHECK_EQ(AttributeMatcher("deg", pattern, mergeOptions).findAll(chorale, 1).size(), std::size_t{1});
}

TEST_CASE(matcher_duration_merge_keeps_every_plain_match_it_had_without_the_option) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    PatternPosition position{.keys = {{"duration", {"2"}}}};
    MatcherOptions mergeOptions{.durationAllowMergedNotes = true};

    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto plainMatches = AttributeMatcher("kern", {position}).findAll(chorale, voice);
        auto mergedMatches = AttributeMatcher("kern", {position}, mergeOptions).findAll(chorale, voice);
        CHECK_EQ(plainMatches.size(), mergedMatches.size()); // a lone position has nothing to merge with
        for (const auto& plain : plainMatches) {
            bool kept = std::any_of(mergedMatches.begin(), mergedMatches.end(), [&](const auto& m) {
                return m.startPosition == plain.startPosition;
            });
            CHECK(kept);
        }
    }
}

TEST_CASE(matcher_duration_merge_and_split_can_be_combined) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // The two options describe opposite mismatches between pattern and score, so switching
    // both on keeps each of them working. In the soprano, measure 4's half note a answers a
    // pattern of two quarters (merged), and measure 5's repeated quarter cc answers a pattern of
    // one half note (split).
    MatcherOptions bothOptions{
        .durationAllowSplitNotes = true,
        .durationAllowMergedNotes = true,
    };

    std::vector<PatternPosition> mergePattern{PatternPosition{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}},
                                               PatternPosition{.keys = {{"duration", {"4"}}}},
                                               PatternPosition{.keys = {{"kern", {"g"}}, {"fermata", {"true"}}}}};
    std::vector<PatternPosition> splitPattern{PatternPosition{.keys = {{"kern", {"cc"}}, {"duration", {"2"}}}}};

    CHECK(AttributeMatcher("kern", mergePattern).findAll(chorale, 4).empty());
    CHECK(AttributeMatcher("kern", splitPattern).findAll(chorale, 4).empty());

    auto mergedMatches = AttributeMatcher("kern", mergePattern, bothOptions).findAll(chorale, 4);
    CHECK(std::any_of(mergedMatches.begin(), mergedMatches.end(),
                       [](const auto& m) { return m.startPosition == 13 && m.endPosition == 15; }));
    CHECK_EQ(AttributeMatcher("kern", splitPattern, bothOptions).findAll(chorale, 4).size(), std::size_t{1});
}

TEST_CASE(matcher_metweight_skip_takes_ornamental_onsets_out_of_the_walk) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor005"));
    // The soprano's measure 4 is 8a 8g 4a 4g; -- the offbeat g is a lower neighbour, unclassified
    // by **metweight. Skipped, it is no onset of its own any more, so the note right after
    // measure 4's downbeat is the second a rather than that g.
    MatcherOptions skipOptions{.metweightSkipUnclassified = true};

    std::vector<PatternPosition> aThenG{PatternPosition{.keys = {{"kern", {"a"}}}}, PatternPosition{.keys = {{"kern", {"g"}}}}};
    std::vector<PatternPosition> aThenA{PatternPosition{.keys = {{"kern", {"a"}}}}, PatternPosition{.keys = {{"kern", {"a"}}}}};
    auto startsAt13 = [](const auto& m) { return m.startPosition == 13; };

    auto plainNeighbour = AttributeMatcher("kern", aThenG).findAll(chorale, 4);
    auto skippedNeighbour = AttributeMatcher("kern", aThenG, skipOptions).findAll(chorale, 4);
    CHECK(std::any_of(plainNeighbour.begin(), plainNeighbour.end(), startsAt13));
    CHECK(!std::any_of(skippedNeighbour.begin(), skippedNeighbour.end(), startsAt13));

    auto plainRepeat = AttributeMatcher("kern", aThenA).findAll(chorale, 4);
    auto skippedRepeat = AttributeMatcher("kern", aThenA, skipOptions).findAll(chorale, 4);
    CHECK(!std::any_of(plainRepeat.begin(), plainRepeat.end(), startsAt13));
    CHECK(std::any_of(skippedRepeat.begin(), skippedRepeat.end(), startsAt13));
}

TEST_CASE(matcher_metweight_skip_hands_the_ornaments_duration_to_the_note_it_decorates) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    // The soprano's measure 4 is 4.b- 8a- 2a-; -- the offbeat a- anticipates the fermata note and
    // takes its time from the b- in front of it. With the ornament gone that b- is what it
    // musically is, a half note, for "duration" and for a "kern" value's own rhythm alike.
    MatcherOptions skipOptions{.metweightSkipUnclassified = true};
    auto startsAt12 = [](const auto& m) { return m.startPosition == 12; };

    for (const PatternPosition& halfNoteBFlat :
         {PatternPosition{.keys = {{"kern", {"b-"}}, {"duration", {"2"}}}}, PatternPosition{.keys = {{"kern", {"2b-"}}}}}) {
        auto plain = AttributeMatcher("kern", {halfNoteBFlat}).findAll(chorale, 4);
        auto skipped = AttributeMatcher("kern", {halfNoteBFlat}, skipOptions).findAll(chorale, 4);
        CHECK(!std::any_of(plain.begin(), plain.end(), startsAt12));
        CHECK(std::any_of(skipped.begin(), skipped.end(), startsAt12));
    }
}

TEST_CASE(matcher_metweight_skip_measures_mint_across_the_skipped_ornament) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor005"));
    // Measure 3's last beat is 8cc 8b, measure 4 opens on 8a: **mint writes -M2 into that a,
    // measured from the passing b. With the b skipped the step is the one the phrase actually
    // makes, cc down to a -- a minor third.
    MatcherOptions skipOptions{.metweightSkipUnclassified = true};
    auto startsAt13 = [](const auto& m) { return m.startPosition == 13; };

    PatternPosition writtenStep{.keys = {{"kern", {"a"}}, {"mint", {"-M2"}}}};
    PatternPosition stepAcrossTheOrnament{.keys = {{"kern", {"a"}}, {"mint", {"-m3"}}}};

    auto written = AttributeMatcher("kern", {writtenStep}, skipOptions).findAll(chorale, 4);
    auto across = AttributeMatcher("kern", {stepAcrossTheOrnament}, skipOptions).findAll(chorale, 4);
    CHECK(!std::any_of(written.begin(), written.end(), startsAt13));
    CHECK(std::any_of(across.begin(), across.end(), startsAt13));

    // Only the interval into the note *after* an ornament is recomputed. Measure 4's second a
    // follows the skipped neighbour g, so it reads as the repetition it is (P1) rather than
    // as the +M2 the spine wrote; the fermata g after it has no ornament in front of it and
    // keeps the spine's own -M2.
    std::vector<PatternPosition> reducedBar4{PatternPosition{.keys = {{"kern", {"a"}}, {"mint", {"-m3"}}}},
                                              PatternPosition{.keys = {{"kern", {"a"}}, {"mint", {"P1"}}}},
                                              PatternPosition{.keys = {{"kern", {"g"}}, {"mint", {"-M2"}}}}};
    auto matches = AttributeMatcher("kern", reducedBar4, skipOptions).findAll(chorale, 4);
    REQUIRE(matches.size() == 1u);
    CHECK_EQ(matches[0].startPosition, 13);
    CHECK_EQ(matches[0].endPosition, 15);
}

TEST_CASE(matcher_metweight_skip_never_skips_a_rest_or_a_voices_first_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    // **metweight calls every rest unclassified wherever it falls, and chor006's measure 5 is a
    // quarter rest in all four voices -- skipping those would silently swallow the rest and
    // hand its time to the note before it.
    MatcherOptions skipOptions{.metweightSkipUnclassified = true};
    PatternPosition rest{.keys = {{"kern", {"r"}}}};

    for (std::size_t voice = 1; voice <= 4; ++voice) {
        CHECK_EQ(AttributeMatcher("kern", {rest}, skipOptions).findAll(chorale, voice).size(),
                  AttributeMatcher("kern", {rest}).findAll(chorale, voice).size());
    }

    // A voice's very first onset has no note in front of it to decorate, so it stays a note of
    // its own however its own metric position is classified.
    PatternPosition anyOnset{.keys = {{"kern", {"*"}}}};
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto plain = AttributeMatcher("kern", {anyOnset}).findAll(chorale, voice);
        auto skipped = AttributeMatcher("kern", {anyOnset}, skipOptions).findAll(chorale, voice);
        REQUIRE(!plain.empty());
        REQUIRE(!skipped.empty());
        CHECK_EQ(skipped[0].startPosition, plain[0].startPosition);
    }
}

TEST_CASE(matcher_metweight_skip_keeps_an_ornament_free_voice_exactly_as_it_was) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    // Nothing to fold away means nothing changes: same onsets, same durations, same intervals.
    MatcherOptions skipOptions{.metweightSkipUnclassified = true};
    PatternPosition anyOnset{.keys = {{"kern", {"*"}}}};

    auto hasNoUnclassifiedOnset = [&](std::size_t voice) {
        return AttributeMatcher("kern", {PatternPosition{.keys = {{"metweight", {"u"}}}}}).findAll(chorale, voice).empty();
    };
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        if (!hasNoUnclassifiedOnset(voice)) continue;
        auto plain = AttributeMatcher("kern", {anyOnset}).findAll(chorale, voice);
        auto skipped = AttributeMatcher("kern", {anyOnset}, skipOptions).findAll(chorale, voice);
        REQUIRE(plain.size() == skipped.size());
        for (std::size_t i = 0; i < plain.size(); ++i) CHECK_EQ(skipped[i].startPosition, plain[i].startPosition);
    }
}

TEST_CASE(matcher_metweight_skip_lets_a_split_run_close_over_an_ornament) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor005"));
    // Measure 4's soprano a is a half note's worth of a, written 8a 8g 4a with a neighbour note in
    // the middle. Skipping the neighbour makes the two a's adjacent, which is what lets a split
    // run join them -- neither option finds it alone.
    PatternPosition halfNoteA{.keys = {{"kern", {"a"}}, {"duration", {"2"}}}};
    MatcherOptions splitOnly{.durationAllowSplitNotes = true};
    MatcherOptions skipOnly{.metweightSkipUnclassified = true};
    MatcherOptions bothOptions{
        .durationAllowSplitNotes = true,
        .metweightSkipUnclassified = true,
    };
    auto startsAt13 = [](const auto& m) { return m.startPosition == 13; };

    for (const MatcherOptions& tooLittle : {MatcherOptions{}, splitOnly, skipOnly}) {
        auto matches = AttributeMatcher("kern", {halfNoteA}, tooLittle).findAll(chorale, 4);
        CHECK(!std::any_of(matches.begin(), matches.end(), startsAt13));
    }
    auto matches = AttributeMatcher("kern", {halfNoteA}, bothOptions).findAll(chorale, 4);
    CHECK(std::any_of(matches.begin(), matches.end(), startsAt13));
}

namespace {

// One note in each key, the score starting in G major: G major, E minor, F dorian, B-flat major.
HumdrumChorale choraleInFourKeys() {
    std::istringstream score("**kern\n*G:\n4g\n*e:\n4e\n*f:dor\n4f\n*B-:\n4b-\n*-\n");
    return HumdrumChorale(score, "keys", false);
}

std::vector<std::string> notesMatching(const HumdrumChorale& chorale, const AttributeMap& keys) {
    std::vector<std::string> notes;
    for (const auto& m : AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 1)) {
        notes.push_back(std::string(*chorale.tokenAtLine("kern", 1, static_cast<int>(m.startLineNumber))));
    }
    return notes;
}

} // namespace

TEST_CASE(matcher_mode_is_matched_as_the_score_writes_it) {
    HumdrumChorale chorale = choraleInFourKeys();
    using Notes = std::vector<std::string>;
    CHECK_EQ(notesMatching(chorale, {{"mode", {"minor"}}}), (Notes{"4e"}));
    CHECK_EQ(notesMatching(chorale, {{"mode", {"Aeolian"}}}), (Notes{"4e"}));
    CHECK_EQ(notesMatching(chorale, {{"mode", {"major"}}}), (Notes{"4g", "4b-"}));
    CHECK_EQ(notesMatching(chorale, {{"mode", {"dorian"}}}), (Notes{"4f"}));
    CHECK_EQ(notesMatching(chorale, {{"mode", {"minor", "dorian"}}}), (Notes{"4e", "4f"}));
    CHECK_EQ(notesMatching(chorale, {{"mode", {"phrygian"}}}), Notes{});
    CHECK_EQ(notesMatching(chorale, {{"!mode", {"minor"}}}), (Notes{"4g", "4f", "4b-"}));
    CHECK_EQ(notesMatching(chorale, {{"mode", {"*"}}}), (Notes{"4g", "4e", "4f", "4b-"}));
}

TEST_CASE(matcher_key_is_matched_as_the_score_writes_it) {
    HumdrumChorale chorale = choraleInFourKeys();
    using Notes = std::vector<std::string>;
    CHECK_EQ(notesMatching(chorale, {{"key", {"e"}}}), (Notes{"4e"}));
    CHECK_EQ(notesMatching(chorale, {{"key", {"E"}}}), Notes{});
    CHECK_EQ(notesMatching(chorale, {{"key", {"G", "B-"}}}), (Notes{"4g", "4b-"}));
    CHECK_EQ(notesMatching(chorale, {{"!key", {"G"}}}), (Notes{"4e", "4f", "4b-"}));
}

TEST_CASE(matcher_key_finds_an_undefined_key_which_has_no_mode_and_no_degree) {
    std::istringstream score("**kern\n*G:\n4g\n*?:\n4a\n*D:\n4d\n*-\n");
    HumdrumChorale chorale(score, "undefined", false);
    using Notes = std::vector<std::string>;
    CHECK_EQ(notesMatching(chorale, {{"key", {"?"}}}), (Notes{"4a"}));
    CHECK_EQ(notesMatching(chorale, {{"!key", {"G"}}}), (Notes{"4a", "4d"}));
    CHECK_EQ(notesMatching(chorale, {{"!mode", {"minor"}}}), (Notes{"4g", "4d"}));
    CHECK_EQ(notesMatching(chorale, {{"!keyDeg", {"5"}}}), (Notes{"4g"}));
}

TEST_CASE(matcher_key_deg_is_the_degree_of_the_key_in_the_key_of_the_first_note) {
    HumdrumChorale chorale = choraleInFourKeys();
    using Notes = std::vector<std::string>;
    CHECK_EQ(notesMatching(chorale, {{"keyDeg", {"1"}}}), (Notes{"4g"}));
    CHECK_EQ(notesMatching(chorale, {{"keyDeg", {"6"}}}), (Notes{"4e"}));
    CHECK_EQ(notesMatching(chorale, {{"keyDeg", {"7-"}}}), (Notes{"4f"}));
    CHECK_EQ(notesMatching(chorale, {{"keyDeg", {"3-"}}}), (Notes{"4b-"}));
    CHECK_EQ(notesMatching(chorale, {{"keyDeg", {"-"}}}), (Notes{"4f", "4b-"})); // an alteration alone, as in deg
    CHECK_EQ(notesMatching(chorale, {{"keyDeg", {"-"}}, {"mode", {"major"}}}), (Notes{"4b-"}));
}

TEST_CASE(matcher_key_change_is_where_a_voice_reaches_the_new_key) {
    // D major from line 6: the bass holds its note across the change, the tenor rests.
    std::istringstream score("**kern\t**kern\n*G:\t*G:\n4G\t4g\n2D\t4a\n*D:\t*D:\n.\t4r\n4A\t4d\n*-\t*-\n");
    HumdrumChorale chorale(score, "held", false);
    auto linesOfKeyChanges = [&](std::size_t voice) {
        std::vector<std::size_t> lines;
        for (const auto& m : AttributeMatcher("kern", {{.keys = {{"keyChange", {"true"}}}}}).findAll(chorale, voice)) {
            lines.push_back(m.startLineNumber);
        }
        return lines;
    };
    CHECK_EQ(linesOfKeyChanges(1), (std::vector<std::size_t>{7}));
    CHECK_EQ(linesOfKeyChanges(2), (std::vector<std::size_t>{6}));
}

TEST_CASE(matcher_key_change_moves_past_an_ornament_the_search_skips) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto keyChanges = [&](MatcherOptions options) {
        return AttributeMatcher("kern", {{.keys = {{"keyChange", {"true"}}}}}, options).findAll(chorale, 3);
    };
    const auto everyOnset = keyChanges({});
    const auto withoutOrnaments = keyChanges({.metweightSkipUnclassified = true});
    // The alto reaches the last key on an ornament: skipped, the note after it is where the key changes.
    REQUIRE(everyOnset.size() == 4u);
    REQUIRE(withoutOrnaments.size() == 4u);
    CHECK(withoutOrnaments.back().startPosition > everyOnset.back().startPosition);
}

TEST_CASE(matcher_key_change_is_none_at_the_first_word_of_a_verse) {
    // The second verse starts on the second note, in the new key: the first word of a walk changes no key.
    std::istringstream score("**kern\t**text\t**text\n*G:\t*\t*\n4g\tHerr\t.\n*D:\t*\t*\n4a\tGott\tLob\n*-\t*-\t*-\n");
    HumdrumChorale chorale(score, "verses", false);
    auto matches = AttributeMatcher("word", {{.keys = {{"keyChange", {"true"}}}}}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK(matches[0].verses.contains(1));
    CHECK(!matches[0].verses.contains(2));
}

TEST_CASE(matcher_key_change_is_the_first_note_in_a_new_key) {
    HumdrumChorale chorale = choraleInFourKeys();
    using Notes = std::vector<std::string>;
    CHECK_EQ(notesMatching(chorale, {{"keyChange", {"true"}}}), (Notes{"4e", "4f", "4b-"}));
    CHECK_EQ(notesMatching(chorale, {{"!keyChange", {"true"}}}), (Notes{"4g"}));
}

TEST_CASE(matcher_mode_fails_a_score_without_key_designation) {
    std::istringstream score("**kern\n*M4/4\n=1\n4c\n4d\n*-\n");
    HumdrumChorale chorale(score, "nokey", false);
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}}).findAll(chorale, 1).size(), std::size_t{2});
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"mode", {"major"}}}}}).findAll(chorale, 1).empty());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"!mode", {"major"}}}}}).findAll(chorale, 1).empty());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"key", {"*"}}}}}).findAll(chorale, 1).empty());
}

TEST_CASE(matcher_wildcard_of_mode_key_and_key_deg_asks_for_a_value) {
    std::istringstream score("**kern\n*G:\n4g\n*?:\n4a\n*-\n");
    HumdrumChorale chorale(score, "undefined", false);
    using Notes = std::vector<std::string>;
    CHECK_EQ(notesMatching(chorale, {{"key", {"*"}}}), (Notes{"4g", "4a"}));
    CHECK_EQ(notesMatching(chorale, {{"mode", {"*"}}}), (Notes{"4g"}));
    CHECK_EQ(notesMatching(chorale, {{"!keyDeg", {"*"}}}), (Notes{"4a"}));
}

// A part key checks a part of the value of its key: "mint.number": "2" is "mint": "2".
TEST_CASE(matcher_a_part_key_matches_like_its_whole_key_with_the_same_value) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const std::string& feature, const AttributeMap& keys, MatcherOptions options = {}) {
        return AttributeMatcher(feature, {{.keys = keys}}, options).findAll(chorale, 4).size();
    };
    struct Same { const char* part; const char* partValue; const char* whole; const char* wholeValue; };
    for (const Same& same : {Same{"mint.direction", "+", "mint", "+"}, Same{"mint.direction", "-", "mint", "-"},
                             Same{"mint.direction", "none", "mint", "P1"}, Same{"mint.number", "2", "mint", "2"},
                             Same{"mint.interval", "M2", "mint", "M2"}, Same{"kern.pitch", "g", "kern", "g"},
                             Same{"fb.numbers", "6 3", "fb", "6 3"}, Same{"hint-14.number", "10", "hint-14", "10"}}) {
        std::size_t whole = count("kern", {{same.whole, {same.wholeValue}}});
        CHECK(whole > 0);
        CHECK_EQ(count("kern", {{same.part, {same.partValue}}}), whole);
        CHECK_EQ(count("kern", {{std::string("!") + same.part, {same.partValue}}}), count("kern", {{std::string("!") + same.whole, {same.wholeValue}}}));
    }
    // The options of the key hold for its parts.
    MatcherOptions reduce{.hintReduceCompound = true};
    CHECK_EQ(count("kern", {{"hint-14.number", {"3"}}}, reduce), count("kern", {{"hint-14", {"3"}}}, reduce));
    MatcherOptions ignoreOctave{.kernIgnoreOctave = true};
    CHECK_EQ(count("kern", {{"kern.pitch", {"g"}}}, ignoreOctave), count("kern", {{"kern", {"g"}}}, ignoreOctave));
    // And so do comparisons.
    CHECK_EQ(count("mint", {{"mint.number", {{ComparisonOperator::GreaterThan, "3"}}}}),
             count("mint", {{"mint", {{ComparisonOperator::GreaterThan, "3"}}}}));
    CHECK_EQ(count("kern", {{"kern.pitch", {{ComparisonOperator::LessThan, "g"}}}}),
             count("kern", {{"kern", {{ComparisonOperator::LessThan, "g"}}}}));
}

TEST_CASE(matcher_part_keys_of_one_key_all_hold) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) { return AttributeMatcher("mint", {{.keys = keys}}).findAll(chorale, 4).size(); };
    // A step up is up, and a step.
    CHECK_EQ(count({{"mint.direction", {"+"}}, {"mint.number", {"2"}}}), count({{"mint", {"+2"}}}));
    // Up, and wider than a third: two conditions on the interval that one mint value cannot have both of.
    std::size_t upAndWide = count({{"mint.direction", {"+"}}, {"mint.number", {{ComparisonOperator::GreaterThan, "3"}}}});
    CHECK_EQ(upAndWide, count({{"mint", {{ComparisonOperator::GreaterThan, "+3"}}}}));
    // A part next to its negated whole key.
    CHECK_EQ(count({{"mint.number", {"2"}}, {"!mint", {"+2"}}}), count({{"mint", {"-2"}}}));
}

TEST_CASE(matcher_a_kern_voice_reference_reads_the_whole_note_and_kern_pitch_the_pitch) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) { return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 3).size(); };
    // kern: the same pitch as long as the tenor's note; kern.pitch: the same pitch alone, as kern did before.
    std::size_t sameNote = count({{"kern", {"@2"}}});
    std::size_t samePitch = count({{"kern.pitch", {"@2"}}});
    REQUIRE(samePitch > 0);
    CHECK(sameNote < samePitch);
    CHECK_EQ(sameNote, count({{"kern.pitch", {"@2"}}, {"duration", {"@2"}}}));
    // A comparison is of the pitch under both.
    PatternValue higher(ComparisonOperator::GreaterThan, "@2");
    CHECK_EQ(count({{"kern", {higher}}}), count({{"kern.pitch", {higher}}}));
    // A rest is no note: two voices resting together are not the same note, under kern or kern.pitch.
    HumdrumChorale rests(FIXTURE_CHORALE("chor006"));
    REQUIRE(!AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"r"}}}}}).findAll(rests, 3).empty());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"@2"}}}}}).findAll(rests, 3).size() ==
          AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"@2"}}, {"!kern", {"r"}}}}}).findAll(rests, 3).size());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern.pitch", {"@2"}}, {"kern", {"r"}}}}}).findAll(rests, 3).empty());
}

// Position references: a value that names an earlier position of the pattern ("#1", "$start") and stands for what
// the score has there, see PositionReference.hpp.
namespace {

// The pitch of the note the kern spine of `voice` has on `line`, register included; empty for a rest.
std::string pitchAt(const HumdrumChorale& chorale, std::size_t voice, std::size_t line) {
    hum::HTp tok = chorale.tokenAtLine("kern", voice, static_cast<int>(line));
    if (!tok || tok->isRest()) return "";
    std::string pitch;
    for (char c : std::string(*tok)) {
        if ((c >= 'A' && c <= 'G') || (c >= 'a' && c <= 'g') || c == '#' || c == '-' || c == 'n') pitch += c;
    }
    return pitch;
}

} // namespace

TEST_CASE(matcher_reference_holds_a_note_against_the_note_of_an_earlier_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // A neighbour note on any pitch: a step away and a step back to the note it started from.
    AttributeMatcher steps("kern", {PatternPosition{.keys = {{"kern", {"*"}}}},
                                    PatternPosition{.keys = {{"mint", {"2"}}}},
                                    PatternPosition{.keys = {{"mint", {"2"}}}}});
    AttributeMatcher back("kern", {PatternPosition{.keys = {{"kern", {"*"}}}},
                                   PatternPosition{.keys = {{"mint", {"2"}}}},
                                   PatternPosition{.keys = {{"kern.pitch", {"#1"}}, {"mint", {"2"}}}}});
    AttributeMatcher away("kern", {PatternPosition{.keys = {{"kern", {"*"}}}},
                                   PatternPosition{.keys = {{"mint", {"2"}}}},
                                   PatternPosition{.keys = {{"!kern.pitch", {"#1"}}, {"mint", {"2"}}}}});
    const auto all = steps.findAll(chorale, 4);
    const auto neighbours = back.findAll(chorale, 4);
    REQUIRE(!neighbours.empty());
    std::size_t expected = 0;
    for (const auto& m : all) {
        if (pitchAt(chorale, 4, m.positionOnsets[0].line) == pitchAt(chorale, 4, m.positionOnsets[2].line)) ++expected;
    }
    CHECK_EQ(neighbours.size(), expected);
    for (const auto& m : neighbours) {
        CHECK_EQ(pitchAt(chorale, 4, m.positionOnsets[0].line), pitchAt(chorale, 4, m.positionOnsets[2].line));
    }
    // Negated, it is a different note than at the first position, and together they are every two steps.
    CHECK_EQ(neighbours.size() + away.findAll(chorale, 4).size(), all.size());
}

TEST_CASE(matcher_reference_to_kern_reads_the_rhythm_and_the_pitch) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    AttributeMatcher pairs("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"kern", {"*"}}}}});
    AttributeMatcher sameNote("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"kern", {"#1"}}}}});
    AttributeMatcher samePitch("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"kern.pitch", {"#1"}}}}});
    std::size_t notes = 0;
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        // The same pitch, or both rests, and as long as the first.
        std::size_t expectedNote = 0;
        std::size_t expectedPitch = 0;
        for (const auto& m : pairs.findAll(chorale, voice)) {
            std::string first = pitchAt(chorale, voice, m.positionOnsets[0].line);
            std::string second = pitchAt(chorale, voice, m.positionOnsets[1].line);
            if (first == second && m.positionOnsets[0].duration == m.positionOnsets[1].duration) ++expectedNote;
            if (!first.empty() && first == second) ++expectedPitch;
        }
        CHECK_EQ(sameNote.findAll(chorale, voice).size(), expectedNote);
        CHECK_EQ(samePitch.findAll(chorale, voice).size(), expectedPitch);
        notes += expectedNote;
    }
    CHECK(notes > 0);
}

TEST_CASE(matcher_reference_by_name_is_the_reference_by_number) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher byNumber("kern", {PatternPosition{.keys = {{"kern", {"*"}}}},
                                       PatternPosition{.keys = {{"mint", {"2"}}}},
                                       PatternPosition{.keys = {{"kern", {"#1"}}}}});
    AttributeMatcher byName("kern", {PatternPosition{.keys = {{"as", {"$start"}}, {"kern", {"*"}}}},
                                     PatternPosition{.keys = {{"mint", {"2"}}}},
                                     PatternPosition{.keys = {{"kern", {"$start"}}}}});
    const auto numbered = byNumber.findAll(chorale, 4);
    const auto named = byName.findAll(chorale, 4);
    REQUIRE(!numbered.empty());
    REQUIRE(numbered.size() == named.size());
    for (std::size_t i = 0; i < numbered.size(); ++i) CHECK_EQ(numbered[i].startLineNumber, named[i].startLineNumber);
}

TEST_CASE(matcher_reference_reads_a_harmonic_interval_into_the_figures_of_fb) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The chord at the second position has the interval soprano and bass formed at the first, within the octave.
    AttributeMatcher pairs("kern", {PatternPosition{.keys = {{"hint-14", {"*"}}}}, PatternPosition{.keys = {{"fb", {"*"}}}}});
    AttributeMatcher inChord("kern", {PatternPosition{.keys = {{"hint-14", {"*"}}}}, PatternPosition{.keys = {{"fb", {"#1.hint-14"}}}}});
    std::size_t expected = 0;
    for (const auto& m : pairs.findAll(chorale, 1)) {
        hum::HTp hint = chorale.tokenAtLine("hint-14", 1, static_cast<int>(m.positionOnsets[0].line));
        hum::HTp fb = chorale.tokenAtLine("fb", 1, static_cast<int>(m.positionOnsets[1].line));
        REQUIRE(hint && fb);
        std::istringstream figures{std::string(*fb)};
        const std::string interval = choralesearch::reduceHintInterval(std::string(*hint));
        for (std::string figure; figures >> figure;) {
            if (figure == interval) { ++expected; break; }
        }
    }
    std::size_t found = inChord.findAll(chorale, 1).size();
    CHECK(found > 0);
    CHECK_EQ(found, expected);
    // The number alone finds the figure of any quality.
    AttributeMatcher number("kern", {PatternPosition{.keys = {{"hint-14", {"*"}}}},
                                     PatternPosition{.keys = {{"fb.numbers", {"#1.hint-14.number"}}}}});
    CHECK(number.findAll(chorale, 1).size() >= found);
}

TEST_CASE(matcher_reference_reads_the_figures_of_fb_with_or_without_their_quality) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto figuresAt = [&](std::size_t line, bool numbersOnly) {
        std::vector<std::string> figures;
        std::istringstream tokens{std::string(*chorale.tokenAtLine("fb", 1, static_cast<int>(line)))};
        for (std::string figure; tokens >> figure;) {
            figures.push_back(numbersOnly ? figure.substr(figure.find_first_of("0123456789")) : figure);
        }
        return figures;
    };
    // A value of fb asks for figures the chord has at least, so the second chord has every figure of the first.
    auto expected = [&](bool numbersOnly) {
        std::size_t count = 0;
        for (const auto& m : AttributeMatcher("kern", {PatternPosition{.keys = {{"fb", {"*"}}}},
                                                       PatternPosition{.keys = {{"fb", {"*"}}}}}).findAll(chorale, 1)) {
            std::vector<std::string> first = figuresAt(m.positionOnsets[0].line, numbersOnly);
            std::vector<std::string> second = figuresAt(m.positionOnsets[1].line, numbersOnly);
            if (std::all_of(first.begin(), first.end(), [&](const std::string& f) {
                    return std::find(second.begin(), second.end(), f) != second.end();
                })) ++count;
        }
        return count;
    };
    auto count = [&](const char* key) {
        return AttributeMatcher("kern", {PatternPosition{.keys = {{"fb", {"*"}}}},
                                         PatternPosition{.keys = {{key, {"#1"}}}}}).findAll(chorale, 1).size();
    };
    REQUIRE(expected(false) > 0);
    CHECK_EQ(count("fb"), expected(false));
    CHECK_EQ(count("fb.numbers"), expected(true));
    CHECK(count("fb.numbers") > count("fb"));
}

TEST_CASE(matcher_reference_reads_the_key_the_mode_and_the_degree_of_the_key) {
    // chor009 modulates from G major to D major, A minor, E minor and back.
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    AttributeMatcher pairs("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"kern", {"*"}}}}});
    for (const char* key : {"key", "mode", "keyDeg"}) {
        AttributeMatcher same("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{key, {"#1"}}}}});
        AttributeMatcher other("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{std::string("!") + key, {"#1"}}}}});
        std::size_t expected = 0;
        const auto all = pairs.findAll(chorale, 4);
        for (const auto& m : all) {
            const auto* first = chorale.keyContextAtLine(static_cast<int>(m.positionOnsets[0].line));
            const auto* second = chorale.keyContextAtLine(static_cast<int>(m.positionOnsets[1].line));
            REQUIRE(first && second);
            const std::string k = key;
            auto value = [&](const auto* c) { return k == "key" ? c->key : k == "mode" ? c->mode : c->keyDeg; };
            if (value(first) == value(second)) ++expected;
        }
        std::size_t found = same.findAll(chorale, 4).size();
        CHECK_EQ(found, expected);
        CHECK(found < all.size()); // the soprano crosses a modulation
        CHECK_EQ(found + other.findAll(chorale, 4).size(), all.size());
    }
}

TEST_CASE(matcher_reference_reads_the_pitch_class_with_the_octave_ignored) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    MatcherOptions ignoreOctave{.kernIgnoreOctave = true};
    std::vector<PatternPosition> pattern = {PatternPosition{.keys = {{"kern", {"*"}}}},
                                            PatternPosition{.keys = {{"kern", {"*"}}}},
                                            PatternPosition{.keys = {{"kern.pitch", {"#1"}}}}};
    std::size_t sameNote = AttributeMatcher("kern", pattern).findAll(chorale, 1).size();
    std::size_t samePitchClass = AttributeMatcher("kern", pattern, ignoreOctave).findAll(chorale, 1).size();
    REQUIRE(sameNote > 0);
    // The bass leaps to the octave of a note it just left more than once.
    CHECK(samePitchClass > sameNote);
}

TEST_CASE(matcher_reference_compares_the_duration_with_an_earlier_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher pairs("kern", {PatternPosition{.keys = {{"duration", {"*"}}}}, PatternPosition{.keys = {{"duration", {"*"}}}}});
    AttributeMatcher longer("kern", {PatternPosition{.keys = {{"duration", {"*"}}}},
                                     PatternPosition{.keys = {{"duration", {{ComparisonOperator::GreaterThan, "#1"}}}}}});
    AttributeMatcher shorter("kern", {PatternPosition{.keys = {{"duration", {"*"}}}},
                                      PatternPosition{.keys = {{"duration", {{ComparisonOperator::LessThan, "#1"}}}}}});
    AttributeMatcher same("kern", {PatternPosition{.keys = {{"duration", {"*"}}}}, PatternPosition{.keys = {{"duration", {"#1"}}}}});
    const auto all = pairs.findAll(chorale, 2);
    std::size_t expectedLonger = 0;
    for (const auto& m : all) {
        if (m.positionOnsets[1].duration > m.positionOnsets[0].duration) ++expectedLonger;
    }
    REQUIRE(expectedLonger > 0);
    CHECK_EQ(longer.findAll(chorale, 2).size(), expectedLonger);
    CHECK_EQ(longer.findAll(chorale, 2).size() + shorter.findAll(chorale, 2).size() + same.findAll(chorale, 2).size(), all.size());
}

TEST_CASE(matcher_reference_reads_a_part_of_a_melodic_interval) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& second) {
        return AttributeMatcher("mint", {PatternPosition{.keys = {{"mint", {"*"}}}}, {.keys = second}}).findAll(chorale, 1).size();
    };
    std::size_t all = count({{"mint", {"*"}}});
    // The same direction as the step before, or another one: every pair of intervals is one or the other,
    // except where the first has no direction to read (the first note of the voice), which fails the plain
    // reference and holds under the negation.
    std::size_t sameDirection = count({{"mint.direction", {"#1"}}});
    REQUIRE(sameDirection > 0);
    CHECK_EQ(sameDirection + count({{"!mint.direction", {"#1"}}}), all);
    // The same number is wider than the same interval, which is wider than the same directed interval.
    std::size_t sameNumber = count({{"mint.number", {"#1"}}});
    std::size_t sameInterval = count({{"mint.interval", {"#1"}}});
    std::size_t sameStep = count({{"mint", {"#1"}}});
    CHECK(sameNumber >= sameInterval);
    CHECK(sameInterval >= sameStep);
    CHECK(sameStep > 0);
    // Direction and number together are the directed number.
    std::size_t directedNumber = count({{"mint.direction", {"#1"}}, {"mint.number", {"#1"}}});
    CHECK(directedNumber >= sameStep);
    CHECK(directedNumber <= sameNumber);
    // And the interval with the direction of the first, the other way round: the same interval back.
    CHECK(count({{"mint.interval", {"#1"}}, {"!mint.direction", {"#1"}}}) <= sameInterval);
}

TEST_CASE(matcher_reference_compares_an_interval_with_the_interval_of_an_earlier_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& second) {
        return AttributeMatcher("mint", {PatternPosition{.keys = {{"mint", {"*"}}}}, {.keys = second}}).findAll(chorale, 4).size();
    };
    std::size_t withInterval = count({{"mint.number", {"#1"}}}) + count({{"!mint.number", {"#1"}}});
    std::size_t wider = count({{"mint.interval", {{ComparisonOperator::GreaterThan, "#1"}}}});
    std::size_t narrower = count({{"mint.interval", {{ComparisonOperator::LessThan, "#1"}}}});
    std::size_t asWide = count({{"mint.interval", {"#1"}}});
    REQUIRE(wider > 0);
    // Where both have an interval, the second is wider, narrower or as wide as the first.
    CHECK_EQ(wider + narrower + asWide, withInterval - count({{"!mint.number", {"#1"}}}) + count({{"!mint.number", {"#1"}}}) - 1);
}

TEST_CASE(matcher_reference_reads_a_harmonic_interval_at_an_earlier_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& second, std::size_t voice = 1) {
        return AttributeMatcher("kern", {PatternPosition{.keys = {{"hint-14", {"*"}}}}, {.keys = second}}, {}).findAll(chorale, voice).size();
    };
    std::size_t all = count({{"hint-14", {"*"}}});
    std::size_t same = count({{"hint-14", {"#1"}}});
    REQUIRE(same > 0);
    CHECK_EQ(same + count({{"!hint-14", {"#1"}}}), all);
    CHECK(count({{"hint-14.number", {"#1"}}}) >= same);
    // The number of a melodic interval is a harmonic interval's number too.
    CHECK(count({{"hint-14.number", {"#1.mint.number"}}}) <= count({{"hint-14", {"*"}}}));
    // hint-<voice> is the pair the walked voice makes with that voice.
    AttributeMatcher relative("kern", {PatternPosition{.keys = {{"hint-1", {"*"}}}}, PatternPosition{.keys = {{"hint-1", {"#1"}}}}});
    CHECK_EQ(relative.findAll(chorale, 4).size(), same);
}

TEST_CASE(matcher_reference_reads_the_other_spines_too) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const std::string& key) {
        std::size_t same = AttributeMatcher("kern", {PatternPosition{.keys = {{key, {"*"}}}},
                                                     PatternPosition{.keys = {{key, {"#1"}}}}}).findAll(chorale, 3).size();
        std::size_t other = AttributeMatcher("kern", {PatternPosition{.keys = {{key, {"*"}}}},
                                                      PatternPosition{.keys = {{"!" + key, {"#1"}}}}}).findAll(chorale, 3).size();
        std::size_t all = AttributeMatcher("kern", {PatternPosition{.keys = {{key, {"*"}}}},
                                                    PatternPosition{.keys = {{key, {"*"}}}}}).findAll(chorale, 3).size();
        CHECK_EQ(same + other, all);
        return same;
    };
    CHECK(count("deg") > 0);
    CHECK(count("fermata") > 0);
    CHECK(count("fb") > 0);
    // Two notes in a row on the same metric weight are rare in a chorale of quarters, but the two halves add up.
    count("metweight");
}

TEST_CASE(matcher_reference_may_read_its_own_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    auto count = [&](const AttributeMap& keys) { return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 4).size(); };
    // The note of the position itself, which every note is; a rest has no pitch to read.
    // The whole note too; a rest is no note and reads nothing.
    CHECK_EQ(count({{"duration", {"4"}}, {"kern", {"#1"}}}), count({{"duration", {"4"}}, {"!kern", {"r"}}}));
    CHECK_EQ(count({{"duration", {"4"}}, {"kern.pitch", {"#1"}}}), count({{"duration", {"4"}}, {"!kern", {"r"}}}));
    CHECK_EQ(count({{"duration", {"4"}}, {"!kern.pitch", {"#1"}}}), count({{"duration", {"4"}}, {"kern", {"r"}}}));
}

TEST_CASE(matcher_reference_to_nothing_matches_nothing_and_holds_negated) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    auto count = [&](const std::vector<PatternPosition>& pattern) { return AttributeMatcher("kern", pattern).findAll(chorale, 4).size(); };
    std::size_t afterRest = count({PatternPosition{.keys = {{"kern", {"r"}}}}, PatternPosition{.keys = {{"kern", {"*"}}}}});
    REQUIRE(afterRest > 0);
    // A rest has no pitch: the note after it is not that pitch, and so it is "not that pitch".
    CHECK_EQ(count({PatternPosition{.keys = {{"kern", {"r"}}}}, PatternPosition{.keys = {{"kern.pitch", {"#1"}}}}}), std::size_t{0});
    CHECK_EQ(count({PatternPosition{.keys = {{"kern", {"r"}}}}, PatternPosition{.keys = {{"!kern.pitch", {"#1"}}}}}), afterRest);
    // A literal next to the reference is still a choice of its own.
    CHECK_EQ(count({PatternPosition{.keys = {{"kern", {"r"}}}}, PatternPosition{.keys = {{"kern.pitch", {"#1", "*"}}}}}), afterRest);
}

TEST_CASE(matcher_reference_to_a_duration_is_judged_on_the_single_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // A reference names no length to divide notes up by or add them up to, so the options leave it alone.
    std::vector<PatternPosition> pattern = {PatternPosition{.keys = {{"duration", {"*"}}}}, PatternPosition{.keys = {{"duration", {"#1"}}}}};
    MatcherOptions split{.durationAllowSplitNotes = true};
    MatcherOptions merged{.durationAllowMergedNotes = true};
    std::size_t plain = AttributeMatcher("kern", pattern).findAll(chorale, 2).size();
    CHECK_EQ(AttributeMatcher("kern", pattern, split).findAll(chorale, 2).size(), plain);
    CHECK_EQ(AttributeMatcher("kern", pattern, merged).findAll(chorale, 2).size(), plain);
}

TEST_CASE(matcher_reference_reads_the_length_a_split_run_took) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    MatcherOptions split{.durationAllowSplitNotes = true};
    // The second note is as long as the first one, which may be written as repeated shorter notes: a half note of
    // two quarters is a half note to the reference, as it is to the pattern.
    AttributeMatcher halves("kern", {PatternPosition{.keys = {{"duration", {"2"}}}}, PatternPosition{.keys = {{"duration", {"2"}}}}}, split);
    AttributeMatcher asLong("kern", {PatternPosition{.keys = {{"duration", {"2"}}}}, PatternPosition{.keys = {{"duration", {"#1"}}}}}, split);
    const auto expected = halves.findAll(chorale, 1);
    const auto found = asLong.findAll(chorale, 1);
    // The reference does not split the second note, so it finds the written half notes among them.
    std::size_t written = 0;
    for (const auto& m : expected) {
        hum::HTp second = chorale.tokenAtLine("kern", 1, static_cast<int>(m.positionOnsets[1].line));
        if (second && second->getTiedDuration() == 2) ++written;
    }
    CHECK_EQ(found.size(), written);
    REQUIRE(!found.empty());
    for (const auto& m : found) CHECK(m.positionOnsets[0].duration == 2);
}

TEST_CASE(matcher_reference_reads_a_merged_run_as_the_re_attacks_it_describes) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    MatcherOptions merged{.durationAllowMergedNotes = true};
    // Two quarters on the same note, also written as one half note: the second re-attacks the first, which is the
    // note's pitch again and a unison, and a reference to the first position reads that note.
    AttributeMatcher samePitch("kern", {PatternPosition{.keys = {{"duration", {"4"}}}},
                                        PatternPosition{.keys = {{"duration", {"4"}}, {"kern", {"#1"}}}}}, merged);
    AttributeMatcher unison("kern", {PatternPosition{.keys = {{"duration", {"4"}}}},
                                     PatternPosition{.keys = {{"duration", {"4"}}, {"mint", {"P1"}}}}}, merged);
    CHECK_EQ(samePitch.findAll(chorale, 2).size(), unison.findAll(chorale, 2).size());
    // A later position reads the share of the note the merged position claimed, and the unison into it: the bass
    // of chor001 holds a half note from quarter 19 and repeats it as a quarter at 21, which is two quarters on the
    // note, then a third one as long as the second and a unison like the second.
    HumdrumChorale chor001(FIXTURE_CHORALE("chor001"));
    AttributeMatcher shares("kern", {PatternPosition{.keys = {{"duration", {"4"}}}},
                                     PatternPosition{.keys = {{"duration", {"4"}}}},
                                     PatternPosition{.keys = {{"duration", {"#2"}}, {"mint", {"#2.mint"}}}}}, merged);
    const auto found = shares.findAll(chor001, 1);
    bool foundTheHalf = std::any_of(found.begin(), found.end(), [](const auto& m) {
        return m.startPosition == 19 && m.positionOnsets[1].position == 19 && m.positionOnsets[2].position == 21;
    });
    CHECK(foundTheHalf);
    // Without the option the half note is one onset, and the pattern finds nothing there.
    AttributeMatcher unmerged("kern", {PatternPosition{.keys = {{"duration", {"4"}}}},
                                       PatternPosition{.keys = {{"duration", {"4"}}}},
                                       PatternPosition{.keys = {{"duration", {"#2"}}, {"mint", {"#2.mint"}}}}});
    const auto plain = unmerged.findAll(chor001, 1);
    CHECK(std::none_of(plain.begin(), plain.end(), [](const auto& m) { return m.startPosition == 19; }));
}

TEST_CASE(matcher_reference_reads_what_the_walk_sees_across_a_skipped_ornament) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    MatcherOptions skip{.metweightSkipUnclassified = true};
    // With ornaments skipped, the duration and the interval read are the ones the walk measures: the pattern
    // reading them finds what the pattern writing them out finds.
    AttributeMatcher read("kern", {PatternPosition{.keys = {{"duration", {"4"}}}},
                                   PatternPosition{.keys = {{"duration", {"#1"}}, {"mint.number", {"#1"}}}}}, skip);
    AttributeMatcher written("kern", {PatternPosition{.keys = {{"duration", {"4"}}}},
                                      PatternPosition{.keys = {{"duration", {"4"}}, {"mint.number", {"#1"}}}}}, skip);
    CHECK_EQ(read.findAll(chorale, 4).size(), written.findAll(chorale, 4).size());
    CHECK(read.findAll(chorale, 4).size() > 0);
}

TEST_CASE(matcher_leaves_the_name_of_a_position_out_of_the_match) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher named("kern", {PatternPosition{.keys = {{"as", {"$a"}}}}, PatternPosition{.keys = {{"as", {"$b"}}, {"kern", {"*"}}}}});
    AttributeMatcher plain("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"kern", {"*"}}}}});
    CHECK_EQ(named.findAll(chorale, 4).size(), plain.findAll(chorale, 4).size());
}

TEST_CASE(matcher_refuses_a_position_reference_it_cannot_read) {
    auto build = [](const std::vector<PatternPosition>& pattern) { return AttributeMatcher("kern", pattern); };
    CHECK_NOTHROW(build({PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"kern", {"#1"}}}}}));
    CHECK_NOTHROW(build({PatternPosition{.keys = {{"as", {"$a"}}, {"kern", {"*"}}}}, PatternPosition{.keys = {{"kern", {"$a"}}}}}));
    CHECK_THROWS(build({PatternPosition{.keys = {{"kern", {"#2"}}}}, PatternPosition{.keys = {{"kern", {"*"}}}}}));           // a later position
    CHECK_THROWS(build({PatternPosition{.keys = {{"kern", {"#0"}}}}}));                                          // counted from 1
    CHECK_THROWS(build({PatternPosition{.keys = {{"kern", {"$a"}}}}}));                                          // no such name
    CHECK_THROWS(build({PatternPosition{.keys = {{"as", {"a"}}, {"kern", {"*"}}}}}));                            // no name
    CHECK_THROWS(build({PatternPosition{.keys = {{"as", {"$a"}}}}, PatternPosition{.keys = {{"as", {"$a"}}}}}));              // a name once
    CHECK_THROWS(build({PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"phrase", {"#1"}}}}}));         // no value to read
    CHECK_THROWS(build({PatternPosition{.keys = {{"kern", {"*"}}}}, PatternPosition{.keys = {{"deg", {"#1.mint"}}}}}));       // another kind
    CHECK_THROWS(build({PatternPosition{.keys = {{"mint", {"*"}}}},
                        PatternPosition{.keys = {{"mint", {"#1.mint.number"}}}}})); // a part under its whole key
    CHECK_THROWS(build({PatternPosition{.keys = {{"kern", {"*"}}}},
                        PatternPosition{.keys = {{"deg", {{ComparisonOperator::GreaterThan, "#1"}}}}}})); // not ordered
    CHECK_THROWS(build({PatternPosition{.keys = {{"mint", {"*"}}}},
                        PatternPosition{.keys = {{"mint.direction", {{ComparisonOperator::GreaterThan, "#1"}}}}}})); // no size
}

TEST_CASE(matcher_driven_by_key_walks_the_key_regions) {
    // Phrases end at 2, 4 and 6: G major up to 2 (line 3), E minor up to 3 (line 6), G major again to the end (line 8).
    std::istringstream score("**kern\n*G:\n4g\n4a;\n*e:\n4b\n*G:\n4c;\n4d\n4e;\n*-\n");
    HumdrumChorale chorale(score, "return", false);
    auto regionsMatching = [&](const AttributeMap& keys) {
        std::vector<std::size_t> lines;
        for (const auto& m : AttributeMatcher("key", {{.keys = keys}}).findAll(chorale, 1)) lines.push_back(m.startLineNumber);
        return lines;
    };
    using Lines = std::vector<std::size_t>;
    CHECK_EQ(regionsMatching({{"key", {"*"}}}), (Lines{3, 6, 8}));
    CHECK_EQ(regionsMatching({{"keyDeg", {"6"}}}), (Lines{6}));
    CHECK_EQ(regionsMatching({{"keyChange", {"true"}}}), (Lines{6, 8}));

    auto matches = AttributeMatcher("key", {{.keys = {{"key", {"G"}}}}, {.keys = {{"key", {"e"}}}}, {.keys = {{"key", {"G"}}}}}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK_EQ(matches[0].startLineNumber, std::size_t{3});
    CHECK_EQ(matches[0].endLineNumber, std::size_t{10});
}

TEST_CASE(matcher_driven_by_key_asks_the_region_for_its_length_and_its_phrases) {
    // Phrases end at 2, 4 and 6: G major up to 2 (line 3), E minor up to 3 (line 6), G major again to the end (line 8).
    std::istringstream score("**kern\n*G:\n4g\n4a;\n*e:\n4b\n*G:\n4c;\n4d\n4e;\n*-\n");
    HumdrumChorale chorale(score, "return", false);
    auto regionsMatching = [&](const AttributeMap& keys) {
        std::vector<std::size_t> lines;
        for (const auto& m : AttributeMatcher("key", {{.keys = keys}}).findAll(chorale, 1)) lines.push_back(m.startLineNumber);
        return lines;
    };
    using Lines = std::vector<std::size_t>;
    CHECK_EQ(regionsMatching({{"duration", {"4"}}}), (Lines{6}));
    CHECK_EQ(regionsMatching({{"duration", {PatternValue(ComparisonOperator::GreaterThan, "4")}}}), (Lines{3, 8}));
    CHECK_EQ(regionsMatching({{"fermata", {"false"}}}), (Lines{6}));
    CHECK_EQ(regionsMatching({{"phrase", {"choraleStart"}}}), (Lines{3}));
    CHECK_EQ(regionsMatching({{"phrase", {"choraleEnd"}}}), (Lines{8}));
    CHECK_EQ(regionsMatching({{"!phrase", {"end"}}}), (Lines{6}));
}

TEST_CASE(matcher_driven_by_key_split_at_phrases_starts_a_region_with_every_phrase) {
    // Phrases end at 2, 4 and 6: G major up to 2 (line 3), E minor up to 3 (line 6), G major again to the end (line 8).
    std::istringstream score("**kern\n*G:\n4g\n4a;\n*e:\n4b\n*G:\n4c;\n4d\n4e;\n*-\n");
    HumdrumChorale chorale(score, "return", false);
    MatcherOptions split{.keySplitAtPhrases = true};
    std::vector<std::size_t> lines;
    for (const auto& m : AttributeMatcher("key", {{.keys = {{"keyChange", {"false"}}}}}, split).findAll(chorale, 1)) {
        lines.push_back(m.startLineNumber);
    }
    CHECK_EQ(lines, (std::vector<std::size_t>{3, 9}));
    // The second phrase starts in E minor and ends in G major.
    auto phrases = AttributeMatcher("key",
                                    {{.keys = {{"phrase", {"start"}}, {"keyDeg", {"6"}}}}, {.keys = {{"phrase", {"end"}}, {"key", {"G"}}}}},
                                    split)
                       .findAll(chorale, 1);
    REQUIRE(phrases.size() == 1u);
    CHECK_EQ(phrases[0].startLineNumber, std::size_t{6});
    CHECK_EQ(phrases[0].endLineNumber, std::size_t{8});
}

TEST_CASE(matcher_driven_by_key_split_at_phrases_finds_a_phrase_leaving_its_key_somewhere_in_between) {
    // One phrase in G major, A minor, E minor and back in G major.
    std::istringstream score("**kern\n*G:\n4g\n*a:\n4a\n*e:\n4b\n*G:\n4g;\n*-\n");
    HumdrumChorale chorale(score, "away", false);
    const choralesearch::PatternRepeat any{};
    const std::vector<PatternPosition> pattern = {
        {.keys = {{"as", {"$x"}}, {"phrase", {"start"}}, {"!phrase", {"end"}}}},
        {.keys = {{"!phrase", {"end"}}}, .repeat = any},
        {.keys = {{"!key", {"$x.key"}}, {"!phrase", {"end"}}}},
        {.keys = {{"!phrase", {"end"}}}, .repeat = any},
        {.keys = {{"phrase", {"end"}}, {"key", {"$x.key"}}}},
    };
    auto matches = AttributeMatcher("key", pattern, {.keySplitAtPhrases = true}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK_EQ(matches[0].startLineNumber, std::size_t{3});
    CHECK_EQ(matches[0].endLineNumber, std::size_t{9});
}

TEST_CASE(matcher_driven_by_key_reads_the_regions_once_in_the_soprano) {
    std::istringstream score("**kern\t**kern\n*G:\t*G:\n4G\t4g\n*D:\t*D:\n4D\t4a\n*-\t*-\n");
    HumdrumChorale chorale(score, "two", false);
    CHECK(AttributeMatcher("key", {{.keys = {{"key", {"*"}}}}}).findAll(chorale, 1).empty());
    CHECK_EQ(AttributeMatcher("key", {{.keys = {{"key", {"*"}}}}}).findAll(chorale, 2).size(), std::size_t{2});
}

// Or a query passes the validation and silently finds nothing.
TEST_CASE(matcher_driven_by_key_answers_every_key_that_describes_a_key_region) {
    // Phrases end at 2, 4 and 6: G major up to 2 (line 3), E minor up to 3 (line 6), G major again to the end (line 8).
    std::istringstream score("**kern\n*G:\n4g\n4a;\n*e:\n4b\n*G:\n4c;\n4d\n4e;\n*-\n");
    HumdrumChorale chorale(score, "return", false);
    for (const choralesearch::PatternKey& patternKey : choralesearch::patternKeys()) {
        if (patternKey.coversQueryKey) {
            CHECK(!patternKey.describesKeyRegion);
            continue;
        }
        const std::vector<PatternPosition> anyValue = {{.keys = {{patternKey.name, {"*"}}}}};
        if (!patternKey.describesKeyRegion) {
            CHECK_THROWS(AttributeMatcher("key", anyValue));
            continue;
        }
        CHECK_EQ(AttributeMatcher("key", anyValue).findAll(chorale, 1).size(), chorale.keyRegions().size());
    }
}

TEST_CASE(matcher_driven_by_key_rejects_what_a_region_cannot_be_asked) {
    CHECK_THROWS(AttributeMatcher("key", {{.keys = {{"deg", {"1"}}}}}));
    MatcherOptions skip{.metweightSkipUnclassified = true};
    CHECK_THROWS(AttributeMatcher("key", {{.keys = {{"key", {"*"}}}}}, skip));
}

TEST_CASE(matcher_driven_by_deg_walks_the_notes_of_an_undefined_key) {
    // The degrees as humlib's deg writes them: none under the undefined key of lines 6 and 7, and none for the tied
    // part of the last note.
    std::istringstream score("**kern\t**deg\n*G:\t*G:\n4e\t6\n4f#\t7\n*?:\t*?:\n4a\t.\n4b;\t.\n*D:\t*D:\n4c#\t7\n[4d\t1\n4d]\t.\n*-\t*-\n");
    HumdrumChorale chorale(score, "undefined", false);
    auto linesDrivenByDeg = [&](const std::vector<PatternPosition>& pattern) {
        std::vector<std::size_t> lines;
        for (const auto& m : AttributeMatcher("deg", pattern).findAll(chorale, 1)) lines.push_back(m.startLineNumber);
        return lines;
    };
    using Lines = std::vector<std::size_t>;
    // The tied part of the last note is no note of its own.
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"kern", {"*"}}}}}), (Lines{3, 4, 6, 7, 9, 10}));
    // Two notes with the notes of the undefined key between them do not follow each other.
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"deg", {"7"}}}}, {.keys = {{"deg", {"7"}}}}}), Lines{});
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"fermata", {"true"}}}}, {.keys = {{"deg", {"7"}}, {"keyChange", {"true"}}}}}), (Lines{7}));
}

TEST_CASE(matcher_driven_by_deg_finds_no_degree_at_a_note_of_an_undefined_key) {
    // The degrees as humlib's deg writes them: none under the undefined key of lines 6 and 7, and none for the tied
    // part of the last note.
    std::istringstream score("**kern\t**deg\n*G:\t*G:\n4e\t6\n4f#\t7\n*?:\t*?:\n4a\t.\n4b;\t.\n*D:\t*D:\n4c#\t7\n[4d\t1\n4d]\t.\n*-\t*-\n");
    HumdrumChorale chorale(score, "undefined", false);
    auto linesDrivenByDeg = [&](const std::vector<PatternPosition>& pattern) {
        std::vector<std::size_t> lines;
        for (const auto& m : AttributeMatcher("deg", pattern).findAll(chorale, 1)) lines.push_back(m.startLineNumber);
        return lines;
    };
    using Lines = std::vector<std::size_t>;
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"deg", {"*"}}}}}), (Lines{3, 4, 9, 10}));
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"!deg", {"7"}}}}}), (Lines{3, 10}));
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"key", {"?"}}}}}), (Lines{6, 7}));
}

TEST_CASE(matcher_driven_by_deg_measures_a_note_before_an_undefined_key_by_itself) {
    // The degrees as humlib's deg writes them: none under the undefined key of lines 6 and 7, and none for the tied
    // part of the last note.
    std::istringstream score("**kern\t**deg\n*G:\t*G:\n4e\t6\n4f#\t7\n*?:\t*?:\n4a\t.\n4b;\t.\n*D:\t*D:\n4c#\t7\n[4d\t1\n4d]\t.\n*-\t*-\n");
    HumdrumChorale chorale(score, "undefined", false);
    auto linesDrivenByDeg = [&](const std::vector<PatternPosition>& pattern) {
        std::vector<std::size_t> lines;
        for (const auto& m : AttributeMatcher("deg", pattern).findAll(chorale, 1)) lines.push_back(m.startLineNumber);
        return lines;
    };
    using Lines = std::vector<std::size_t>;
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"deg", {"7"}}, {"duration", {"4"}}}}}), (Lines{4, 9}));
    CHECK_EQ(linesDrivenByDeg({{.keys = {{"deg", {"1"}}, {"duration", {"2"}}}}}), (Lines{10}));
}

TEST_MAIN()


// "phrase" pattern key against the fixtures. Every voice of a fixture ends its phrases on a fermata and
// the piece closes on one, so a phrase starts at the first note and after every fermata but the last,
// and ends on every fermata.
TEST_CASE(matcher_phrase_start_is_the_first_note_and_the_note_after_each_fermata) {
    AttributeMatcher starts("kern", {PatternPosition{.keys = {{"phrase", {"start"}}}}});
    AttributeMatcher fermata("kern", {PatternPosition{.keys = {{"fermata", {"true"}}}}});
    for (const char* id : {"chor001", "chor005", "chor006", "chor008", "chor009", "chor029", "chor039", "chor103"}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(id));
        for (std::size_t voice = 1; voice <= 4; ++voice) {
            // One start for the first phrase and one for each fermata that has a note after it.
            CHECK_EQ(starts.findAll(chorale, voice).size(), fermata.findAll(chorale, voice).size());
        }
    }
}

TEST_CASE(matcher_phrase_end_is_every_note_with_a_fermata) {
    AttributeMatcher ends("kern", {PatternPosition{.keys = {{"phrase", {"end"}}}}});
    AttributeMatcher fermata("kern", {PatternPosition{.keys = {{"fermata", {"true"}}}}});
    for (const char* id : {"chor001", "chor005", "chor006", "chor008", "chor009", "chor029", "chor039", "chor103"}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(id));
        for (std::size_t voice = 1; voice <= 4; ++voice) {
            auto fermataMatches = fermata.findAll(chorale, voice);
            REQUIRE(!fermataMatches.empty());
            CHECK_EQ(ends.findAll(chorale, voice).size(), fermataMatches.size());
        }
    }
}

TEST_CASE(matcher_phrase_start_middle_and_end_cover_every_note_once) {
    AttributeMatcher starts("kern", {PatternPosition{.keys = {{"phrase", {"start"}}}}});
    AttributeMatcher ends("kern", {PatternPosition{.keys = {{"phrase", {"end"}}}}});
    AttributeMatcher middle("kern", {PatternPosition{.keys = {{"!phrase", {"start", "end"}}}}});
    AttributeMatcher all("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}});
    for (const char* id : {"chor001", "chor005", "chor006", "chor008", "chor009", "chor029", "chor039", "chor103"}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(id));
        for (std::size_t voice = 1; voice <= 4; ++voice) {
            // No note is a start and an end at once in these chorales.
            CHECK_EQ(starts.findAll(chorale, voice).size() + ends.findAll(chorale, voice).size() +
                          middle.findAll(chorale, voice).size(),
                      all.findAll(chorale, voice).size());
        }
    }
}

TEST_CASE(matcher_phrase_values_are_an_or_list_and_a_negation_covers_the_rest) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 1).size();
    };
    std::size_t total = count({{"kern", {"*"}}});
    std::size_t starts = count({{"phrase", {"start"}}});
    std::size_t ends = count({{"phrase", {"end"}}});
    CHECK_EQ(count({{"phrase", {"start", "end"}}}), starts + ends);
    CHECK_EQ(count({{"!phrase", {"start"}}}), total - starts);
    CHECK_EQ(count({{"!phrase", {"end"}}}), total - ends);
    CHECK_EQ(count({{"phrase", {"*"}}}), total);
}

TEST_CASE(matcher_phrase_combines_with_other_keys_of_the_same_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 1).size();
    };
    CHECK_EQ(count({{"phrase", {"end"}}, {"fermata", {"true"}}}), count({{"fermata", {"true"}}}));
    CHECK_EQ(count({{"phrase", {"end"}}, {"duration", {"2"}}}), count({{"fermata", {"true"}}, {"duration", {"2"}}}));
    CHECK_EQ(count({{"phrase", {"start"}}, {"fermata", {"false"}}}), count({{"phrase", {"start"}}}));
    CHECK_EQ(count({{"phrase", {"start"}}, {"fermata", {"true"}}}), std::size_t{0});
}

TEST_CASE(matcher_phrase_works_across_the_positions_of_a_pattern) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const std::vector<PatternPosition>& pattern) {
        return AttributeMatcher("kern", pattern).findAll(chorale, 1).size();
    };
    PatternPosition start{.keys = {{"phrase", {"start"}}}};
    PatternPosition end{.keys = {{"phrase", {"end"}}}};
    PatternPosition middle{.keys = {{"!phrase", {"start", "end"}}}};
    // The last fermata has no note after it that could start a phrase.
    CHECK_EQ(count({end, start}), count({end}) - 1);
    // The first note of a phrase is followed by a note in the middle of it.
    CHECK_EQ(count({start, middle}), count({start}));
    // A phrase can't end twice in a row.
    CHECK_EQ(count({end, end}), std::size_t{0});
}

TEST_CASE(matcher_phrase_a_rest_after_a_fermata_does_not_start_the_phrase_but_the_note_after_it_does) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    // Every voice of chor006 rests for a quarter after its second fermata, and the phrase starts with
    // the first sounding note after the rest, so the rest itself is in the middle.
    AttributeMatcher rests("kern", {PatternPosition{.keys = {{"kern", {"r"}}}}});
    AttributeMatcher restStarts("kern", {PatternPosition{.keys = {{"kern", {"r"}}, {"phrase", {"start"}}}}});
    AttributeMatcher restMiddles("kern", {PatternPosition{.keys = {{"kern", {"r"}}, {"!phrase", {"start", "end"}}}}});
    AttributeMatcher starts("kern", {PatternPosition{.keys = {{"phrase", {"start"}}}}});
    AttributeMatcher fermata("kern", {PatternPosition{.keys = {{"fermata", {"true"}}}}});
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        REQUIRE(!rests.findAll(chorale, voice).empty());
        CHECK_EQ(restStarts.findAll(chorale, voice).size(), std::size_t{0});
        CHECK_EQ(restMiddles.findAll(chorale, voice).size(), rests.findAll(chorale, voice).size());
        // The rest doesn't take a phrase away: there is still one start per fermata.
        CHECK_EQ(starts.findAll(chorale, voice).size(), fermata.findAll(chorale, voice).size());
    }
}

TEST_CASE(matcher_phrase_chorale_start_and_end_are_the_first_and_the_last_note_of_each_voice) {
    AttributeMatcher choraleStarts("kern", {PatternPosition{.keys = {{"phrase", {"choraleStart"}}}}});
    AttributeMatcher choraleEnds("kern", {PatternPosition{.keys = {{"phrase", {"choraleEnd"}}}}});
    AttributeMatcher all("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}});
    for (const char* id : {"chor001", "chor005", "chor006", "chor008", "chor009", "chor029", "chor039", "chor103"}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(id));
        for (std::size_t voice = 1; voice <= 4; ++voice) {
            auto notes = all.findAll(chorale, voice);
            auto starts = choraleStarts.findAll(chorale, voice);
            auto ends = choraleEnds.findAll(chorale, voice);
            REQUIRE(starts.size() == 1);
            REQUIRE(ends.size() == 1);
            CHECK_EQ(starts[0].startLineNumber, notes.front().startLineNumber);
            CHECK_EQ(ends[0].startLineNumber, notes.back().startLineNumber);
        }
    }
}

TEST_CASE(matcher_phrase_chorale_start_and_end_are_a_phrase_start_and_end_too) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 1).size();
    };
    CHECK_EQ(count({{"phrase", {"choraleStart"}}, {"fermata", {"false"}}}), std::size_t{1});
    CHECK_EQ(count({{"phrase", {"choraleEnd"}}, {"fermata", {"true"}}}), std::size_t{1});
    CHECK_EQ(count({{"phrase", {"start", "choraleStart"}}}), count({{"phrase", {"start"}}}));
    CHECK_EQ(count({{"phrase", {"end", "choraleEnd"}}}), count({{"phrase", {"end"}}}));
    CHECK_EQ(count({{"!phrase", {"choraleStart", "choraleEnd"}}}), count({{"kern", {"*"}}}) - 2);
}

TEST_CASE(matcher_phrase_chorale_end_is_the_last_position_of_a_pattern) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const std::vector<PatternPosition>& pattern) {
        return AttributeMatcher("kern", pattern).findAll(chorale, 1).size();
    };
    PatternPosition any{.keys = {{"kern", {"*"}}}};
    PatternPosition choraleStart{.keys = {{"phrase", {"choraleStart"}}}};
    PatternPosition choraleEnd{.keys = {{"phrase", {"choraleEnd"}}}};
    CHECK_EQ(count({any, choraleEnd}), std::size_t{1});
    CHECK_EQ(count({choraleEnd, any}), std::size_t{0});
    CHECK_EQ(count({choraleStart, any}), std::size_t{1});
    CHECK_EQ(count({any, choraleStart}), std::size_t{0});
}

// Split notes (durationAllowSplitNotes): a note written as repeated shorter notes is one logical
// note, which starts a phrase where its first part does and ends one where its last part does.
// The alto of chor001 opens with a quarter d that is repeated as a second quarter d.
TEST_CASE(matcher_phrase_split_run_starts_a_phrase_where_its_first_part_does) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    MatcherOptions split{.durationAllowSplitNotes = true};
    PatternPosition position{.keys = {{"kern", {"d"}}, {"duration", {"2"}}, {"phrase", {"start"}}}};

    auto plain = AttributeMatcher("kern", {position}).findAll(chorale, 3);
    auto withSplits = AttributeMatcher("kern", {position}, split).findAll(chorale, 3);
    // The two quarter d's that open the piece are a start together, which no half note d is.
    CHECK_EQ(withSplits.size(), plain.size() + 1);
}

TEST_CASE(matcher_phrase_split_run_does_not_start_a_phrase_with_its_second_part) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // Without the option the repeated quarter d's are two notes, and only the first is a start.
    auto quarters = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"d"}}, {"duration", {"4"}}}}}).findAll(chorale, 3);
    auto quarterStarts = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"d"}}, {"duration", {"4"}},
                                                                            {"phrase", {"start"}}}}}).findAll(chorale, 3);
    CHECK_EQ(quarterStarts.size(), std::size_t{1});
    CHECK(quarters.size() > quarterStarts.size());
}

TEST_CASE(matcher_phrase_split_run_end_is_the_fermata_of_its_last_part) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    MatcherOptions split{.durationAllowSplitNotes = true};
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto ends = AttributeMatcher("kern", {PatternPosition{.keys = {{"duration", {"2"}}, {"phrase", {"end"}}}}}, split)
                        .findAll(chorale, voice);
        auto fermatas = AttributeMatcher("kern", {PatternPosition{.keys = {{"duration", {"2"}}, {"fermata", {"true"}}}}}, split)
                            .findAll(chorale, voice);
        CHECK_EQ(ends.size(), fermatas.size());
    }
}

TEST_CASE(matcher_phrase_split_run_negation_judges_the_whole_run) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    MatcherOptions split{.durationAllowSplitNotes = true};
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}, split).findAll(chorale, 3).size();
    };
    // Every run is either one or the other.
    for (const char* role : {"start", "end"}) {
        CHECK_EQ(count({{"kern", {"d"}}, {"duration", {"2"}}, {"phrase", {role}}}) +
                      count({{"kern", {"d"}}, {"duration", {"2"}}, {"!phrase", {role}}}),
                  count({{"kern", {"d"}}, {"duration", {"2"}}}));
    }
}

// Merged notes (durationAllowMergedNotes): two quarter positions share one longer written note, the
// half note a before the fermata g in the soprano of chor009 (quarters 13 to 15).
TEST_CASE(matcher_phrase_merged_second_position_is_never_a_start) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    MatcherOptions merge{.durationAllowMergedNotes = true};
    AttributeMap first{{"kern", {"a"}}, {"duration", {"4"}}};
    auto count = [&](const AttributeMap& second) {
        return AttributeMatcher("kern", {{.keys = first}, {.keys = second}}, merge).findAll(chorale, 4).size();
    };
    REQUIRE(count(first) > 0);
    CHECK_EQ(count({{"kern", {"a"}}, {"duration", {"4"}}, {"phrase", {"start"}}}), std::size_t{0});
    CHECK_EQ(count({{"kern", {"a"}}, {"duration", {"4"}}, {"!phrase", {"start"}}}), count(first));
}

TEST_CASE(matcher_phrase_merged_second_position_ends_a_phrase_with_the_written_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor009"));
    MatcherOptions merge{.durationAllowMergedNotes = true};
    PatternPosition first{.keys = {{"kern", {"a"}}, {"duration", {"4"}}}};
    auto count = [&](const AttributeMap& second) {
        return AttributeMatcher("kern", {first, {.keys = second}}, merge).findAll(chorale, 4).size();
    };
    CHECK_EQ(count({{"kern", {"a"}}, {"duration", {"4"}}, {"phrase", {"end"}}}),
              count({{"kern", {"a"}}, {"duration", {"4"}}, {"fermata", {"true"}}}));
}

// Comparisons ({"operator": "gt", "value": ...}) against chor029.krn. They split the onsets of a voice into
// the ones beyond a threshold and the ones at or before it, so most of these check that the two halves add
// up to the whole instead of pinning down note numbers.

TEST_CASE(matcher_compares_duration_by_length) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 2).size();
    };
    PatternValue longerThanQuarter(ComparisonOperator::GreaterThan, "4");
    PatternValue quarterOrLonger(ComparisonOperator::GreaterThanOrEqual, "4");
    PatternValue quarterOrShorter(ComparisonOperator::LessThanOrEqual, "4");
    PatternValue shorterThanQuarter(ComparisonOperator::LessThan, "4");

    std::size_t all = count({{"kern", {"*"}}});
    std::size_t quarters = count({{"duration", {"4"}}});
    REQUIRE(quarters > 0);
    REQUIRE(count({{"duration", {longerThanQuarter}}}) > 0);
    CHECK_EQ(count({{"duration", {longerThanQuarter}}}) + count({{"duration", {quarterOrShorter}}}), all);
    CHECK_EQ(count({{"duration", {shorterThanQuarter}}}) + count({{"duration", {quarterOrLonger}}}), all);
    CHECK_EQ(count({{"duration", {quarterOrLonger}}}), count({{"duration", {longerThanQuarter}}}) + quarters);
}

TEST_CASE(matcher_compares_duration_by_the_sounding_length_of_tied_notes) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 2).size();
    };
    // "[4G" tied to "8GL]" sounds as a dotted quarter: longer than a quarter, but neither shorter nor
    // longer than a dotted one.
    std::size_t dotted = count({{"duration", {"4."}}});
    REQUIRE(dotted > 0);
    CHECK(count({{"duration", {{ComparisonOperator::GreaterThan, "4"}}}}) >= dotted);
    CHECK_EQ(count({{"!duration", {{ComparisonOperator::LessThan, "4."}, {ComparisonOperator::GreaterThan, "4."}}}}),
              dotted);
}

TEST_CASE(matcher_a_comparison_in_an_or_list_is_one_more_choice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 2).size();
    };
    CHECK_EQ(count({{"duration", {{ComparisonOperator::GreaterThan, "4"}, "4"}}}),
              count({{"duration", {{ComparisonOperator::GreaterThanOrEqual, "4"}}}}));
}

TEST_CASE(matcher_a_range_is_a_key_and_its_negation_in_one_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 2).size();
    };
    // From an eighth up to a quarter: at least an eighth, and not longer than a quarter.
    AttributeMap eighthToQuarter{{"duration", {{ComparisonOperator::GreaterThanOrEqual, "8"}}},
                                 {"!duration", {{ComparisonOperator::GreaterThan, "4"}}}};
    std::size_t eighths = count({{"duration", {"8"}}});
    std::size_t quarters = count({{"duration", {"4"}}});
    REQUIRE(eighths > 0);
    REQUIRE(quarters > 0);
    CHECK_EQ(count(eighthToQuarter), eighths + quarters);
}

TEST_CASE(matcher_duration_comparisons_leave_split_and_merged_notes_alone) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The options divide notes up by or add them up to a length, which a comparison does not name.
    MatcherOptions options{
        .durationAllowSplitNotes = true,
        .durationAllowMergedNotes = true,
    };
    PatternPosition longer{.keys = {{"duration", {{ComparisonOperator::GreaterThan, "4"}}}}};
    CHECK_EQ(AttributeMatcher("kern", {longer}, options).findAll(chorale, 2).size(),
              AttributeMatcher("kern", {longer}).findAll(chorale, 2).size());
}

TEST_CASE(matcher_compares_pitch_with_higher_and_lower_notes) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](std::size_t voice, const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, voice).size();
    };
    PatternValue higherThanG(ComparisonOperator::GreaterThan, "g");
    PatternValue gOrLower(ComparisonOperator::LessThanOrEqual, "g");
    // Rests have no pitch: they are neither higher nor lower than anything.
    for (std::size_t voice : {1u, 4u}) {
        CHECK_EQ(count(voice, {{"kern", {higherThanG}}}) + count(voice, {{"kern", {gOrLower}}}),
                  count(voice, {{"!kern", {"r"}}}));
    }
    // The bass stays below middle c, the soprano never goes down to it.
    PatternValue cOrHigher(ComparisonOperator::GreaterThanOrEqual, "c");
    PatternValue lowerThanC(ComparisonOperator::LessThan, "c");
    CHECK_EQ(count(1, {{"kern", {cOrHigher}}}), std::size_t{0});
    CHECK(count(1, {{"kern", {lowerThanC}}}) > 0);
    CHECK_EQ(count(4, {{"kern", {lowerThanC}}}), std::size_t{0});
}

TEST_CASE(matcher_pitch_comparison_counts_the_octave_and_equates_enharmonics) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const std::string& pitch, MatcherOptions options = {}) {
        PatternPosition position{.keys = {{"kern", {{ComparisonOperator::GreaterThan, pitch}}}}};
        return AttributeMatcher("kern", {position}, options).findAll(chorale, 4).size();
    };
    // "g" is the g above middle c, "G" the one an octave below it.
    CHECK(count("G") > count("g"));
    // c# and d- are the same key.
    CHECK_EQ(count("c#"), count("d-"));
    // kernIgnoreOctave has no effect on comparisons.
    MatcherOptions ignoreOctave{.kernIgnoreOctave = true};
    CHECK_EQ(count("g", ignoreOctave), count("g"));
}

TEST_CASE(matcher_negated_pitch_comparison_includes_rests) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    PatternValue higherThanG(ComparisonOperator::GreaterThan, "g");
    PatternValue gOrLower(ComparisonOperator::LessThanOrEqual, "g");
    // "not higher than g" is true of a rest as well as of every note at g or below.
    std::size_t rests = count({{"kern", {"r"}}});
    REQUIRE(rests > 0);
    CHECK_EQ(count({{"!kern", {higherThanG}}}), count({{"kern", {gOrLower}}}) + rests);
}

TEST_CASE(matcher_compares_melodic_interval_by_size) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("mint", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    PatternValue widerThanThird(ComparisonOperator::GreaterThan, "3");
    PatternValue thirdOrNarrower(ComparisonOperator::LessThanOrEqual, "3");
    // Everything but the voice's first note (which has no interval, only a bracketed pitch) falls on one
    // side or the other of a third.
    std::size_t withInterval = count({{"mint", {"*"}}}) - 1;
    REQUIRE(count({{"mint", {widerThanThird}}}) > 0);
    REQUIRE(count({{"mint", {thirdOrNarrower}}}) > 0);
    CHECK_EQ(count({{"mint", {widerThanThird}}}) + count({{"mint", {thirdOrNarrower}}}), withInterval);
}

TEST_CASE(matcher_a_sign_restricts_an_interval_comparison_to_that_direction) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("mint", {{.keys = keys}}).findAll(chorale, 1).size();
    };
    auto countOf = [&](ComparisonOperator comparisonOperator, const std::string& value) {
        return count({{"mint", {{comparisonOperator, value}}}});
    };
    const ComparisonOperator greaterThan = ComparisonOperator::GreaterThan;
    const ComparisonOperator lessThanOrEqual = ComparisonOperator::LessThanOrEqual;
    // Without a sign the size alone counts, with one the interval has to go that way as well.
    REQUIRE(countOf(greaterThan, "+3") > 0);
    REQUIRE(countOf(greaterThan, "-3") > 0);
    CHECK_EQ(countOf(greaterThan, "3"), countOf(greaterThan, "+3") + countOf(greaterThan, "-3"));
    // Every interval that goes somewhere is wider than the unison, and the unison goes nowhere.
    CHECK_EQ(countOf(greaterThan, "+1"), count({{"mint", {"+"}}}));
    CHECK_EQ(countOf(greaterThan, "-1"), count({{"mint", {"-"}}}));
    // Up, wider than a third or not.
    CHECK_EQ(countOf(greaterThan, "+3") + countOf(lessThanOrEqual, "+3"), count({{"mint", {"+"}}}));
}

TEST_CASE(matcher_a_signed_interval_comparison_with_a_quality_compares_in_semitones_in_that_direction) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("mint", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    auto countOf = [&](ComparisonOperator comparisonOperator, const std::string& value) {
        return count({{"mint", {{comparisonOperator, value}}}});
    };
    const ComparisonOperator greaterThan = ComparisonOperator::GreaterThan;
    // Wider than a minor sixth in either direction is the two directions together.
    CHECK_EQ(countOf(greaterThan, "m6"), countOf(greaterThan, "+m6") + countOf(greaterThan, "-m6"));
    // A descent wider than a minor sixth is a descent, and no ascent is one.
    CHECK(countOf(greaterThan, "-m6") <= count({{"mint", {"-"}}}));
    CHECK_EQ(countOf(ComparisonOperator::LessThanOrEqual, "-m6") + countOf(greaterThan, "-m6"), count({{"mint", {"-"}}}));
}

TEST_CASE(matcher_interval_comparison_without_a_quality_treats_all_intervals_of_a_number_alike) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("mint", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    CHECK_EQ(count({{"mint", {{ComparisonOperator::GreaterThanOrEqual, "3"}}}}),
              count({{"mint", {"3", {ComparisonOperator::GreaterThan, "3"}}}}));
    CHECK_EQ(count({{"mint", {{ComparisonOperator::LessThanOrEqual, "2"}}}}),
              count({{"mint", {"1", "2", "3"}}}) - count({{"mint", {"3"}}}));
}

TEST_CASE(matcher_compares_harmonic_interval_by_size) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys, MatcherOptions options = {}) {
        return AttributeMatcher("hint-14", {{.keys = keys}}, options).findAll(chorale, 1).size();
    };
    AttributeMap widerThanTenth{{"hint-14", {{ComparisonOperator::GreaterThan, "10"}}}};
    AttributeMap tenthOrNarrower{{"hint-14", {{ComparisonOperator::LessThanOrEqual, "10"}}}};
    REQUIRE(count(widerThanTenth) > 0);
    REQUIRE(count(tenthOrNarrower) > 0);
    CHECK_EQ(count(widerThanTenth) + count(tenthOrNarrower), count({{"hint-14", {"*"}}}));

    // hintReduceCompound folds a tenth into a third for an equal value, but a comparison asks about the
    // size as it is in the score.
    MatcherOptions reduce{.hintReduceCompound = true};
    CHECK_EQ(count(widerThanTenth, reduce), count(widerThanTenth));
}

TEST_CASE(matcher_compares_the_interval_to_a_given_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    // "hint-1" seen from the soprano is the same interval as hint-14.
    PatternValue widerThanTenth(ComparisonOperator::GreaterThan, "10");
    CHECK_EQ(count({{"hint-1", {widerThanTenth}}}), count({{"hint-14", {widerThanTenth}}}));
    CHECK(count({{"hint-*4", {{ComparisonOperator::GreaterThanOrEqual, "1"}}}}) > 0);
}

TEST_CASE(matcher_compares_intervals_with_a_quality_by_their_size_in_semitones) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("mint", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    auto countOf = [&](ComparisonOperator comparisonOperator, const std::string& value) {
        return count({{"mint", {{comparisonOperator, value}}}});
    };
    // Without a quality every interval of that number is equally wide: nothing is wider than a third
    // but the fourths and up. With one, the intervals are told apart: a major third is wider than a minor.
    std::size_t majorThirds = count({{"mint", {"M3"}}});
    REQUIRE(majorThirds > 0);
    CHECK_EQ(countOf(ComparisonOperator::GreaterThan, "m3"), countOf(ComparisonOperator::GreaterThan, "3") + majorThirds);
    CHECK_EQ(countOf(ComparisonOperator::GreaterThanOrEqual, "m3"),
              countOf(ComparisonOperator::GreaterThan, "m3") + count({{"mint", {"m3"}}}));
    // d5 and A4 are the same size, so neither is wider than the other.
    CHECK_EQ(countOf(ComparisonOperator::GreaterThan, "A4"), countOf(ComparisonOperator::GreaterThan, "d5"));
}

TEST_CASE(matcher_compares_the_harmonic_interval_with_a_quality_in_semitones) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto countOf = [&](ComparisonOperator comparisonOperator, const std::string& value) {
        PatternPosition position{.keys = {{"hint-14", {{comparisonOperator, value}}}}};
        return AttributeMatcher("hint-14", {position}).findAll(chorale, 1).size();
    };
    const ComparisonOperator greaterThan = ComparisonOperator::GreaterThan;
    std::size_t all = AttributeMatcher("hint-14", {PatternPosition{.keys = {{"hint-14", {"*"}}}}}).findAll(chorale, 1).size();
    CHECK_EQ(countOf(greaterThan, "M10") + countOf(ComparisonOperator::LessThanOrEqual, "M10"), all);
    // A minor tenth is narrower than a major one, but both are tenths.
    CHECK(countOf(greaterThan, "m10") >= countOf(greaterThan, "M10"));
    // Past a ninth is a tenth or more, whatever its quality; past a minor tenth leaves out the minor one.
    CHECK(countOf(greaterThan, "9") >= countOf(greaterThan, "m10"));
}

TEST_CASE(matcher_an_interval_wider_than_a_given_one_but_not_an_octave_takes_two_keys_in_one_position) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("mint", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    PatternValue widerThanMinorSixth(ComparisonOperator::GreaterThan, "m6");
    std::size_t octaves = count({{"mint", {"P8"}}});
    CHECK_EQ(count({{"mint", {widerThanMinorSixth}}, {"!mint", {"P8"}}}), count({{"mint", {widerThanMinorSixth}}}) - octaves);
}

TEST_CASE(matcher_refuses_an_order_comparison_it_cannot_judge) {
    // Built in code rather than read from JSON, so the matcher is the one to say no.
    auto build = [](const AttributeMap& keys) { return AttributeMatcher("kern", {{.keys = keys}}); };
    CHECK_NOTHROW(build({{"kern", {{ComparisonOperator::GreaterThan, "g"}}}}));
    CHECK_THROWS(build({{"deg", {{ComparisonOperator::GreaterThan, "1"}}}}));
    CHECK_THROWS(build({{"fb", {{ComparisonOperator::GreaterThan, "3"}}}}));
    CHECK_THROWS(build({{"kern", {{ComparisonOperator::GreaterThan, "4"}}}}));      // a rhythm is not a pitch
    CHECK_THROWS(build({{"mint", {{ComparisonOperator::GreaterThan, "P3"}}}}));     // no perfect third
    CHECK_THROWS(build({{"hint-14", {{ComparisonOperator::GreaterThan, "+3"}}}}));  // never signed
}

// Voice references ("@2", "@below", ...) against chor029.krn: a value held against what another voice sounds
// on the same line. Like the comparisons, most of these check that the halves add up to the whole.

TEST_CASE(matcher_orders_a_pitch_against_another_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys, std::size_t voice) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, voice).size();
    };
    PatternValue lowerThanTenor(ComparisonOperator::LessThan, "@2");
    PatternValue notLowerThanTenor(ComparisonOperator::GreaterThanOrEqual, "@2");

    // The alto against the tenor: lower or not lower, and a rest is neither, so negating adds the rests.
    std::size_t all = count({{"kern", {"*"}}}, 3);
    std::size_t lower = count({{"kern", {lowerThanTenor}}}, 3);
    std::size_t notLower = count({{"kern", {notLowerThanTenor}}}, 3);
    REQUIRE(notLower > 0);
    CHECK(lower + notLower <= all);
    CHECK_EQ(count({{"!kern", {lowerThanTenor}}}, 3) + lower, all);

    // The neighbours are the voices next to the one walked.
    CHECK_EQ(count({{"kern", {{ComparisonOperator::LessThan, "@below"}}}}, 3), lower);
    CHECK_EQ(count({{"kern", {{ComparisonOperator::LessThan, "@above"}}}}, 3),
              count({{"kern", {{ComparisonOperator::LessThan, "@4"}}}}, 3));
}

TEST_CASE(matcher_reference_to_a_voice_that_does_not_exist_holds_for_nothing) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys, std::size_t voice) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, voice).size();
    };
    // Nothing is below the bass, nor above the soprano, nor is a voice its own reference: not even "all" of
    // no voices holds.
    for (const char* reference : {"@below", "@anyBelow", "@allBelow", "@1"}) {
        CHECK_EQ(count({{"kern", {{ComparisonOperator::LessThan, reference}}}}, 1), std::size_t{0});
    }
    for (const char* reference : {"@above", "@anyAbove", "@allAbove", "@4"}) {
        CHECK_EQ(count({{"kern", {{ComparisonOperator::LessThan, reference}}}}, 4), std::size_t{0});
    }
    // ...so its negation holds everywhere.
    CHECK_EQ(count({{"!kern", {{ComparisonOperator::LessThan, "@allBelow"}}}}, 1), count({{"kern", {"*"}}}, 1));
}

TEST_CASE(matcher_reference_to_a_group_of_voices_is_any_or_all_of_them) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 4).size();
    };
    auto higherThan = [&](const char* reference) {
        return count({{"kern", {{ComparisonOperator::GreaterThan, reference}}}});
    };
    // The soprano against the three voices below it.
    std::size_t any = higherThan("@anyBelow");
    std::size_t all = higherThan("@allBelow");
    for (const char* single : {"@1", "@2", "@3"}) {
        CHECK(higherThan(single) <= any);
        CHECK(higherThan(single) >= all);
    }
    // A list of values is any of them, so listing the voices is the same as naming the group.
    CHECK_EQ(count({{"kern", {{ComparisonOperator::GreaterThan, "@1"}, {ComparisonOperator::GreaterThan, "@2"},
                              {ComparisonOperator::GreaterThan, "@3"}}}}),
              any);
    // Negated, they hold wherever they did not hold before, the rests included.
    CHECK_EQ(count({{"!kern", {{ComparisonOperator::GreaterThan, "@anyBelow"}}}}),
              count({{"kern", {"*"}}}) - any);
    CHECK_EQ(count({{"!kern", {{ComparisonOperator::GreaterThan, "@allBelow"}}}}),
              count({{"kern", {"*"}}}) - all);
}

TEST_CASE(matcher_plain_reference_is_the_same_pitch_as_another_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    MatcherOptions ignoreOctave{.kernIgnoreOctave = true};
    auto count = [&](const AttributeMap& keys, const MatcherOptions& options = MatcherOptions()) {
        return AttributeMatcher("kern", {{.keys = keys}}, options).findAll(chorale, 4).size();
    };
    // The soprano sings what the tenor sings: the same note in the register it is written in, or with the
    // octave ignored the same pitch class.
    std::size_t sameNote = count({{"kern", {"@2"}}});
    std::size_t samePitchClass = count({{"kern", {"@2"}}}, ignoreOctave);
    CHECK(sameNote <= samePitchClass);
    // With four voices to a chord, some other voice nearly always sings the soprano's pitch class too.
    std::size_t doubled = count({{"kern", {"@anyOther"}}}, ignoreOctave);
    REQUIRE(doubled > 0);
    CHECK(doubled >= samePitchClass);
    CHECK(sameNote <= count({{"kern", {{ComparisonOperator::GreaterThanOrEqual, "@2"}}}}));
    CHECK(sameNote <= count({{"kern", {{ComparisonOperator::LessThanOrEqual, "@2"}}}}));
}

TEST_CASE(matcher_compares_duration_with_another_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto count = [&](const AttributeMap& keys) {
        return AttributeMatcher("kern", {{.keys = keys}}).findAll(chorale, 3).size();
    };
    // A note of the alto is shorter, as long as or longer than the note the tenor sounds with it.
    std::size_t same = count({{"duration", {"@2"}}});
    std::size_t shorter = count({{"duration", {{ComparisonOperator::LessThan, "@2"}}}});
    std::size_t longer = count({{"duration", {{ComparisonOperator::GreaterThan, "@2"}}}});
    REQUIRE(same > 0);
    CHECK_EQ(same + shorter + longer, count({{"kern", {"*"}}}));
    CHECK_EQ(count({{"duration", {{ComparisonOperator::LessThanOrEqual, "@2"}}}}), same + shorter);
}

TEST_CASE(matcher_refuses_a_voice_reference_it_cannot_judge) {
    auto build = [](const AttributeMap& keys, MatcherOptions options = MatcherOptions()) {
        return AttributeMatcher("kern", {{.keys = keys}}, options);
    };
    CHECK_NOTHROW(build({{"kern", {"@2"}}}));
    CHECK_NOTHROW(build({{"!kern", {{ComparisonOperator::GreaterThan, "@anyBelow"}}}}));
    CHECK_NOTHROW(build({{"duration", {"@below"}}}));
    CHECK_THROWS(build({{"deg", {"@2"}}}));            // only kern and duration
    CHECK_THROWS(build({{"mint", {"@2"}}}));
    CHECK_THROWS(build({{"kern", {"@5"}}}));           // no such voice
    CHECK_THROWS(build({{"kern", {"@sideways"}}}));    // no such reference

    MatcherOptions splitNotes{.durationAllowSplitNotes = true};
    CHECK_NOTHROW(build({{"duration", {"@2"}}}, splitNotes));
    CHECK_THROWS(build({{"!duration", {"@2"}}}, splitNotes));
}

// The semitone size of an interval comes from a small table of our own (intervalSizeInSemitones), as humlib
// only goes the other way, from a base-40 interval to its name. Every interval humlib can name has to be
// the size that table says, or a threshold would be ordered differently from the tokens the spines carry.
TEST_CASE(matcher_interval_sizes_agree_with_humlibs_base40_interval_names) {
    using choralesearch::intervalSizeInSemitones;
    const int c4 = hum::Convert::kernToBase40("c");
    int named = 0;
    for (int base40Interval = 0; base40Interval < 40 * 3; ++base40Interval) {
        std::string name = hum::Convert::base40ToIntervalAbbr(base40Interval);
        if (name.find('X') != std::string::npos) continue; // a slot that names no interval
        // The last two slots of an octave, C-- and C-, are the octave less two or one semitones, which
        // humlib names as if they were the unison ("dd1", "d1") and not "dd8"/"d8".
        if (base40Interval % 40 >= 38) continue;
        std::size_t digits = name.find_first_of("0123456789");
        REQUIRE(digits != std::string::npos);
        std::string quality = name.substr(0, digits);
        for (char& c : quality) {
            if (c == 'p') c = 'P';
            else if (c == 'a') c = 'A';
        }
        int number = std::stoi(name.substr(digits));
        int expected = hum::Convert::base40ToMidiNoteNumber(c4 + base40Interval) - hum::Convert::base40ToMidiNoteNumber(c4);
        auto size = intervalSizeInSemitones(quality, number);
        REQUIRE(size.has_value());
        CHECK_EQ(*size, expected);
        ++named;
    }
    CHECK(named > 60);
}


// The lyrics keys and the word and syl driving features, against the fixtures with lyrics: chor001 (two
// verses, the second only under the repeat), chor029 (two verses) and chor005 (four). The soprano is voice 4.
namespace {

// The start of each match, in quarter notes from the start of the piece: "5+1/2" for the second eighth of beat 2.
std::vector<std::string> startPositionsOf(const std::vector<choralesearch::AttributeMatch>& matches) {
    std::vector<std::string> positions;
    for (const auto& m : matches) positions.push_back(choralesearch::humNumToString(m.startPosition));
    return positions;
}

std::vector<std::size_t> versesOf(const choralesearch::AttributeMatch& match) {
    return match.verses.list();
}

} // namespace

TEST_CASE(lyrics_a_search_driven_by_word_walks_the_words_of_every_verse_each_span_once) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    AttributeMatcher matcher("word", {PatternPosition{.keys = {{"word", {"*"}}}}});
    // 28 words in verse 1 and 6 in verse 2, three of them on the same notes in both: "Aus" and "in", "meines"
    // and "dieser", "dir" and "mein".
    const auto onsets = matcher.buildOnsets(chorale, 4);
    REQUIRE(onsets.size() == 31u);
    CHECK_EQ(onsets[0].token->getDurationFromStart(), hum::HumNum(0));
    CHECK_EQ(onsets[0].verses.list(), (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(onsets[1].token->getDurationFromStart(), hum::HumNum(1));
    CHECK_EQ(onsets[1].lastToken->getDurationFromStart(), hum::HumNum(3));
    CHECK_EQ(onsets[1].duration, hum::HumNum(3));
    CHECK_EQ(onsets[1].verses.list(), (std::vector<std::size_t>{1, 2}));
    // "Herzens" and "Morgenstunde" start on the same note and end on different ones: two onsets, in the order
    // of the verses.
    CHECK_EQ(onsets[2].token->getDurationFromStart(), hum::HumNum(4));
    CHECK_EQ(onsets[2].lastToken->getDurationFromStart(), hum::HumNum(6));
    CHECK_EQ(onsets[2].verses.list(), (std::vector<std::size_t>{1}));
    CHECK_EQ(onsets[3].token->getDurationFromStart(), hum::HumNum(4));
    CHECK_EQ(onsets[3].lastToken->getDurationFromStart(), hum::HumNum(10));
    CHECK_EQ(onsets[3].duration, hum::HumNum(8));
    CHECK_EQ(onsets[3].verses.list(), (std::vector<std::size_t>{2}));
    CHECK_EQ(onsets[30].token->getDurationFromStart(), hum::HumNum(61));
    CHECK_EQ(onsets[30].verses.list(), (std::vector<std::size_t>{1}));
    CHECK(onsets[30].lastToken == onsets[30].token);
    // Every word is a match, once, in the order of the score; the lyrics belong to the soprano.
    const auto all = matcher.findAll(chorale, 4);
    REQUIRE(all.size() == 31u);
    CHECK_EQ(all[0].startPosition, hum::HumNum(0));
    CHECK_EQ(all[0].endPosition, hum::HumNum(0));
    CHECK_EQ(versesOf(all[0]), (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(all[2].endPosition, hum::HumNum(6));
    CHECK_EQ(versesOf(all[2]), (std::vector<std::size_t>{1}));
    CHECK_EQ(all[3].endPosition, hum::HumNum(10));
    CHECK_EQ(versesOf(all[3]), (std::vector<std::size_t>{2}));
    CHECK_EQ(all[3].positionOnsets[0].duration, hum::HumNum(8));
    for (std::size_t i = 1; i < all.size(); ++i) {
        CHECK(all[i - 1].startPosition <= all[i].startPosition);
        CHECK(all[i - 1].startPosition != all[i].startPosition || all[i - 1].endPosition != all[i].endPosition);
    }
    CHECK(matcher.findAll(chorale, 1).empty());
    CHECK(matcher.findAll(chorale, 3).empty());
    // A chorale without lyrics has no words.
    HumdrumChorale withoutLyrics(FIXTURE_CHORALE("chor006"));
    CHECK(matcher.buildOnsets(withoutLyrics, 4).empty());
    CHECK(matcher.findAll(withoutLyrics, 4).empty());
}

TEST_CASE(lyrics_a_search_driven_by_syl_walks_the_syllables_of_every_verse) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    AttributeMatcher matcher("syl", {PatternPosition{.keys = {{"syl", {"*"}}}}});
    // 45 syllables in verse 1, 15 in verse 2, each of the latter on a note verse 1 has a syllable of its own on.
    const auto all = matcher.findAll(chorale, 4);
    REQUIRE(all.size() == 45u);
    std::size_t inBoth = 0;
    for (const auto& m : all) {
        if (m.verses.list().size() == 2) ++inBoth;
    }
    CHECK_EQ(inBoth, std::size_t{15});
    CHECK_EQ(versesOf(all[0]), (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(versesOf(all[4]), (std::vector<std::size_t>{1, 2})); // "mei-" and "-tus," on the g of bar 2
    CHECK_EQ(versesOf(all[15]), (std::vector<std::size_t>{1}));   // "Sei-", under the repeat verse 2 has no text for
    // "-eln" sounds on two notes.
    auto eln = AttributeMatcher("syl", {PatternPosition{.keys = {{"syl", {"eln"}}}}}).findAll(chorale, 4);
    REQUIRE(eln.size() == 1u);
    CHECK_EQ(eln[0].startPosition, hum::HumNum(35));
    CHECK_EQ(eln[0].endPosition, hum::HumNum(71, 2));
    CHECK_EQ(eln[0].positionOnsets[0].duration, hum::HumNum(1));
    CHECK_EQ(versesOf(eln[0]), (std::vector<std::size_t>{1}));
    // The syllables of a word, by their position in it: "Jam-mer-thal." in verse 2, "Herr-lich-keit" and
    // "E-wig-keit," in verse 1; "ju-bi-lier-en" has a syllable more.
    auto spelled = AttributeMatcher("syl", {PatternPosition{.keys = {{"sylpos", {"initial"}}}}, PatternPosition{.keys = {{"sylpos", {"medial"}}}},
                                            PatternPosition{.keys = {{"sylpos", {"terminal"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(spelled), (std::vector<std::string>{"12", "20", "28"}));
    CHECK_EQ(versesOf(spelled[0]), (std::vector<std::size_t>{2}));
    CHECK_EQ(spelled[0].endPosition, hum::HumNum(14));
    CHECK_EQ(versesOf(spelled[1]), (std::vector<std::size_t>{1}));
}

TEST_CASE(lyrics_a_phrase_of_words_is_found_in_one_verse) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // The pattern values are normalized like the lyrics: "Aus" finds "aus".
    auto verse1 = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"Aus"}}}},
                                            PatternPosition{.keys = {{"word", {"meines"}}}}}).findAll(chorale, 4);
    REQUIRE(verse1.size() == 1u);
    CHECK_EQ(verse1[0].startPosition, hum::HumNum(0));
    CHECK_EQ(verse1[0].endPosition, hum::HumNum(3));
    CHECK_EQ(verse1[0].startPosition, hum::HumNum(0));
    CHECK_EQ(verse1[0].endPosition, hum::HumNum(3));
    CHECK_EQ(versesOf(verse1[0]), (std::vector<std::size_t>{1}));
    auto verse2 = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"in"}}}},
                                            PatternPosition{.keys = {{"word", {"dieser"}}}}}).findAll(chorale, 4);
    REQUIRE(verse2.size() == 1u);
    CHECK_EQ(verse2[0].startPosition, hum::HumNum(0));
    CHECK_EQ(versesOf(verse2[0]), (std::vector<std::size_t>{2}));
    // Both words occur, but never in the same verse.
    CHECK(AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"Aus"}}}},
                                    PatternPosition{.keys = {{"word", {"dieser"}}}}}).findAll(chorale, 4).empty());
    // Two words on the same notes in both verses are one match with both.
    auto any = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"*"}}}}, PatternPosition{.keys = {{"word", {"*"}}}}}).findAll(chorale, 4);
    REQUIRE(any.size() >= 2u);
    CHECK_EQ(any[0].startPosition, hum::HumNum(0));
    CHECK_EQ(any[0].endPosition, hum::HumNum(3));
    CHECK_EQ(versesOf(any[0]), (std::vector<std::size_t>{1, 2}));
    // The next word of a verse, where the other verse has a word starting in between.
    auto darzu = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"Morgenstunde"}}}},
                                           PatternPosition{.keys = {{"word", {"darzu"}}}}}).findAll(chorale, 4);
    REQUIRE(darzu.size() == 1u);
    CHECK_EQ(darzu[0].startPosition, hum::HumNum(4));
    CHECK_EQ(darzu[0].endPosition, hum::HumNum(13));
    CHECK_EQ(versesOf(darzu[0]), (std::vector<std::size_t>{2}));
    auto sag = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"Grunde"}}}},
                                         PatternPosition{.keys = {{"word", {"sag'"}}}}}).findAll(chorale, 4);
    REQUIRE(sag.size() == 1u);
    CHECK_EQ(sag[0].startPosition, hum::HumNum(7));
    CHECK_EQ(sag[0].endPosition, hum::HumNum(12));
    CHECK_EQ(versesOf(sag[0]), (std::vector<std::size_t>{1}));
    // "dich" on the same note in both verses of chor029.
    HumdrumChorale dich(FIXTURE_CHORALE("chor029"));
    auto found = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"dich"}}}}}).findAll(dich, 4);
    REQUIRE(found.size() == 1u);
    CHECK_EQ(found[0].startPosition, hum::HumNum(1));
    CHECK_EQ(versesOf(found[0]), (std::vector<std::size_t>{1, 2}));
}

TEST_CASE(lyrics_keys_are_read_at_the_notes_of_any_voice_from_the_syllable_sounding_there) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    auto soprano = AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"grunde"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(soprano), (std::vector<std::string>{"7", "8+1/2", "9", "10"}));
    for (const auto& m : soprano) CHECK_EQ(versesOf(m), (std::vector<std::size_t>{1}));
    // The bass moves under "Grun-" and attacks its own notes under the word.
    auto bass = AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"grunde"}}}}}).findAll(chorale, 1);
    CHECK_EQ(startPositionsOf(bass), (std::vector<std::string>{"7", "8", "8+1/2", "9", "10"}));
    auto medial = AttributeMatcher("deg", {PatternPosition{.keys = {{"sylpos", {"medial"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(medial), (std::vector<std::string>{"6", "7", "8+1/2", "9", "17", "57", "58"}));
    CHECK_EQ(versesOf(medial[0]), (std::vector<std::size_t>{2})); // "-gen-" of "Morgenstunde"
    CHECK_EQ(versesOf(medial[4]), (std::vector<std::size_t>{2})); // "-be-" of "Lebelang,"
    CHECK_EQ(versesOf(medial[5]), (std::vector<std::size_t>{1})); // "-ge-" of "eingebornen"
    // The MEI wordpos letters name the same.
    auto letters = AttributeMatcher("deg", {PatternPosition{.keys = {{"sylpos", {"m"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(letters), startPositionsOf(medial));
    auto single = AttributeMatcher("syl", {PatternPosition{.keys = {{"sylpos", {"s"}}}}}).findAll(chorale, 4);
    CHECK_EQ(single.size(), AttributeMatcher("syl", {PatternPosition{.keys = {{"sylpos", {"single"}}}}}).findAll(chorale, 4).size());
}

TEST_CASE(lyrics_a_match_needs_one_verse_in_which_every_lyrics_key_holds) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // "-zens" and "Grun-" follow each other in verse 1, "-gen-" and "-stun-" in verse 2, on the same notes.
    auto zensGrun = AttributeMatcher("kern", {PatternPosition{.keys = {{"syl", {"zens"}}}},
                                              PatternPosition{.keys = {{"syl", {"grun"}}}}}).findAll(chorale, 4);
    REQUIRE(zensGrun.size() == 1u);
    CHECK_EQ(zensGrun[0].startPosition, hum::HumNum(6));
    CHECK_EQ(versesOf(zensGrun[0]), (std::vector<std::size_t>{1}));
    auto genStun = AttributeMatcher("kern", {PatternPosition{.keys = {{"syl", {"gen"}}}},
                                             PatternPosition{.keys = {{"syl", {"stun"}}}}}).findAll(chorale, 4);
    REQUIRE(genStun.size() == 1u);
    CHECK_EQ(versesOf(genStun[0]), (std::vector<std::size_t>{2}));
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"syl", {"zens"}}}},
                                    PatternPosition{.keys = {{"syl", {"stun"}}}}}).findAll(chorale, 4).empty());
    // Within one position too: a syllable and none at the same note is no verse.
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"*"}}, {"!word", {"*"}}}}}).findAll(chorale, 4).empty());
    // The last note of the repeat with text, the first after it without: only verse 2, which ends there.
    auto end = AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"*"}}}},
                                         PatternPosition{.keys = {{"!word", {"*"}}}}}).findAll(chorale, 4);
    REQUIRE(end.size() == 1u);
    CHECK_EQ(end[0].startPosition, hum::HumNum(19));
    CHECK_EQ(end[0].endPosition, hum::HumNum(21));
    CHECK_EQ(versesOf(end[0]), (std::vector<std::size_t>{2}));
}

TEST_CASE(lyrics_a_wildcard_asks_for_a_syllable_and_a_negated_key_holds_where_none_sounds) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // The 30 soprano notes after the repeat have no text in verse 2.
    auto unsung = AttributeMatcher("kern", {PatternPosition{.keys = {{"!word", {"*"}}}}}).findAll(chorale, 4);
    REQUIRE(unsung.size() == 30u);
    CHECK_EQ(unsung[0].startPosition, hum::HumNum(21));
    CHECK_EQ(unsung[29].startPosition, hum::HumNum(61));
    for (const auto& m : unsung) CHECK_EQ(versesOf(m), (std::vector<std::size_t>{2}));
    // "!word": "gott" holds in verse 2 under "Gott" too, where nothing sounds: every one of the 46 soprano notes.
    auto notGott = AttributeMatcher("kern", {PatternPosition{.keys = {{"!word", {"gott"}}}}}).findAll(chorale, 4);
    REQUIRE(notGott.size() == 46u);
    CHECK_EQ(versesOf(notGott[0]), (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(notGott[16].startPosition, hum::HumNum(21));
    CHECK_EQ(versesOf(notGott[16]), (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(notGott[17].startPosition, hum::HumNum(22));
    CHECK_EQ(versesOf(notGott[17]), (std::vector<std::size_t>{2}));
    CHECK_EQ(versesOf(notGott[18]), (std::vector<std::size_t>{2}));
    auto gott = AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"gott"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(gott), (std::vector<std::string>{"22", "23"}));
    // A chorale without lyrics has no verse, so no lyrics key holds in it, the negated ones included.
    HumdrumChorale withoutLyrics(FIXTURE_CHORALE("chor006"));
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"*"}}}}}).findAll(withoutLyrics, 4).empty());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"!word", {"*"}}}}}).findAll(withoutLyrics, 4).empty());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"!word", {"gott"}}}}}).findAll(withoutLyrics, 4).empty());
    CHECK(!AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}}).findAll(withoutLyrics, 4).empty());
}

TEST_CASE(lyrics_a_star_in_a_value_stands_for_any_characters) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    auto her = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"Her*"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(her), (std::vector<std::string>{"4", "49"})); // Herzens, Herren
    CHECK_EQ(her[0].endPosition, hum::HumNum(6));
    CHECK_EQ(versesOf(her[0]), (std::vector<std::size_t>{1}));
    auto stunde = AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"*stunde"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(stunde), (std::vector<std::string>{"4", "5+1/2", "6", "7", "8+1/2", "9", "10"}));
    CHECK_EQ(versesOf(stunde[0]), (std::vector<std::size_t>{2}));
    auto zens = AttributeMatcher("syl", {PatternPosition{.keys = {{"syl", {"*zens"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(zens), (std::vector<std::string>{"6"}));
    auto lob = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"*ob*"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(lob), (std::vector<std::string>{"16", "33"}));
    // Without a star the whole word has to be the value.
    CHECK(AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"Her"}}}}}).findAll(chorale, 4).empty());
    CHECK_EQ(AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"*"}}}}}).findAll(chorale, 4).size(), std::size_t{31});
}

TEST_CASE(lyrics_a_fermata_and_the_end_of_a_phrase_are_on_the_last_note_of_a_word) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    auto fermatas = AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"*"}}, {"fermata", {"true"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(fermatas), (std::vector<std::string>{"4", "7", "16", "19", "28", "37", "49", "61"}));
    CHECK_EQ(fermatas[0].endPosition, hum::HumNum(10)); // Morgenstunde
    CHECK_EQ(versesOf(fermatas[0]), (std::vector<std::size_t>{2}));
    CHECK_EQ(fermatas[1].endPosition, hum::HumNum(10)); // Grunde
    CHECK_EQ(versesOf(fermatas[1]), (std::vector<std::size_t>{1}));
    auto ends = AttributeMatcher("word", {PatternPosition{.keys = {{"phrase", {"end"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(ends), (std::vector<std::string>{"4", "7", "16", "19", "28", "37", "49", "61"}));
    // "sag'" and "darzu" both start the phrase after the first fermata.
    auto starts = AttributeMatcher("word", {PatternPosition{.keys = {{"phrase", {"start"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(starts), (std::vector<std::string>{"0", "12", "12", "21", "30", "42", "54"}));
    CHECK_EQ(versesOf(starts[1]), (std::vector<std::size_t>{1}));
    CHECK_EQ(versesOf(starts[2]), (std::vector<std::size_t>{2}));
    // The other keys are read at the first note of the word: its duration is that of the whole word.
    auto longWords = AttributeMatcher("word", {PatternPosition{.keys = {{"duration", {PatternValue(ComparisonOperator::GreaterThan, "1")}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(longWords), (std::vector<std::string>{"4", "7", "16", "37", "49", "55"}));
    // A word on a b with a word after it in the same verse: "Lebelang," ends verse 2, "sag'" and "darzu" both
    // start on the b after the first fermata.
    auto onB = AttributeMatcher("word", {PatternPosition{.keys = {{"kern", {"b"}}}}, PatternPosition{.keys = {{"word", {"*"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(onB), (std::vector<std::string>{"4", "4", "12", "12", "16", "21", "22", "31", "37", "42", "46", "54"}));
    CHECK_EQ(versesOf(onB[2]), (std::vector<std::size_t>{1}));
    CHECK_EQ(versesOf(onB[3]), (std::vector<std::size_t>{2}));
}

TEST_CASE(lyrics_the_melisma_of_the_soprano_note_by_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    // "Grun-" and "-stun-" over the same three notes, "Her-" over three after the repeat.
    auto medial = AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"medial"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(medial), (std::vector<std::string>{"8+1/2", "50+1/2"}));
    CHECK_EQ(versesOf(medial[0]), (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(versesOf(medial[1]), (std::vector<std::size_t>{1}));
    auto terminal = AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"terminal"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(terminal), (std::vector<std::string>{"5+1/2", "9", "23", "26+1/2", "51"}));
    CHECK_EQ(versesOf(terminal[2]), (std::vector<std::size_t>{1}));
    // The letters, and the melismas of exactly two notes.
    auto two = AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"i"}}}},
                                         PatternPosition{.keys = {{"melisma", {"t"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(two), (std::vector<std::string>{"4", "22", "25"}));
    CHECK_EQ(versesOf(two[0]), (std::vector<std::size_t>{1, 2}));
    auto three = AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"initial"}}}}, PatternPosition{.keys = {{"melisma", {"m"}}}},
                                           PatternPosition{.keys = {{"melisma", {"terminal"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(three), (std::vector<std::string>{"7", "49"}));
    // true is any note of a melisma, false a syllable with a note of its own.
    auto any = AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"true"}}}}}).findAll(chorale, 4);
    CHECK_EQ(startPositionsOf(any), (std::vector<std::string>{"4", "5+1/2", "7", "8+1/2", "9", "22", "23", "25", "26+1/2", "49", "50+1/2", "51"}));
    auto none = AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"false"}}}}}).findAll(chorale, 4);
    CHECK_EQ(none.size(), std::size_t{34});
    CHECK_EQ(startPositionsOf(none)[0], std::string("0"));
    // Negated, it holds in verse 2 after the repeat too, where nothing is sung; never both in one verse.
    auto notAny = AttributeMatcher("kern", {PatternPosition{.keys = {{"!melisma", {"true"}}}}}).findAll(chorale, 4);
    CHECK_EQ(notAny.size(), std::size_t{41});
    CHECK_EQ(versesOf(notAny[0]), (std::vector<std::size_t>{1, 2}));
    CHECK_EQ(notAny[12].startPosition, hum::HumNum(22));
    CHECK_EQ(versesOf(notAny[12]), (std::vector<std::size_t>{2}));
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"true"}}, {"!melisma", {"true"}}}}}).findAll(chorale, 4).empty());
    // The bass under the held first note of "Her-" and of "Grun-".
    auto bass = AttributeMatcher("kern", {PatternPosition{.keys = {{"melisma", {"initial"}}}}}).findAll(chorale, 1);
    const auto bassPositions = startPositionsOf(bass);
    for (const char* position : {"4", "5", "7", "8"}) CHECK(std::find(bassPositions.begin(), bassPositions.end(), position) != bassPositions.end());
    CHECK(std::find(bassPositions.begin(), bassPositions.end(), "6") == bassPositions.end());
}

// chor008: the soprano opens on two quarters cc, and at quarter 24 holds cc over F major while the bass steps to A.
TEST_CASE(matcher_duration_split_checks_how_a_note_is_struck_on_its_first_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    MatcherOptions split{.durationAllowSplitNotes = true};
    // The second quarter is on a weak beat.
    auto strong = AttributeMatcher("kern", {PatternPosition{.keys = {{"metweight", {"s"}}, {"duration", {"2"}}}}}, split).findAll(chorale, 4);
    REQUIRE(!strong.empty());
    CHECK_EQ(startPositionsOf(strong).front(), std::string("0"));
}

TEST_CASE(matcher_duration_split_checks_the_harmony_on_every_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    MatcherOptions split{.durationAllowSplitNotes = true};
    auto startsAt24 = [&](const AttributeMap& keys) {
        auto found = startPositionsOf(AttributeMatcher("kern", {{.keys = keys}}, split).findAll(chorale, 4));
        return std::find(found.begin(), found.end(), "24") != found.end();
    };
    CHECK(startsAt24({{"fb", {"P5 M3"}}, {"duration", {"4"}}}));
    CHECK(!startsAt24({{"fb", {"P5 M3"}}, {"duration", {"2"}}}));
    // Another voice sounds beside the whole note, whatever its key.
    CHECK(startsAt24({{"@1:kern", {"F"}}, {"duration", {"4"}}}));
    CHECK(!startsAt24({{"@1:kern", {"F"}}, {"duration", {"2"}}}));
}

TEST_CASE(lyrics_of_a_split_note_are_read_at_its_first_onset) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    // The soprano opens on "Freu-et" as two quarters cc: one half note, struck on an initial syllable.
    MatcherOptions split{.durationAllowSplitNotes = true};
    auto found = AttributeMatcher("kern", {PatternPosition{.keys = {{"duration", {"2"}}, {"sylpos", {"initial"}}}}}, split)
                     .findAll(chorale, 4);
    REQUIRE(!found.empty());
    CHECK_EQ(found[0].startPosition, hum::HumNum(0));
    CHECK_EQ(found[0].endPosition, hum::HumNum(1));
}

TEST_CASE(lyrics_a_word_cannot_be_divided_up_or_compared) {
    MatcherOptions split{.durationAllowSplitNotes = true};
    CHECK_THROWS(AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"*"}}}}}, split));
    MatcherOptions merged{.durationAllowMergedNotes = true};
    CHECK_THROWS(AttributeMatcher("syl", {PatternPosition{.keys = {{"syl", {"*"}}}}}, merged));
    MatcherOptions skip{.metweightSkipUnclassified = true};
    CHECK_THROWS(AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"*"}}}}}, skip));
    CHECK_NOTHROW(AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"*"}}}}}, skip));
    CHECK_THROWS(AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {PatternValue(ComparisonOperator::GreaterThan, "a")}}}}}));
}

TEST_CASE(lyrics_a_reference_reads_the_lyrics_of_its_position_in_the_verse_being_matched) {
    // chor005 has four verses, chor008 one with words repeated.
    for (const char* id : {"chor005", "chor008"}) {
        HumdrumChorale chorale(FIXTURE_CHORALE(id));
        auto wordAt = [&](std::size_t verse, std::size_t line) -> std::string {
            const auto* syllable = chorale.lyrics().verse(verse)->syllableAtLine(static_cast<int>(line));
            return syllable ? syllable->word->normalizedText : "";
        };
        // The verses in which both positions have a word, and the same one.
        auto versesWithTheSameWord = [&](const choralesearch::AttributeMatch& m) {
            std::vector<std::size_t> verses;
            for (std::size_t verse = 1; verse <= chorale.verseCount(); ++verse) {
                const std::string first = wordAt(verse, m.positionOnsets[0].line);
                if (!first.empty() && first == wordAt(verse, m.positionOnsets[1].line)) verses.push_back(verse);
            }
            return verses;
        };
        for (const char* feature : {"word", "kern"}) {
            std::size_t expected = 0;
            for (const auto& m : AttributeMatcher(feature, {PatternPosition{.keys = {{"word", {"*"}}}},
                                                            PatternPosition{.keys = {{"word", {"*"}}}}}).findAll(chorale, 4)) {
                // Driven by word a match is one verse walking its own words; by kern, any verse with both notes.
                std::vector<std::size_t> same = versesWithTheSameWord(m);
                std::vector<std::size_t> matched = versesOf(m);
                if (std::any_of(same.begin(), same.end(), [&](std::size_t v) { return std::find(matched.begin(), matched.end(), v) != matched.end(); })) ++expected;
            }
            const auto found = AttributeMatcher(feature, {PatternPosition{.keys = {{"word", {"*"}}}},
                                                          PatternPosition{.keys = {{"word", {"#1"}}}}}).findAll(chorale, 4);
            CHECK_EQ(found.size(), expected);
            // Every verse of a match has the same word at both positions: no verse lends its word to another.
            for (const auto& m : found) {
                const std::vector<std::size_t> same = versesWithTheSameWord(m);
                for (std::size_t verse : versesOf(m)) CHECK(std::find(same.begin(), same.end(), verse) != same.end());
            }
        }
    }
    // The word under the notes of a melisma is the word of the note before: chor008 has melismas.
    HumdrumChorale chorale(FIXTURE_CHORALE("chor008"));
    CHECK(!AttributeMatcher("kern", {PatternPosition{.keys = {{"word", {"*"}}}},
                                     PatternPosition{.keys = {{"word", {"#1"}}}}}).findAll(chorale, 4).empty());
    CHECK(!AttributeMatcher("word", {PatternPosition{.keys = {{"word", {"*"}}}},
                                     PatternPosition{.keys = {{"word", {"#1"}}}}}).findAll(chorale, 4).empty());
}

TEST_CASE(lyrics_a_reference_reads_the_syllable_its_place_in_the_word_and_the_melisma) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor005"));
    for (const char* key : {"syl", "sylpos", "melisma"}) {
        auto count = [&](const AttributeMap& second) {
            return AttributeMatcher("kern", {PatternPosition{.keys = {{key, {"*"}}}}, {.keys = second}}).findAll(chorale, 4).size();
        };
        // Two notes in a row with the same value in some verse, with another in some verse, or both.
        std::size_t same = count({{key, {"#1"}}});
        std::size_t other = count({{std::string("!") + key, {"#1"}}});
        std::size_t all = count({{key, {"*"}}});
        CHECK(same > 0);
        CHECK(same <= all);
        CHECK(same + other >= all);
    }
    // Negated, a reference holds in a verse that has no syllable at its position: nothing is read there.
    HumdrumChorale oneVerse(FIXTURE_CHORALE("chor008"));
    auto afterRest = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"r"}}}},
                                               PatternPosition{.keys = {{"!word", {"#1"}}}}}).findAll(oneVerse, 4);
    auto afterRestPlain = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"r"}}}},
                                                    PatternPosition{.keys = {{"word", {"*"}}}}}).findAll(oneVerse, 4);
    CHECK_EQ(afterRest.size(), afterRestPlain.size());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"r"}}}},
                                    PatternPosition{.keys = {{"word", {"#1"}}}}}).findAll(oneVerse, 4).empty());
}

// Repeats. The scores are one voice, mostly of quarter notes, so a position is the index of a note.

using choralesearch::PatternRepeat;

TEST_CASE(repeat_any_times_is_a_gap_that_may_be_empty) {
    std::istringstream score("**kern\n4c\n4d\n4e\n4f\n4g\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    PatternPosition gap;
    gap.repeat = PatternRepeat{.min = 0};
    const auto toD = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, gap,
                                               PatternPosition{.keys = {{"kern", {"d"}}}}}).findAll(chorale, 1);
    REQUIRE(toD.size() == 1u);
    CHECK(toD[0].endPosition == 1);
    const auto toG = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, gap,
                                               PatternPosition{.keys = {{"kern", {"g"}}}}}).findAll(chorale, 1);
    REQUIRE(toG.size() == 1u);
    CHECK(toG[0].startPosition == 0);
    CHECK(toG[0].endPosition == 4);
}

TEST_CASE(repeat_at_least_once_needs_an_onset) {
    std::istringstream score("**kern\n4c\n4d\n4e\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    PatternPosition atLeastOne;
    atLeastOne.repeat = PatternRepeat{.min = 1};
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, atLeastOne,
                                    PatternPosition{.keys = {{"kern", {"d"}}}}}).findAll(chorale, 1).empty());
    const auto toE = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, atLeastOne,
                                               PatternPosition{.keys = {{"kern", {"e"}}}}}).findAll(chorale, 1);
    REQUIRE(toE.size() == 1u);
    CHECK(toE[0].endPosition == 2);
}

TEST_CASE(repeat_counts_between_its_min_and_max) {
    std::istringstream score("**kern\n4c\n4d\n4e\n4f\n4g\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    auto countFromCTo = [&](const char* last, PatternRepeat repeat) {
        PatternPosition gap;
        gap.repeat = repeat;
        return AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, gap,
                                         PatternPosition{.keys = {{"kern", {last}}}}}).findAll(chorale, 1).size();
    };
    // Three notes lie between c and g, two between c and f.
    CHECK_EQ(countFromCTo("g", {.min = 0, .max = 2}), std::size_t{0});
    CHECK_EQ(countFromCTo("g", {.min = 0, .max = 3}), std::size_t{1});
    CHECK_EQ(countFromCTo("g", {.min = 3, .max = 3}), std::size_t{1});
    CHECK_EQ(countFromCTo("f", {.min = 3, .max = 3}), std::size_t{0});
    CHECK_EQ(countFromCTo("e", {.min = 2}), std::size_t{0});
}

TEST_CASE(repeat_holds_the_keys_of_its_position_on_every_onset) {
    std::istringstream score("**kern\n4c\n4d\n4e\n4f\n4g\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    PatternPosition withoutE{.keys = {{"!kern", {"e"}}}};
    withoutE.repeat = PatternRepeat{.min = 0};
    PatternPosition withoutA{.keys = {{"!kern", {"a"}}}};
    withoutA.repeat = PatternRepeat{.min = 0};
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, withoutE,
                                    PatternPosition{.keys = {{"kern", {"g"}}}}}).findAll(chorale, 1).empty());
    CHECK_EQ(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, withoutA,
                                       PatternPosition{.keys = {{"kern", {"g"}}}}}).findAll(chorale, 1).size(),
             std::size_t{1});
}

TEST_CASE(repeat_goes_to_the_next_place_the_rest_of_the_pattern_matches_unless_greedy) {
    std::istringstream score("**kern\n4c\n4d\n4c\n4d\n4c\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    PatternPosition gap;
    gap.repeat = PatternRepeat{.min = 0};
    PatternPosition greedyGap;
    greedyGap.repeat = PatternRepeat{.min = 0, .greedy = true};
    // One match for every start: the first c finds the next c, the second c the last one.
    const auto toTheNext = AttributeMatcher("kern", {c, gap, c}).findAll(chorale, 1);
    REQUIRE(toTheNext.size() == 2u);
    CHECK(toTheNext[0].endPosition == 2);
    CHECK(toTheNext[1].endPosition == 4);
    const auto toTheLast = AttributeMatcher("kern", {c, greedyGap, c}).findAll(chorale, 1);
    REQUIRE(toTheLast.size() == 2u);
    CHECK(toTheLast[0].endPosition == 4);
    CHECK(toTheLast[1].endPosition == 4);

    // At the end of a pattern only greedy takes what it may.
    PatternPosition optionalD{.keys = {{"kern", {"d"}}}};
    optionalD.repeat = PatternRepeat{.min = 0, .max = 1};
    const auto withoutD = AttributeMatcher("kern", {c, optionalD}).findAll(chorale, 1);
    REQUIRE(withoutD.size() == 3u);
    CHECK(withoutD[0].endPosition == 0);
    optionalD.repeat->greedy = true;
    const auto withD = AttributeMatcher("kern", {c, optionalD}).findAll(chorale, 1);
    REQUIRE(withD.size() == 3u);
    CHECK(withD[0].endPosition == 1);
    CHECK(withD[2].endPosition == 4);
}

TEST_CASE(repeat_reports_where_its_run_began_and_ended) {
    std::istringstream score("**kern\n4c\n4d\n2e\n4f\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    PatternPosition gap;
    gap.repeat = PatternRepeat{.min = 0};
    const auto matches = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, gap,
                                                   PatternPosition{.keys = {{"kern", {"f"}}}}}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    const auto& run = matches[0].positionOnsets[1];
    CHECK_EQ(run.onsetCount, std::size_t{2});
    // d and e, up to the f.
    CHECK(run.position == 1);
    CHECK(run.duration == 3);
    CHECK(run.position + run.duration == matches[0].positionOnsets[2].position);

    // A run of no onset is where the position after it begins, and takes no time.
    const auto empty = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"e"}}}}, gap,
                                                 PatternPosition{.keys = {{"kern", {"f"}}}}}).findAll(chorale, 1);
    REQUIRE(empty.size() == 1u);
    CHECK_EQ(empty[0].positionOnsets[1].onsetCount, std::size_t{0});
    CHECK(empty[0].positionOnsets[1].position == empty[0].positionOnsets[2].position);
    CHECK(empty[0].positionOnsets[1].duration == 0);
}

TEST_CASE(repeat_once_or_twice_is_the_same_as_one_or_two_positions) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    const PatternPosition any{.keys = {{"kern", {"*"}}}};
    const PatternPosition step{.keys = {{"mint", {"2"}}}};
    PatternPosition stepOnce = step;
    stepOnce.repeat = PatternRepeat{.min = 1, .max = 1};
    PatternPosition stepTwice = step;
    stepTwice.repeat = PatternRepeat{.min = 2, .max = 2};
    PatternPosition stepAndAnyTwice;
    stepAndAnyTwice.repeat = PatternRepeat{.min = 2, .max = 2};
    stepAndAnyTwice.subPattern = {step, any};
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto endLines = [&](const std::vector<PatternPosition>& pattern) {
            std::vector<std::size_t> lines;
            for (const auto& m : AttributeMatcher("kern", pattern).findAll(chorale, voice)) lines.push_back(m.endLineNumber);
            return lines;
        };
        CHECK_EQ(endLines({any, stepOnce}), endLines({any, step}));
        CHECK_EQ(endLines({any, stepTwice}), endLines({any, step, step}));
        CHECK_EQ(endLines({any, stepAndAnyTwice}), endLines({any, step, any, step, any}));
    }
}

TEST_CASE(repeat_of_a_sub_pattern_takes_the_options_of_the_query) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // Two steps down, twice: with their complements, and driven by mint from the note before.
    const PatternPosition stepDown{.keys = {{"mint", {"-2"}}}};
    PatternPosition twice;
    twice.repeat = PatternRepeat{.min = 2, .max = 2};
    twice.subPattern = {stepDown, stepDown};
    const MatcherOptions options{.mintStartAtPreviousToken = true, .mintAllowIntervalComplementation = {"2"}};
    std::size_t found = 0;
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        const auto repeated = AttributeMatcher("mint", {twice}, options).findAll(chorale, voice);
        const auto written = AttributeMatcher("mint", {stepDown, stepDown, stepDown, stepDown}, options).findAll(chorale, voice);
        REQUIRE(repeated.size() == written.size());
        for (std::size_t i = 0; i < repeated.size(); ++i) {
            CHECK_EQ(repeated[i].startLineNumber, written[i].startLineNumber);
            CHECK_EQ(repeated[i].endLineNumber, written[i].endLineNumber);
        }
        found += repeated.size();
    }
    CHECK(found > 0);
}

TEST_CASE(repeat_reads_the_positions_before_it_on_every_onset) {
    std::istringstream score("**kern\n4c\n4d\n4e\n4c\n4f\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    // Away from the first note and back to it.
    PatternPosition away{.keys = {{"!kern.pitch", {"$first"}}}};
    away.repeat = PatternRepeat{.min = 1};
    const auto matches = AttributeMatcher("kern", {PatternPosition{.keys = {{"as", {"$first"}}, {"kern", {"*"}}}}, away,
                                                   PatternPosition{.keys = {{"kern.pitch", {"$first"}}}}}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK(matches[0].startPosition == 0);
    CHECK(matches[0].endPosition == 3);
}

TEST_CASE(repeat_has_no_value_a_reference_could_read) {
    PatternPosition run;
    run.repeat = PatternRepeat{.min = 1};
    CHECK_THROWS(AttributeMatcher("kern", {run, PatternPosition{.keys = {{"kern", {"#1"}}}}}));
    PatternPosition namedRun{.keys = {{"as", {"$run"}}}};
    namedRun.repeat = PatternRepeat{.min = 1};
    CHECK_THROWS(AttributeMatcher("kern", {namedRun, PatternPosition{.keys = {{"kern", {"$run"}}}}}));
    // Its own onset it reads like any position, a subPattern only what comes before it.
    PatternPosition readsItself{.keys = {{"kern", {"*"}}, {"kern.pitch", {"#1"}}}};
    readsItself.repeat = PatternRepeat{.min = 1};
    CHECK_NOTHROW(AttributeMatcher("kern", {readsItself}));
    PatternPosition readsTheFirst;
    readsTheFirst.repeat = PatternRepeat{.min = 1};
    readsTheFirst.subPattern = {PatternPosition{.keys = {{"kern", {"#1"}}}}};
    CHECK_NOTHROW(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, readsTheFirst}));
    PatternPosition readsItsOwnPosition = readsTheFirst;
    readsItsOwnPosition.subPattern = {PatternPosition{.keys = {{"kern", {"#2"}}}}};
    CHECK_THROWS(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, readsItsOwnPosition}));
    PatternPosition readsItsOwnPositionBesideIt = readsTheFirst;
    readsItsOwnPositionBesideIt.keys["kern.pitch"] = {"#2"};
    CHECK_THROWS(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, readsItsOwnPositionBesideIt}));
    PatternPosition namesAPosition = readsTheFirst;
    namesAPosition.subPattern = {PatternPosition{.keys = {{"as", {"$inner"}}, {"kern", {"*"}}}}};
    CHECK_THROWS(AttributeMatcher("kern", {namesAPosition}));
}

TEST_CASE(repeat_refuses_what_it_cannot_match) {
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    PatternPosition repeat;
    repeat.repeat = PatternRepeat{.min = 0, .max = 0};
    CHECK_THROWS(AttributeMatcher("kern", {c, repeat}));
    repeat.repeat = PatternRepeat{.min = 3, .max = 2};
    CHECK_THROWS(AttributeMatcher("kern", {c, repeat}));
    // A pattern that matches nothing, and a subPattern whose repeats match nothing.
    repeat.repeat = PatternRepeat{.min = 0};
    CHECK_THROWS(AttributeMatcher("kern", {repeat, repeat}));
    PatternPosition ofNothing;
    ofNothing.repeat = PatternRepeat{.min = 1};
    ofNothing.subPattern = {repeat};
    CHECK_THROWS(AttributeMatcher("kern", {c, ofNothing}));
    // A subPattern is there to repeat.
    PatternPosition once;
    once.subPattern = {c};
    CHECK_THROWS(AttributeMatcher("kern", {once}));
    // Split and merged notes are no business of a repeat.
    PatternPosition quarters{.keys = {{"duration", {"4"}}}};
    quarters.repeat = PatternRepeat{.min = 1};
    PatternPosition quartersInside;
    quartersInside.repeat = PatternRepeat{.min = 1};
    quartersInside.subPattern = {PatternPosition{.keys = {{"duration", {"4"}}}}};
    PatternPosition longerNotes{.keys = {{"duration", {PatternValue(ComparisonOperator::GreaterThan, "4")}}}};
    longerNotes.repeat = PatternRepeat{.min = 1};
    for (MatcherOptions options : {MatcherOptions{.durationAllowSplitNotes = true}, MatcherOptions{.durationAllowMergedNotes = true}}) {
        CHECK_THROWS(AttributeMatcher("kern", {c, quarters}, options));
        CHECK_THROWS(AttributeMatcher("kern", {c, quartersInside}, options));
        CHECK_NOTHROW(AttributeMatcher("kern", {c, longerNotes}, options));
    }
}

TEST_CASE(repeat_of_a_sub_pattern_matches_all_of_it_each_time) {
    std::istringstream score("**kern\n4c\n4e\n4c\n4e\n4c\n4e\n4c\n4g\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    PatternPosition pendulum;
    pendulum.repeat = PatternRepeat{.min = 2};
    pendulum.subPattern = {PatternPosition{.keys = {{"kern", {"e"}}}}, c};
    // From the first and from the second c there are two more e and c, from the third only one.
    const auto twice = AttributeMatcher("kern", {c, pendulum}).findAll(chorale, 1);
    REQUIRE(twice.size() == 2u);
    CHECK(twice[0].endPosition == 4);
    CHECK(twice[1].endPosition == 6);
    pendulum.repeat->greedy = true;
    const auto asOftenAsItGoes = AttributeMatcher("kern", {c, pendulum}).findAll(chorale, 1);
    REQUIRE(asOftenAsItGoes.size() == 2u);
    CHECK(asOftenAsItGoes[0].endPosition == 6);
    CHECK_EQ(asOftenAsItGoes[0].positionOnsets[1].onsetCount, std::size_t{6});

    // A repeat begun and not finished is not matched: no g follows a c e, an e and a g do after the c.
    std::istringstream unfinishedScore("**kern\n4c\n4e\n4c\n4e\n4c\n4e\n4g\n*-\n");
    HumdrumChorale unfinished(unfinishedScore, "melody", false);
    CHECK(AttributeMatcher("kern", {c, pendulum, PatternPosition{.keys = {{"kern", {"g"}}}}}).findAll(unfinished, 1).empty());
    const auto finished = AttributeMatcher("kern", {c, pendulum, PatternPosition{.keys = {{"kern", {"e"}}}},
                                                                 PatternPosition{.keys = {{"kern", {"g"}}}}}).findAll(unfinished, 1);
    REQUIRE(finished.size() == 1u);
    CHECK_EQ(finished[0].positionOnsets[1].onsetCount, std::size_t{4});
}

TEST_CASE(repeat_never_forbids_what_comes_and_takes_no_onset) {
    std::istringstream score("**kern\n4c\n4e\n4c\n4e\n4c\n4g\n4c\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    const PatternPosition e{.keys = {{"kern", {"e"}}}};
    PatternPosition noE = e;
    noE.repeat = PatternRepeat{.min = 0, .max = 0};
    // A c no e follows: before the g, and the last note, which nothing follows.
    const auto withoutE = AttributeMatcher("kern", {c, noE}).findAll(chorale, 1);
    REQUIRE(withoutE.size() == 2u);
    CHECK(withoutE[0].startPosition == 4);
    CHECK(withoutE[0].endPosition == 4);
    CHECK(withoutE[1].startPosition == 6);
    CHECK_EQ(withoutE[0].positionOnsets[1].onsetCount, std::size_t{0});

    // Before a position it looks at the onset of that position: the same notes, as a c that begins no c e.
    PatternPosition noCAndE;
    noCAndE.repeat = PatternRepeat{.min = 0, .max = 0};
    noCAndE.subPattern = {c, e};
    const auto beginsNoPair = AttributeMatcher("kern", {noCAndE, c}).findAll(chorale, 1);
    REQUIRE(beginsNoPair.size() == 2u);
    CHECK(beginsNoPair[0].startPosition == 4);
    CHECK(beginsNoPair[1].startPosition == 6);

    // A repeat before it goes on until it does not come: from the first c past the e, which a c follows.
    PatternPosition notes;
    notes.repeat = PatternRepeat{.min = 1};
    PatternPosition noC = c;
    noC.repeat = PatternRepeat{.min = 0, .max = 0};
    const auto upToNoC = AttributeMatcher("kern", {c, notes, noC}).findAll(chorale, 1);
    REQUIRE(!upToNoC.empty());
    CHECK(upToNoC[0].startPosition == 0);
    CHECK(upToNoC[0].endPosition == 2);

    // Nothing is not what must not come.
    PatternPosition nothing;
    nothing.repeat = PatternRepeat{.min = 0, .max = 0};
    CHECK_THROWS(AttributeMatcher("kern", {c, nothing}));
}

TEST_CASE(repeat_never_in_a_sub_pattern_excludes_only_its_own_keys) {
    std::istringstream score("**kern\n4c\n4e\n4c\n2e\n4c\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    PatternPosition noE{.keys = {{"kern", {"e"}}}};
    noE.repeat = PatternRepeat{.min = 0, .max = 0};
    PatternPosition quarters{.keys = {{"duration", {"4"}}}};
    quarters.repeat = PatternRepeat{.min = 1, .max = 1};
    quarters.subPattern = {PatternPosition{.keys = {{"kern", {"c"}}}}, noE};
    // The half note e is excluded too: the quarter next to the subPattern is not asked of it.
    const auto matches = AttributeMatcher("kern", {quarters}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK_EQ(matches[0].startLineNumber, 6);
}

TEST_CASE(repeat_of_a_sub_pattern_holds_its_own_keys_on_every_onset) {
    std::istringstream score("**kern\n4c\n4e\n4c\n2e\n4c\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    PatternPosition quarters{.keys = {{"duration", {"4"}}}};
    quarters.repeat = PatternRepeat{.min = 2};
    quarters.subPattern = {PatternPosition{.keys = {{"kern", {"e"}}}}, c};
    PatternPosition quartersAndHalves = quarters;
    quartersAndHalves.keys["duration"] = {"4", "2"};
    CHECK(AttributeMatcher("kern", {c, quarters}).findAll(chorale, 1).empty());
    CHECK_EQ(AttributeMatcher("kern", {c, quartersAndHalves}).findAll(chorale, 1).size(), std::size_t{1});
    // A position of the subPattern keeps its own value of a key, negated or not: the e of any length but an eighth.
    quarters.subPattern = {PatternPosition{.keys = {{"kern", {"e"}}, {"!duration", {"8"}}}}, c};
    CHECK_EQ(AttributeMatcher("kern", {c, quarters}).findAll(chorale, 1).size(), std::size_t{1});
}

TEST_CASE(repeat_of_a_sub_pattern_begins_where_its_first_position_does) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The first position names the note the first interval is measured from, so the match is not shifted to it.
    const PatternPosition from{.keys = {{"mint", {"*"}}}};
    const PatternPosition stepDown{.keys = {{"mint", {"-2"}}}};
    PatternPosition once;
    once.repeat = PatternRepeat{.min = 1, .max = 1};
    once.subPattern = {from, stepDown};
    const MatcherOptions options{.mintStartAtPreviousToken = true};
    const auto repeated = AttributeMatcher("mint", {once}, options).findAll(chorale, 1);
    const auto written = AttributeMatcher("mint", {from, stepDown}, options).findAll(chorale, 1);
    REQUIRE(!written.empty());
    REQUIRE(repeated.size() == written.size());
    for (std::size_t i = 0; i < repeated.size(); ++i) CHECK_EQ(repeated[i].startLineNumber, written[i].startLineNumber);
}

TEST_CASE(repeat_finds_a_phrase_that_touches_another_key) {
    // A phrase in G that reaches D, a phrase that stays in G.
    std::istringstream score("**kern\n*G:\n4g\n4a\n*D:\n4a\n4c#\n*G:\n4b\n4g;\n4d\n4e\n4f#\n4g;\n*-\n");
    HumdrumChorale chorale(score, "keys", false);
    PatternPosition gap;
    gap.repeat = PatternRepeat{.min = 0};
    PatternPosition inAnotherKey{.keys = {{"!key", {"$start"}}}};
    inAnotherKey.repeat = PatternRepeat{.min = 1};
    const auto matches = AttributeMatcher("kern", {PatternPosition{.keys = {{"as", {"$start"}}, {"phrase", {"start"}}}}, gap, inAnotherKey, gap,
                                                   PatternPosition{.keys = {{"phrase", {"end"}}, {"key", {"$start"}}}}}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK(matches[0].startPosition == 0);
    CHECK(matches[0].endPosition == 5);
}

TEST_CASE(repeat_stays_within_a_phrase_with_a_negated_phrase_end) {
    // The first phrase stays in G, the second reaches D.
    std::istringstream score("**kern\n*G:\n4g\n4a\n4g;\n4b\n*D:\n4a\n*G:\n4g;\n*-\n");
    HumdrumChorale chorale(score, "keys", false);
    PatternPosition gap;
    gap.repeat = PatternRepeat{.min = 0};
    PatternPosition gapInThePhrase{.keys = {{"!phrase", {"end"}}}};
    gapInThePhrase.repeat = PatternRepeat{.min = 0};
    PatternPosition inAnotherKey{.keys = {{"!key", {"$start"}}}};
    inAnotherKey.repeat = PatternRepeat{.min = 1};
    const PatternPosition start{.keys = {{"as", {"$start"}}, {"phrase", {"start"}}}};
    const PatternPosition end{.keys = {{"phrase", {"end"}}, {"key", {"$start"}}}};
    // The first phrase reaches on into the second.
    const auto acrossPhrases = AttributeMatcher("kern", {start, gap, inAnotherKey, gap, end}).findAll(chorale, 1);
    REQUIRE(acrossPhrases.size() == 2u);
    CHECK(acrossPhrases[0].startPosition == 0);
    CHECK(acrossPhrases[0].endPosition == 5);
    const auto inOnePhrase = AttributeMatcher("kern", {start, gapInThePhrase, inAnotherKey, gapInThePhrase, end}).findAll(chorale, 1);
    REQUIRE(inOnePhrase.size() == 1u);
    CHECK(inOnePhrase[0].startPosition == 3);
}

TEST_CASE(repeat_holds_its_lyrics_keys_in_one_verse_with_the_rest) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor005"));
    const PatternPosition word{.keys = {{"word", {"*"}}}};
    const PatternPosition initial{.keys = {{"sylpos", {"initial"}}}};
    PatternPosition wordOnce = word;
    wordOnce.repeat = PatternRepeat{.min = 1, .max = 1};
    PatternPosition initialTwice = initial;
    initialTwice.repeat = PatternRepeat{.min = 2, .max = 2};
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        auto count = [&](const std::vector<PatternPosition>& pattern) { return AttributeMatcher("kern", pattern).findAll(chorale, voice).size(); };
        CHECK_EQ(count({word, wordOnce}), count({word, word}));
        CHECK_EQ(count({word, initialTwice}), count({word, initial, initial}));
    }
}

TEST_CASE(repeat_does_not_try_every_way_of_dividing_up_the_onsets) {
    std::string kern = "**kern\n";
    for (int i = 0; i < 400; ++i) kern += "4c\n";
    std::istringstream score(kern + "*-\n");
    HumdrumChorale chorale(score, "melody", false);
    PatternPosition gap;
    gap.repeat = PatternRepeat{.min = 0};
    // Three gaps before a note that is not there, and a reference across them.
    CHECK(AttributeMatcher("kern", {gap, gap, gap, PatternPosition{.keys = {{"kern", {"d"}}}}}).findAll(chorale, 1).empty());
    CHECK(AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"*"}}}}, gap, gap,
                                    PatternPosition{.keys = {{"!kern.pitch", {"#1"}}}}}).findAll(chorale, 1).empty());
}

TEST_CASE(matches_inside_the_match_before_are_left_out_when_overlapping_matches_are_skipped) {
    std::istringstream score("**kern\n4c\n4d\n4c\n4d\n4c\n4e\n4c\n4d\n4c\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    PatternPosition pendulum;
    pendulum.repeat = PatternRepeat{.min = 1, .greedy = true};
    pendulum.subPattern = {PatternPosition{.keys = {{"kern", {"d"}}}}, c};
    // The second c begins a pendulum of its own inside the first.
    CHECK_EQ(AttributeMatcher("kern", {c, pendulum}).findAll(chorale, 1).size(), std::size_t{3});
    const auto apart = AttributeMatcher("kern", {c, pendulum}, MatcherOptions{.skipOverlappingMatches = true}).findAll(chorale, 1);
    REQUIRE(apart.size() == 2u);
    CHECK(apart[0].endPosition == 4);
    CHECK(apart[1].startPosition == 6);

    // The last onset of a match belongs to it too: three notes, and the next three.
    const PatternPosition any{.keys = {{"kern", {"*"}}}};
    const auto threeNotes = AttributeMatcher("kern", {any, any, any}, MatcherOptions{.skipOverlappingMatches = true}).findAll(chorale, 1);
    REQUIRE(threeNotes.size() == 3u);
    CHECK(threeNotes[1].startPosition == 3);
    // So does the note before it that mintStartAtPreviousToken reports: in the bass of chor001 no two steps down
    // begin on the note the two before end on.
    HumdrumChorale chor001(FIXTURE_CHORALE("chor001"));
    const PatternPosition stepDown{.keys = {{"mint", {"-2"}}}};
    const auto steps =
        AttributeMatcher("mint", {stepDown, stepDown}, MatcherOptions{.mintStartAtPreviousToken = true, .skipOverlappingMatches = true})
            .findAll(chor001, 1);
    REQUIRE(steps.size() > 1u);
    for (std::size_t i = 1; i < steps.size(); ++i) CHECK(steps[i].startPosition > steps[i - 1].endPosition);

    // A wildcard that may take no onset says nothing about where the match begins: the two steps down that end on
    // beat 8 1/2 begin on beat 7, the note before them.
    PatternPosition optionalWildcard{.keys = {{"mint", {"*"}}}};
    optionalWildcard.repeat = PatternRepeat{.min = 0, .max = 1};
    const auto shifted =
        AttributeMatcher("mint", {optionalWildcard, stepDown, stepDown}, MatcherOptions{.mintStartAtPreviousToken = true}).findAll(chor001, 1);
    const auto endingOnBeat8AndAHalf = [&](hum::HumNum start) {
        return std::any_of(shifted.begin(), shifted.end(), [&](const auto& m) { return m.startPosition == start && m.endPosition == hum::HumNum(17, 2); });
    };
    CHECK(endingOnBeat8AndAHalf(7));
    CHECK(!endingOnBeat8AndAHalf(8));
}

TEST_CASE(repeat_goes_on_to_where_the_match_has_to_end) {
    std::istringstream score("**kern\n4c\n4d\n4c\n4d\n4c\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    PatternPosition gap;
    gap.repeat = PatternRepeat{.min = 0};
    const AttributeMatcher matcher("kern", {c, gap, c});
    // On its own the gap stops at the next c.
    CHECK(matcher.findAll(chorale, 1)[0].endPosition == 2);
    const auto endingOnTheLast = matcher.findAll(chorale, 1, {std::nullopt, hum::HumNum(4), {}});
    REQUIRE(endingOnTheLast.size() == 2u);
    CHECK(endingOnTheLast[0].startPosition == 0);
    CHECK(endingOnTheLast[0].endPosition == 4);
    CHECK_EQ(matcher.findAll(chorale, 1, {hum::HumNum(0), hum::HumNum(4), {}}).size(), std::size_t{1});
    CHECK(matcher.findAll(chorale, 1, {hum::HumNum(0), hum::HumNum(3), {}}).empty());

    // And past an end that is not accepted.
    choralesearch::MatchConditions conditions;
    conditions.accepts = [](const choralesearch::MatchCandidate& candidate) { return candidate.endPosition == 4; };
    const auto accepted = matcher.findAll(chorale, 1, conditions);
    REQUIRE(accepted.size() == 2u);
    CHECK(accepted[0].startPosition == 0);
    CHECK(accepted[1].startPosition == 2);
}

TEST_CASE(repeat_lasts_no_longer_than_its_longest_duration) {
    // After the c two eighths, a quarter and a half note: g begins 2 quarter notes after the c has ended.
    std::istringstream score("**kern\n4c\n8d\n8e\n4f\n2g\n4a\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    auto countFromCTo = [&](const char* last, PatternRepeat repeat) {
        PatternPosition gap;
        gap.repeat = repeat;
        return AttributeMatcher("kern", {c, gap, PatternPosition{.keys = {{"kern", {last}}}}}).findAll(chorale, 1).size();
    };
    CHECK_EQ(countFromCTo("f", {.maxDuration = "4"}), std::size_t{1});
    CHECK_EQ(countFromCTo("g", {.maxDuration = "4"}), std::size_t{0});
    CHECK_EQ(countFromCTo("g", {.maxDuration = "2"}), std::size_t{1});
    // In quarter notes, and the narrower of both.
    CHECK_EQ(countFromCTo("g", {.maxQuarterNotes = 2}), std::size_t{1});
    CHECK_EQ(countFromCTo("g", {.maxDuration = "4", .maxQuarterNotes = 2}), std::size_t{0});
    // Three onsets do not fit into a quarter here.
    CHECK_EQ(countFromCTo("g", {.min = 3, .maxDuration = "4"}), std::size_t{0});
    // As far as it goes is as far as it may last.
    PatternPosition forAHalfNote;
    forAHalfNote.repeat = PatternRepeat{.greedy = true, .maxDuration = "2"};
    const auto matches = AttributeMatcher("kern", {c, forAHalfNote}).findAll(chorale, 1);
    REQUIRE(matches.size() == 1u);
    CHECK(matches[0].endPosition == 2);
}

TEST_CASE(repeat_lasts_at_least_its_shortest_duration) {
    std::istringstream score("**kern\n4c\n8d\n8e\n4f\n2g\n4a\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    const PatternPosition any{.keys = {{"kern", {"*"}}}};
    auto endAfter = [&](PatternRepeat repeat, bool anotherNote) {
        PatternPosition run;
        run.repeat = repeat;
        const auto matches = AttributeMatcher("kern", anotherNote ? std::vector<PatternPosition>{c, run, any} : std::vector<PatternPosition>{c, run})
                                 .findAll(chorale, 1);
        return matches.empty() ? hum::HumNum(-1) : matches[0].endPosition;
    };
    // A half note is reached with the f, which begins at 2; the g after it begins at 3.
    CHECK(endAfter({.minDuration = "2"}, false) == 2);
    CHECK(endAfter({.minDuration = "2"}, true) == 3);
    CHECK(endAfter({.minQuarterNotes = 4}, true) == 5);
    // Between a shortest and a longest duration.
    CHECK(endAfter({.minDuration = "4", .maxDuration = "4"}, true) == 2);
    CHECK(endAfter({.minDuration = "4.", .maxDuration = "4."}, true) == -1);
    // A run that has to last is no empty pattern.
    PatternPosition lasting;
    lasting.repeat = PatternRepeat{.minDuration = "4"};
    CHECK_NOTHROW(AttributeMatcher("kern", {lasting}));
}

TEST_CASE(repeat_of_a_sub_pattern_lasts_as_long_as_all_its_repeats) {
    std::istringstream score("**kern\n4c\n8d\n8e\n4f\n2g\n4a\n*-\n");
    HumdrumChorale chorale(score, "melody", false);
    const PatternPosition any{.keys = {{"kern", {"*"}}}};
    auto endOfPairsWithin = [&](const char* longest) {
        PatternPosition pairs;
        pairs.repeat = PatternRepeat{.min = 1, .greedy = true, .maxDuration = longest};
        pairs.subPattern = {any, any};
        const auto matches = AttributeMatcher("kern", {PatternPosition{.keys = {{"kern", {"c"}}}}, pairs}).findAll(chorale, 1);
        return matches.empty() ? hum::HumNum(-1) : matches[0].endPosition;
    };
    // d and e are a quarter, with f and g a whole note.
    CHECK(endOfPairsWithin("4") == hum::HumNum(3, 2));
    CHECK(endOfPairsWithin("1") == 3);
    CHECK(endOfPairsWithin("8") == -1);
}

TEST_CASE(repeat_refuses_durations_it_cannot_last) {
    const PatternPosition c{.keys = {{"kern", {"c"}}}};
    PatternPosition gap;
    gap.repeat = PatternRepeat{.minDuration = "2", .maxDuration = "4"};
    CHECK_THROWS(AttributeMatcher("kern", {c, gap, c}));
    gap.repeat = PatternRepeat{.maxQuarterNotes = 0};
    CHECK_THROWS(AttributeMatcher("kern", {c, gap, c}));
    // The narrower limits count: a half note is longer than one quarter.
    gap.repeat = PatternRepeat{.minDuration = "2", .maxQuarterNotes = 1};
    CHECK_THROWS(AttributeMatcher("kern", {c, gap, c}));
}

TEST_CASE(matcher_mint_from_the_position_before_is_the_interval_into_the_note) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    const PatternPosition note{.keys = {{"attack", {"true"}}}};
    for (std::size_t voice = 1; voice <= 4; ++voice) {
        for (const char* interval : {"-2", "+M2", "P1", "4"}) {
            const auto count = [&](const char* key) {
                return AttributeMatcher("kern", {note, PatternPosition{.keys = {{key, {interval}}}}}).findAll(chorale, voice).size();
            };
            CHECK_EQ(count("mint-#1"), count("mint"));
        }
    }
}

TEST_CASE(matcher_mint_from_an_earlier_position_measures_across_the_notes_between) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    const PatternPosition any{.keys = {{"kern", {"*"}}}};
    const auto count = [&](AttributeMap third) {
        return AttributeMatcher("kern", {any, any, PatternPosition{.keys = std::move(third)}}).findAll(chorale, 4).size();
    };
    const std::size_t back = count({{"mint-#1", {"P1"}}});
    REQUIRE(back > 0);
    CHECK_EQ(back, count({{"kern.pitch", {"#1"}}}));
    CHECK_EQ(back + count({{"!mint-#1", {"P1"}}}), count({{"kern", {"*"}}}));

    // The parts and a comparison, as mint has them.
    CHECK_EQ(count({{"mint-#1.direction", {"none"}}}), back);
    CHECK_EQ(count({{"mint-#1.direction", {"+"}}}) + count({{"mint-#1.direction", {"-"}}}) + back, count({{"mint-#1", {"*"}}}));
    CHECK_EQ(count({{"mint-#1.number", {"3"}}}), count({{"mint-#1", {"+3", "-3"}}}));
    CHECK_EQ(count({{"mint-#1.interval", {"M3"}}}), count({{"mint-#1", {"+M3", "-M3"}}}));
    CHECK_EQ(count({{"mint-#1", {{ComparisonOperator::GreaterThan, "2"}}}}) + count({{"mint-#1.number", {"1", "2"}}}),
             count({{"mint-#1", {"*"}}}));
    CHECK(count({{"mint-#1", {{ComparisonOperator::GreaterThan, "2"}}}}) > 0);

    // By name.
    const PatternPosition start{.keys = {{"as", {"$start"}}, {"kern", {"*"}}}};
    CHECK_EQ(AttributeMatcher("kern", {start, any, PatternPosition{.keys = {{"mint-$start", {"P1"}}}}}).findAll(chorale, 4).size(), back);
}

TEST_CASE(matcher_mint_from_or_to_a_rest_is_no_interval) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor006"));
    const auto count = [&](AttributeMap first, AttributeMap second) {
        return AttributeMatcher("kern", {PatternPosition{.keys = std::move(first)}, PatternPosition{.keys = std::move(second)}})
            .findAll(chorale, 1).size();
    };
    // The bass has a rest: only the negated key holds from it and at it.
    const std::size_t fromRest = count({{"kern", {"r"}}}, {{"kern", {"*"}}});
    const std::size_t toRest = count({{"kern", {"*"}}}, {{"kern", {"r"}}});
    REQUIRE(fromRest > 0);
    REQUIRE(toRest > 0);
    CHECK_EQ(count({{"kern", {"r"}}}, {{"mint-#1", {"*"}}}), std::size_t{0});
    CHECK_EQ(count({{"kern", {"r"}}}, {{"!mint-#1", {"*"}}}), fromRest);
    CHECK_EQ(count({{"kern", {"*"}}}, {{"kern", {"r"}}, {"mint-#1", {"*"}}}), std::size_t{0});
    CHECK_EQ(count({{"kern", {"*"}}}, {{"kern", {"r"}}, {"!mint-#1", {"*"}}}), toRest);
}

TEST_CASE(matcher_mint_from_a_held_position_measures_from_the_note_sounding_there) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    PatternPosition held{.keys = {{"sustain", {"true"}}}};
    held.repeat = choralesearch::PatternRepeat{.min = 0};
    // The soprano strikes a note, holds it while the bass moves, and strikes the next.
    const auto count = [&](const char* key, const char* interval) {
        return AttributeMatcher("hint-14", {PatternPosition{.keys = {{"as", {"$struck"}}, {"attack", {"true"}}}},
                                            PatternPosition{.keys = {{"as", {"$held"}}, {"sustain", {"true"}}}}, held,
                                            PatternPosition{.keys = {{"attack", {"true"}}, {key, {interval}}}}})
            .findAll(chorale, 4).size();
    };
    REQUIRE(count("mint-$struck", "2") > 0);
    for (const char* interval : {"2", "P1", "-3"}) CHECK_EQ(count("mint-$held", interval), count("mint-$struck", interval));

    // Where the soprano holds its note it strikes none: no interval leads there.
    const auto heldCount = [&](AttributeMap keys) {
        keys["sustain"] = {"true"};
        return AttributeMatcher("hint-14", {PatternPosition{.keys = {{"attack", {"true"}}}}, PatternPosition{.keys = std::move(keys)}})
            .findAll(chorale, 4).size();
    };
    REQUIRE(heldCount({}) > 0);
    CHECK_EQ(heldCount({{"mint-#1", {"*"}}}), std::size_t{0});
    CHECK_EQ(heldCount({{"!mint-#1", {"P1"}}}), heldCount({}));
}

TEST_CASE(matcher_mint_from_takes_the_complement_of_an_interval_that_allows_it) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    const PatternPosition any{.keys = {{"kern", {"*"}}}};
    const auto count = [&](std::vector<PatternValue> intervals, MatcherOptions options = {}) {
        return AttributeMatcher("kern", {any, any, PatternPosition{.keys = {{"mint-#1", std::move(intervals)}}}}, options).findAll(chorale, 1).size();
    };
    CHECK_EQ(count({"-5"}, MatcherOptions{.mintAllowIntervalComplementation = {"5"}}), count({"-5", "+4"}));
    CHECK(count({"-5", "+4"}) > count({"-5"}));
}
