#include "test_framework.hpp"

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "ComputedSpines.hpp"
#include "HumdrumChorale.hpp"

using choralesearch::HumdrumChorale;
using choralesearch::KeyContext;
using choralesearch::keyScaleDegree;

namespace {

// The line a spine's data token sits on `position` quarter notes into the piece. The tests name
// where in the music they mean and look the line up, because a line number moves whenever
// anything above it does -- a header record dropped from the fixtures moved all of them once.
int dataLineAtPosition(hum::HTp spineStart, hum::HumNum position) {
    for (hum::HTp token = spineStart; token; token = token->getNextToken()) {
        if (token->isData() && token->getDurationFromStart() == position) return token->getLineNumber();
    }
    return -1;
}

// The same for the barline a spine reaches at that position.
int barlineAtPosition(hum::HTp spineStart, hum::HumNum position) {
    for (hum::HTp token = spineStart; token; token = token->getNextToken()) {
        if (token->isBarline() && token->getDurationFromStart() == position) return token->getLineNumber();
    }
    return -1;
}

} // namespace

TEST_CASE(constructor_sets_path_and_id_from_the_filename_stem) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK_EQ(chorale.id(), std::string("chor029"));
    CHECK_EQ(chorale.path(), FIXTURE_CHORALE("chor029"));
}

TEST_CASE(constructor_throws_on_a_missing_file) {
    minitest::SilenceStderr silence;
    CHECK_THROWS(HumdrumChorale("/nonexistent/path/to/chorale.krn"));
}

TEST_CASE(available_features_lists_kern_and_the_computed_spines) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    auto features = chorale.availableFeatures();
    // std::map-backed storage, so this comes back key-sorted rather than in
    // file order -- "deg" < "fb" < "hint-12" < ... < "hint-34" < "kern" <
    // "metweight" < "mint". The lyrics are the **text spines, and word and syl read from them.
    CHECK_EQ(features, (std::vector<std::string>{"deg", "fb", "hint-12", "hint-13", "hint-14", "hint-23", "hint-24",
                                                  "hint-34", "kern", "metweight", "mint", "syl", "text", "word"}));
    HumdrumChorale withoutLyrics(FIXTURE_CHORALE("chor006"));
    CHECK_EQ(withoutLyrics.availableFeatures(), (std::vector<std::string>{"deg", "fb", "hint-12", "hint-13", "hint-14", "hint-23",
                                                                           "hint-24", "hint-34", "kern", "metweight", "mint"}));
}

TEST_CASE(has_feature_is_true_for_present_and_false_for_absent) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK(chorale.hasFeature("kern"));
    CHECK(chorale.hasFeature("deg"));
    CHECK(chorale.hasFeature("mint"));
    CHECK(chorale.hasFeature("fb"));
    CHECK(chorale.hasFeature("metweight"));
    CHECK(!chorale.hasFeature("hint"));
    CHECK(!chorale.hasFeature("nonexistent"));
}

TEST_CASE(spine_returns_null_for_an_unknown_feature) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK(chorale.spine("nonexistent", 1) == nullptr);
}

TEST_CASE(spine_returns_null_for_an_out_of_range_voice) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK(chorale.spine("kern", 0) == nullptr);
    CHECK(chorale.spine("kern", 5) == nullptr); // chor029 only has 4 **kern voices
}

TEST_CASE(spine_voice_order_matches_bass_tenor_alto_soprano_columns) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The downbeat of measure 1, the chorale's first full onset, with a different pitch in every
    // column: 4G(bass) 4B(tenor) 4d(alto) 4g(soprano).
    const int line = dataLineAtPosition(chorale.spine("kern", 1), 0);
    REQUIRE(line > 0);
    auto tokenTextAt = [&](std::size_t voice) {
        auto tok = chorale.tokenAtLine("kern", voice, line);
        REQUIRE(tok != nullptr);
        return std::string(*tok);
    };
    CHECK_EQ(tokenTextAt(1), std::string("4G"));
    CHECK_EQ(tokenTextAt(2), std::string("4B"));
    CHECK_EQ(tokenTextAt(3), std::string("4d"));
    CHECK_EQ(tokenTextAt(4), std::string("4g"));
}

TEST_CASE(token_at_line_returns_null_for_a_null_token) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The second half of beat 4 in measure 1, where the tenor moves and the bass does not: the
    // bass column is "." there, still sounding its previous note, so it has no onset and must
    // not be read as a match. The line is looked up through the tenor, the voice that moves.
    const int line = dataLineAtPosition(chorale.spine("kern", 2), hum::HumNum(7, 2));
    REQUIRE(line > 0);
    CHECK(chorale.tokenAtLine("kern", 1, line) == nullptr);
    // Same line, tenor column has a real (if tied) onset: "8F#J".
    auto tenorTok = chorale.tokenAtLine("kern", 2, line);
    REQUIRE(tenorTok != nullptr);
    CHECK_EQ(std::string(*tenorTok), std::string("8F#J"));
}

TEST_CASE(token_at_line_returns_null_for_a_non_data_line) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    // The barline opening measure 1 ("=1-") stands at the same position as the first onset and is
    // not a data line.
    const int line = barlineAtPosition(chorale.spine("kern", 1), 0);
    REQUIRE(line > 0);
    CHECK(chorale.tokenAtLine("kern", 1, line) == nullptr);
}

TEST_CASE(token_at_line_returns_null_for_a_missing_spine) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK(chorale.tokenAtLine("nonexistent", 1, 10) == nullptr);
    CHECK(chorale.tokenAtLine("kern", 5, 10) == nullptr);
}

TEST_CASE(token_at_line_returns_null_for_a_line_outside_the_file) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK(chorale.tokenAtLine("kern", 1, 0) == nullptr);
    CHECK(chorale.tokenAtLine("kern", 1, 1000000) == nullptr);
}

TEST_CASE(has_feature_is_true_for_all_six_hint_pair_spines) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    for (const std::string& pair : {"hint-12", "hint-13", "hint-14", "hint-23", "hint-24", "hint-34"}) {
        CHECK(chorale.hasFeature(pair));
    }
    CHECK(!chorale.hasFeature("hint"));
}

TEST_CASE(hint_pair_spine_has_exactly_one_entry_regardless_of_the_pair) {
    // Unlike kern/deg/mint (4 spines, one per voice), each hint-<pair> name has exactly
    // one spine in the whole file -- voice 1 resolves it, any other voice is out of range.
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK(chorale.spine("hint-14", 1) != nullptr);
    CHECK(chorale.spine("hint-14", 2) == nullptr);
    CHECK(chorale.spine("hint-14", 0) == nullptr);
}

TEST_CASE(voice_count_is_the_number_of_kern_spines) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    CHECK_EQ(chorale.voiceCount(), std::size_t{4});
}

TEST_CASE(phrase_endings_are_where_the_fermatas_close_a_phrase) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor029"));
    std::vector<hum::HumNum> endings = chorale.phraseEndings();
    CHECK_EQ(endings.size(), std::size_t{6});
    CHECK(std::is_sorted(endings.begin(), endings.end()));
    // Every chorale closes on a fermata: the last ending is where the piece ends.
    CHECK(endings.back() > endings.front());
}

TEST_CASE(collect_info_reads_the_meters_the_key_and_the_measures_off_a_small_score) {
    std::istringstream score(
        "!!!OTL@@DE: Ein Titel mit Umlaut: &auml;\n"
        "!!!OTL@EN: A title\n"
        "**kern\t**kern\n"
        "*clefF4\t*clefG2\n"
        "*e:phr\t*e:phr\n"
        "*M4/4\t*M4/4\n"
        "4E\t4e\n"
        "=1\t=1\n"
        "4F\t4f\n"
        "=:|!\t=:|!\n"
        "*M3/4\t*M3/4\n"
        "*G:\t*G:\n"
        "=3a\t=3a\n"
        "4G\t4g\n"
        "==\t==\n"
        "*-\t*-\n");
    choralesearch::ChoraleInfo info = HumdrumChorale(score, "score", false).collectInfo();

    CHECK_EQ(info.id, std::string("score"));
    REQUIRE(info.titles.size() == 2u);
    CHECK_EQ(info.titles[0], std::string("Ein Titel mit Umlaut: \xC3\xA4"));
    CHECK_EQ(info.titles[1], std::string("A title"));
    CHECK_EQ(info.meters, (std::vector<std::string>{"4/4", "3/4"}));
    REQUIRE(info.key.has_value());
    CHECK_EQ(*info.key, std::string("e")); // the first key, not the one it changes to
    CHECK_EQ(*info.mode, std::string("phrygian"));
    CHECK_EQ(info.measureCount, std::size_t{3}); // the highest number a barline carries, "3a" included
    CHECK_EQ(info.duration, 3.0); // three quarter notes
}

TEST_CASE(collect_info_reads_the_key_of_the_first_note_below_the_church_mode_of_the_source) {
    std::istringstream score("**kern\n*e:phr\n*a:\n4e\n*C:\n4c\n*-\n");
    choralesearch::ChoraleInfo info = HumdrumChorale(score, "phrygian", false).collectInfo();
    CHECK_EQ(*info.key, std::string("a"));
    CHECK_EQ(*info.mode, std::string("minor"));
    CHECK_EQ(info.cantusFirmus->key, std::string("e"));
    CHECK_EQ(info.cantusFirmus->mode, std::string("phrygian"));
    CHECK_EQ(info.cantusFirmus->keyDeg, std::string("5"));
}

TEST_CASE(collect_info_reads_the_key_changes_with_the_line_they_take_effect_on) {
    std::istringstream score("**kern\n*e:phr\n*a:\n4e\n=1\n*C:\n4c\n*g:dor\n4g\n*-\n");
    const std::vector<choralesearch::KeyChange> changes = HumdrumChorale(score, "keys", false).collectInfo().keyChanges;
    REQUIRE(changes.size() == 3u);
    CHECK_EQ(changes[0].line, 4);
    CHECK_EQ(changes[0].durationFromStart, 0.0);
    CHECK_EQ(changes[1].durationFromStart, 1.0);
    CHECK_EQ(changes[2].durationFromStart, 2.0);
    CHECK_EQ(changes[0].keyContext.key, std::string("a"));
    CHECK_EQ(changes[0].keyContext.mode, std::string("minor"));
    CHECK_EQ(changes[0].keyContext.keyDeg, std::string("1"));
    CHECK_EQ(changes[0].signature, 0);
    CHECK_EQ(changes[1].line, 7);
    CHECK_EQ(changes[1].keyContext.key, std::string("C"));
    CHECK_EQ(changes[1].keyContext.keyDeg, std::string("3"));
    CHECK_EQ(changes[2].line, 9);
    CHECK_EQ(changes[2].keyContext.key, std::string("g"));
    CHECK_EQ(changes[2].keyContext.mode, std::string("dorian"));
    CHECK_EQ(changes[2].keyContext.keyDeg, std::string("7"));
    CHECK_EQ(changes[2].signature, -1);
}

TEST_CASE(collect_info_reads_an_undefined_key) {
    std::istringstream score("**kern\n*G:\n4g\n*?:\n4a\n*D:\n4d\n*-\n");
    const std::vector<choralesearch::KeyChange> changes = HumdrumChorale(score, "undefined", false).collectInfo().keyChanges;
    REQUIRE(changes.size() == 3u);
    CHECK_EQ(changes[1].line, 5);
    CHECK_EQ(changes[1].keyContext.key, std::string("?"));
    CHECK_EQ(changes[1].keyContext.keyDeg, std::string(""));
    CHECK_EQ(changes[2].keyContext.keyDeg, std::string("5"));
}

TEST_CASE(collect_info_reads_a_repeated_key_as_no_change) {
    std::istringstream score("**kern\n*G:\n4g\n*G:\n4a\n*?:\n4b\n*?:\n4c\n*-\n");
    const std::vector<choralesearch::KeyChange> changes = HumdrumChorale(score, "repeated", false).collectInfo().keyChanges;
    REQUIRE(changes.size() == 2u);
    CHECK_EQ(changes[0].keyContext.key, std::string("G"));
    CHECK_EQ(changes[1].keyContext.key, std::string("?"));
    CHECK_EQ(changes[1].line, 7);
}

TEST_CASE(key_regions_run_from_one_key_change_to_the_next) {
    // Phrases end at 2, 4 and 6: G major up to 2 (line 3), E minor up to 3 (line 6), G major again to the end (line 8).
    std::istringstream score("**kern\n*G:\n4g\n4a;\n*e:\n4b\n*G:\n4c;\n4d\n4e;\n*-\n");
    HumdrumChorale chorale(score, "return", false);
    const std::vector<choralesearch::KeyRegion>& regions = chorale.keyRegions();
    REQUIRE(regions.size() == 3u);
    CHECK_EQ(regions[0].firstLineNumber, 3);
    CHECK_EQ(regions[0].lastLineNumber, 4);
    CHECK_EQ(chorale.keyContextAtLine(regions[1].firstLineNumber)->key, std::string("e"));
    CHECK_EQ(regions[1].startPosition, hum::HumNum(2));
    CHECK_EQ(regions[1].endPosition, hum::HumNum(3));
    CHECK_EQ(regions[2].endPosition, hum::HumNum(6));
}

TEST_CASE(key_regions_know_whether_a_phrase_starts_or_ends_in_them) {
    // Phrases end at 2, 4 and 6: G major up to 2 (line 3), E minor up to 3 (line 6), G major again to the end (line 8).
    std::istringstream score("**kern\n*G:\n4g\n4a;\n*e:\n4b\n*G:\n4c;\n4d\n4e;\n*-\n");
    HumdrumChorale chorale(score, "return", false);
    const std::vector<choralesearch::KeyRegion>& regions = chorale.keyRegions();
    REQUIRE(regions.size() == 3u);
    CHECK(regions[0].containsPhraseStart);
    CHECK(regions[0].containsPhraseEnd);
    CHECK(regions[1].containsPhraseStart);
    CHECK(!regions[1].containsPhraseEnd);
    CHECK(regions[2].containsPhraseEnd);
}

TEST_CASE(key_regions_split_at_the_phrases_start_one_with_every_phrase) {
    // Phrases end at 2, 4 and 6: G major up to 2 (line 3), E minor up to 3 (line 6), G major again to the end (line 8).
    std::istringstream score("**kern\n*G:\n4g\n4a;\n*e:\n4b\n*G:\n4c;\n4d\n4e;\n*-\n");
    HumdrumChorale chorale(score, "return", false);
    const std::vector<choralesearch::KeyRegion>& regions = chorale.keyRegions(true);
    REQUIRE(regions.size() == 4u);
    CHECK_EQ(regions[2].lastLineNumber, 8);
    CHECK_EQ(regions[3].firstLineNumber, 9);
}

TEST_CASE(key_regions_merge_a_repeated_key_and_an_undefined_one) {
    std::istringstream score("**kern\n*G:\n4g\n*G:\n4a\n*?:\n4b\n*?:\n4c\n*-\n");
    HumdrumChorale chorale(score, "repeated", false);
    const std::vector<choralesearch::KeyRegion>& regions = chorale.keyRegions();
    REQUIRE(regions.size() == 2u);
    CHECK_EQ(regions[1].firstLineNumber, 7);
}

TEST_CASE(collect_info_has_no_key_and_no_measures_where_the_score_states_none) {
    std::istringstream score("**kern\n4c\n4d\n*-\n");
    choralesearch::ChoraleInfo info = HumdrumChorale(score, "bare", false).collectInfo();
    CHECK(info.titles.empty());
    CHECK(info.meters.empty());
    CHECK(!info.key.has_value());
    CHECK(!info.mode.has_value());
    CHECK(!info.cantusFirmus.has_value());
    CHECK_EQ(info.measureCount, std::size_t{0});
    CHECK_EQ(info.duration, 2.0);
    CHECK_EQ(info.phraseCount, std::size_t{0});
}

TEST_CASE(collect_info_has_no_starting_key_where_an_undefined_one_follows_the_cantus_firmus) {
    std::istringstream score("**kern\n*F:\n*?:\n4c\n*F:\n4d\n*-\n");
    choralesearch::ChoraleInfo info = HumdrumChorale(score, "undefined", false).collectInfo();
    CHECK(!info.key.has_value());
    CHECK(!info.mode.has_value());
    REQUIRE(info.cantusFirmus.has_value());
    CHECK_EQ(info.cantusFirmus->key, std::string("F"));
}

TEST_CASE(collect_info_reads_what_the_score_states_about_itself) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor001"));
    choralesearch::ChoraleInfo info = chorale.collectInfo();
    CHECK_EQ(info.id, std::string("chor001"));
    REQUIRE(info.titles.size() == 2u);
    CHECK_EQ(info.titles[0], std::string("Aus meines Herzens Grunde"));
    CHECK_EQ(info.meters, (std::vector<std::string>{"3/4"}));
    CHECK_EQ(info.measureCount, std::size_t{21});
    CHECK_EQ(info.phraseCount, std::size_t{6});
    REQUIRE(info.key.has_value());
    CHECK_EQ(*info.key, std::string("G")); // it modulates to e minor later, but starts in G
    CHECK_EQ(*info.mode, std::string("major"));
}

TEST_CASE(collect_info_decodes_the_html_entities_of_a_title) {
    CHECK_EQ(HumdrumChorale(FIXTURE_CHORALE("chor005")).collectInfo().titles.front(),
             std::string("An Wasserfl\xC3\xBC" "ssen Babylon"));
}

TEST_CASE(collect_info_reads_a_minor_start_under_a_dorian_cantus_firmus) {
    choralesearch::ChoraleInfo info = HumdrumChorale(FIXTURE_CHORALE("chor008")).collectInfo();
    CHECK_EQ(*info.key, std::string("f"));
    CHECK_EQ(*info.mode, std::string("minor"));
    REQUIRE(info.cantusFirmus.has_value());
    CHECK_EQ(info.cantusFirmus->mode, std::string("dorian"));
    CHECK_EQ(info.phraseCount, std::size_t{9});
}

TEST_CASE(the_computed_spines_are_added_in_the_order_the_corpus_has_them) {
    hum::HumdrumFile infile;
    // chor006 has no lyrics: the tools would put the computed spines after the **text spines.
    infile.read(FIXTURE_CHORALE("chor006"));
    choralesearch::addComputedSpines(infile);
    std::stringstream text;
    text << infile;
    CHECK(text.str().find(std::string(choralesearch::kExclusiveInterpretationsWithComputedSpines) + "\n") !=
          std::string::npos);
}

TEST_CASE(a_chorale_with_the_computed_spines_is_read_as_it_is) {
    hum::HumdrumFile infile;
    infile.read(FIXTURE_CHORALE("chor006"));
    choralesearch::addComputedSpines(infile);
    std::stringstream contents;
    contents << infile;
    HumdrumChorale chorale(contents, "chor006");
    CHECK_EQ(chorale.voiceCount(), std::size_t{4});
    CHECK(chorale.spine("mint", 4) != nullptr);
    CHECK(chorale.spine("mint", 5) == nullptr);
}

TEST_CASE(a_chorale_with_only_some_of_the_computed_spines_is_rejected) {
    hum::HumdrumFile infile;
    infile.read(FIXTURE_CHORALE("chor006"));
    choralesearch::addComputedSpines(infile);
    std::stringstream text;
    text << infile;
    std::string partial = text.str();
    partial.replace(partial.find("**hint-34"), 9, "**dynam");
    std::istringstream contents(partial);
    minitest::SilenceStderr silence;
    CHECK_THROWS(HumdrumChorale(contents, "chor029"));
}

TEST_CASE(key_scale_degree_is_the_degree_of_the_tonic_in_the_starting_key) {
    CHECK_EQ(keyScaleDegree("G", "G", "major"), std::string("1"));
    CHECK_EQ(keyScaleDegree("D", "G", "major"), std::string("5"));
    CHECK_EQ(keyScaleDegree("C", "G", "major"), std::string("4"));
    CHECK_EQ(keyScaleDegree("e", "G", "major"), std::string("6"));
    CHECK_EQ(keyScaleDegree("f#", "G", "major"), std::string("7"));
    CHECK_EQ(keyScaleDegree("B-", "G", "major"), std::string("3-"));
    CHECK_EQ(keyScaleDegree("f#", "F", "major"), std::string("1+"));
    CHECK_EQ(keyScaleDegree("G-", "F", "major"), std::string("2-"));
    // In minor the scale is the natural one, as **deg has it.
    CHECK_EQ(keyScaleDegree("C", "a", "minor"), std::string("3"));
    CHECK_EQ(keyScaleDegree("E", "a", "minor"), std::string("5"));
    CHECK_EQ(keyScaleDegree("d", "a", "minor"), std::string("4"));
    CHECK_EQ(keyScaleDegree("D", "e", "minor"), std::string("7"));
    CHECK_EQ(keyScaleDegree("C#", "a", "minor"), std::string("3+"));
    // The church modes have scales of their own.
    CHECK_EQ(keyScaleDegree("E-", "g", "dorian"), std::string("6-"));
    CHECK_EQ(keyScaleDegree("F", "e", "phrygian"), std::string("2"));
    CHECK_EQ(keyScaleDegree("F", "G", "mixolydian"), std::string("7"));
    CHECK_EQ(keyScaleDegree("D", "e", "dorian"), std::string("7"));
    CHECK_EQ(keyScaleDegree("c#", "e", "dorian"), std::string("6"));
    CHECK_EQ(keyScaleDegree("F", "B-", "lydian"), std::string("5"));
    CHECK_EQ(keyScaleDegree("E-", "B-", "lydian"), std::string("4-"));
    // The letters decide the degree, so enharmonic tonics are told apart.
    CHECK_EQ(keyScaleDegree("G-", "F", "major"), std::string("2-"));
    CHECK_EQ(keyScaleDegree("f#", "F", "major"), std::string("1+"));
    CHECK_EQ(keyScaleDegree("B#", "C", "major"), std::string("7+"));
    CHECK_EQ(keyScaleDegree("C-", "C", "major"), std::string("1-"));
    CHECK_EQ(keyScaleDegree("A--", "G", "major"), std::string("2--"));
}

TEST_CASE(key_context_is_the_last_key_designation_above_the_line) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor039"));
    std::vector<std::string> keys; // key and scale degree, each time a data line is in another key
    std::string designated;
    for (hum::HTp token = chorale.spine("kern", 1); token; token = token->getNextToken()) {
        if (token->isKeyDesignation()) designated = token->substr(1, token->find(':') - 1);
        if (!token->isData()) continue;
        const KeyContext* context = chorale.keyContextAtLine(token->getLineNumber());
        REQUIRE(context);
        CHECK_EQ(context->key, designated);
        const std::string entry = context->key + " " + context->mode + " " + context->keyDeg;
        if (keys.empty() || keys.back() != entry) keys.push_back(entry);
    }
    CHECK_EQ(keys, (std::vector<std::string>{"e minor 1", "G major 3", "e minor 1", "b minor 5", "G major 3",
                                              "D major 7", "e minor 1"}));
}

TEST_CASE(key_context_reads_the_mode_of_the_key_designation) {
    std::istringstream score("**kern\n*f:dor\n4f\n*-\n");
    HumdrumChorale chorale(score, "dorian", false);
    const KeyContext* context = chorale.keyContextAtLine(3);
    REQUIRE(context);
    CHECK_EQ(context->key, std::string("f"));
    CHECK_EQ(context->mode, std::string("dorian"));
    CHECK_EQ(context->keyDeg, std::string("1"));
}

TEST_CASE(key_deg_is_reckoned_from_the_key_of_the_first_note) {
    std::istringstream score("**kern\n*e:phr\n*a:\n4a\n*E:\n4e\n*-\n");
    HumdrumChorale chorale(score, "phrygian", false);
    std::vector<std::string> keyDegs;
    for (hum::HTp token = chorale.spine("kern", 1); token; token = token->getNextToken()) {
        if (token->isData()) keyDegs.push_back(chorale.keyContextAtLine(token->getLineNumber())->keyDeg);
    }
    CHECK_EQ(keyDegs, (std::vector<std::string>{"1", "5"}));
}

TEST_CASE(key_context_is_the_undefined_key_where_the_key_is_undefined) {
    std::istringstream score("**kern\n*G:\n4g\n*?:\n4a\n*D:\n4d\n*-\n");
    HumdrumChorale chorale(score, "undefined", false);
    REQUIRE(chorale.keyContextAtLine(5));
    CHECK_EQ(chorale.keyContextAtLine(5)->key, std::string("?"));
    CHECK_EQ(chorale.keyContextAtLine(5)->mode, std::string(""));
    CHECK_EQ(chorale.keyContextAtLine(5)->keyDeg, std::string(""));
    REQUIRE(chorale.keyContextAtLine(7));
    CHECK_EQ(chorale.keyContextAtLine(7)->keyDeg, std::string("5"));
}

TEST_CASE(a_score_that_starts_with_an_undefined_key_has_no_degrees) {
    std::istringstream score("**kern\n*?:\n4g\n*D:\n4d\n*-\n");
    HumdrumChorale chorale(score, "undefined", false);
    const std::vector<choralesearch::KeyChange> changes = chorale.collectInfo().keyChanges;
    REQUIRE(changes.size() == 2u);
    CHECK_EQ(changes[0].keyContext.key, std::string("?"));
    CHECK_EQ(changes[1].keyContext.keyDeg, std::string(""));
    REQUIRE(chorale.keyContextAtLine(5));
    CHECK_EQ(chorale.keyContextAtLine(5)->keyDeg, std::string(""));
}

TEST_CASE(key_context_is_null_above_the_first_key_designation_and_out_of_range) {
    HumdrumChorale chorale(FIXTURE_CHORALE("chor039"));
    CHECK(chorale.keyContextAtLine(1) == nullptr);
    CHECK(chorale.keyContextAtLine(0) == nullptr);
    CHECK(chorale.keyContextAtLine(100000) == nullptr);
}

TEST_MAIN()

TEST_CASE(a_note_held_into_another_key_has_its_degree_there) {
    std::istringstream contents(
        "**kern\t**kern\t**kern\t**kern\n"
        "*g:\t*g:\t*g:\t*g:\n"
        "=1\t=1\t=1\t=1\n"
        "[2G\t2B-\t2d\t2gg\n"
        "*c:\t*c:\t*c:\t*c:\n"
        "2G]\t4Bn\t2d\t4gg\n"
        ".\t4c\t.\t4ff\n"
        "==\t==\t==\t==\n*-\t*-\t*-\t*-\n");
    HumdrumChorale chorale(contents, "held-into-a-key-test");
    CHECK_EQ(chorale.soundingDegreeAtLine(1, 4).value_or(""), std::string("1"));
    CHECK_EQ(chorale.soundingDegreeAtLine(1, 6).value_or(""), std::string("5"));
    CHECK_EQ(chorale.soundingDegreeAtLine(1, 7).value_or(""), std::string("5"));
    // The leading tone the alto strikes in the new key is read from **deg.
    CHECK_EQ(chorale.soundingDegreeAtLine(2, 6).value_or(""), std::string("7+"));
}
