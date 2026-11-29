#include "test_framework.hpp"

#include <algorithm>
#include <iterator>
#include <set>
#include <stdexcept>

#include "CorpusSearch.hpp"
#include "GroupMatchQueries.hpp"
#include "Grouping.hpp"
#include "GroupingJson.hpp"

using choralesearch::GroupQuery;
using choralesearch::CorpusSearch;
using choralesearch::GroupExample;
using choralesearch::Group;
using choralesearch::HumdrumChorale;
using choralesearch::Query;
using choralesearch::Result;

namespace {


// The last two notes of the soprano before and at every fermata, by their scale degrees, and
// below them the intervals to the bass at the same two notes.
GroupQuery cadenceGroupQuery() {
    return choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "deg",
            "voices": "soprano",
            "pattern": [{ "deg": "*" }, { "deg": "*", "fermata": true }]
        },
        "groupBy": [
            { "reads": [{ "feature": "deg" }] },
            { "reads": [{ "feature": "hint-14" }] }
        ]
    })"));
}

std::size_t sumOfGroupsBelow(const Group& group) {
    std::size_t sum = group.omittedMatchCount;
    for (const Group& groupBelow : group.groups) sum += groupBelow.matchCount;
    return sum;
}

} // namespace

TEST_CASE(group_corpus_counts_every_match_in_one_group_of_each_level) {
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, cadenceGroupQuery());
    REQUIRE(!root.groups.empty());
    CHECK_EQ(sumOfGroupsBelow(root), root.matchCount);
    for (const Group& group : root.groups) {
        CHECK_EQ(sumOfGroupsBelow(group), group.matchCount);
        REQUIRE(group.values.size() == 1u);
        CHECK_EQ(group.values[0].size(), std::size_t{2});
    }
    // The most frequent group first.
    for (std::size_t i = 1; i < root.groups.size(); ++i) CHECK(root.groups[i - 1].matchCount >= root.groups[i].matchCount);
}

TEST_CASE(intervals_are_read_without_their_quality_where_asked) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "mint",
            "voices": "soprano",
            "pattern": [{ "mint": "*", "fermata": true }]
        },
        "groupBy": [{ "reads": [{ "feature": "mint", "ignoreQuality": true }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    for (const Group& group : root.groups) {
        const std::string& interval = group.values[0][0];
        // A unison keeps its quality, every other interval is a direction and a number.
        if (interval != "P1") CHECK(interval.find_first_of("PMmAd") == std::string::npos);
    }
    CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
}

TEST_CASE(a_part_of_an_interval_is_read_on_its_own) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "mint",
            "voices": "soprano",
            "pattern": [{ "mint": "*" }, { "mint": "*", "fermata": true }]
        },
        "groupBy": [
            { "reads": [{ "feature": "mint.direction", "positions": [1] }] },
            { "reads": [{ "feature": "hint-14.number", "positions": [1] }] }
        ]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    REQUIRE(root.groups.size() >= 2u);
    const std::set<std::string> directions = {"+", "-", "none"};
    for (const Group& group : root.groups) {
        CHECK(directions.count(group.values[0][0]) == 1u);
        for (const Group& groupBelow : group.groups) CHECK(groupBelow.values[0][0].find_first_not_of("0123456789") == std::string::npos);
    }
    CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
}

TEST_CASE(a_variant_reads_every_interval_of_the_group_query_without_its_quality) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "mint",
            "voices": "soprano",
            "pattern": [{ "mint": "*" }, { "mint": "*", "fermata": true }]
        },
        "groupBy": [
            { "reads": [{ "feature": "mint" }] },
            { "reads": [{ "feature": "mint", "notesOfVoice": "bass" }] }
        ],
        "variants": { "ignoreQuality": { "ignoreQuality": true } }
    })"));
    REQUIRE(groupQuery.variants.size() == 1u);
    const GroupQuery variant = choralesearch::applyVariant(groupQuery, groupQuery.variants.front());
    CHECK(variant.variants.empty());
    for (const auto& level : variant.levels) {
        for (const auto& read : level.reads) CHECK(read.ignoreQuality);
    }
}

TEST_CASE(a_variant_adds_keys_to_a_position_of_the_pattern) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "kern", "voices": "bass", "hintReduceCompound": true, "pattern": [{ "kern": "*" }] },
        "groupBy": [{ "reads": [{ "feature": "hint-14" }] }],
        "variants": {
            "phraseStart": { "pattern": [{ "phrase": "start" }] },
            "phraseMiddle": { "pattern": [{ "!phrase": ["start", "end"] }] },
            "phraseEnd": { "pattern": [{ "phrase": "end" }] }
        }
    })"));
    REQUIRE(groupQuery.variants.size() == 3u);
    CorpusSearch search(FIXTURES_DIR);
    const Group all = choralesearch::groupMatchesInCorpus(search, groupQuery);
    std::size_t matches = 0;
    for (const auto& variant : groupQuery.variants) {
        const GroupQuery read = choralesearch::applyVariant(groupQuery, variant);
        CHECK(read.query.pattern[0].keys.count("kern") == 1u);
        const Group root = choralesearch::groupMatchesInCorpus(search, read);
        CHECK(root.matchCount > 0u);
        CHECK(root.matchCount < all.matchCount);
        CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
        matches += root.matchCount;
    }
    // Every note opens a phrase, ends one or stands in the middle of one.
    CHECK_EQ(matches, all.matchCount);
}

TEST_CASE(values_are_read_by_their_categories) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "kern", "voices": "bass", "hintReduceCompound": true, "pattern": [{ "kern": "*" }] },
        "groupBy": [{ "reads": [{ "feature": "hint-14", "categories": {
            "perfect": ["P1", "P5", "P8"],
            "imperfect": ["m3", "M3", "m6", "M6"],
            "dissonant": "remaining"
        } }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    std::set<std::string> classes;
    for (const Group& group : root.groups) {
        classes.insert(group.values[0][0]);
        // A class written one way only is that way, with its query.
        if (group.members.empty()) continue;
        CHECK(!group.query);
        std::size_t matches = 0;
        for (const auto& member : group.members) {
            matches += member.matchCount;
            const std::string& interval = member.values[0][0];
            if (group.values[0][0] == "perfect") CHECK(interval == "P1" || interval == "P5" || interval == "P8");
            if (group.values[0][0] == "imperfect") CHECK(interval.find_first_of("36") != std::string::npos);
        }
        CHECK_EQ(matches, group.matchCount);
    }
    CHECK(classes.count("perfect") == 1u);
    CHECK(classes.count("imperfect") == 1u);
    CHECK(classes.count("dissonant") == 1u);
    CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
}

TEST_CASE(a_value_in_no_category_stays_itself_without_a_remaining_one) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "kern", "voices": "bass", "hintReduceCompound": true, "pattern": [{ "kern": "*" }] },
        "groupBy": [{ "reads": [{ "feature": "hint-14", "categories": { "perfect": ["P1", "P5", "P8"] } }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    REQUIRE(root.groups.size() > 1u);
    CHECK(std::any_of(root.groups.begin(), root.groups.end(), [](const Group& group) { return group.label == "perfect"; }));
    CHECK(std::any_of(root.groups.begin(), root.groups.end(), [](const Group& group) { return group.label == "m3"; }));
}

TEST_CASE(a_voice_read_by_interval_classes_lists_how_each_group_is_written) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "mint",
            "voices": "soprano",
            "metweightSkipUnclassified": true,
            "pattern": [{ "mint": "*" }, { "mint": "*", "fermata": true }]
        },
        "groupBy": [{ "reads": [{ "feature": "mint", "notesOfVoice": "bass", "mintAllowIntervalComplementation": true }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    std::size_t written = 0;
    for (const Group& group : root.groups) {
        for (const std::string& interval : group.values[0]) {
            // No repeated note, and every interval within a fourth.
            CHECK(interval != "P1" && interval.find("P8") == std::string::npos);
            if (interval != choralesearch::kHeldNoteValue) CHECK(interval.back() >= '1' && interval.back() <= '4');
        }
        if (group.members.empty()) continue;
        ++written;
        CHECK(!group.query);
        // A lone member that reads like its group would say nothing.
        CHECK(group.members.size() > 1 || group.members.front().label != group.label);
        // Named after its most frequent spelling, without the ties.
        std::string spelling = group.members.front().label;
        for (auto tie = spelling.find("\u203F"); tie != std::string::npos; tie = spelling.find("\u203F")) spelling.erase(tie, std::string("\u203F").size());
        CHECK_EQ(group.label, spelling);
        std::size_t matches = 0;
        for (const auto& member : group.members) matches += member.matchCount;
        CHECK_EQ(matches, group.matchCount);
    }
    CHECK(written > 0u);
    CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
}

TEST_CASE(another_voice_is_read_by_the_scale_degree_it_sounds_at_each_position) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "deg",
            "voices": "soprano",
            "pattern": [{ "deg": "3" }, { "deg": "2" }, { "deg": "1" }]
        },
        "groupBy": [{ "reads": [{ "feature": "deg", "voice": "bass" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    REQUIRE(!root.groups.empty());
    for (const Group& group : root.groups) {
        REQUIRE(group.values.size() == 1u);
        CHECK_EQ(group.values[0].size(), std::size_t{3});
        // A note the bass holds is read too.
        for (const std::string& degree : group.values[0]) CHECK(!degree.empty());
        CHECK(group.query);
    }
    CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
}

TEST_CASE(another_voice_is_read_by_the_scale_degree_of_each_of_its_notes) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "kern",
            "voices": "soprano",
            "pattern": [{ "mint": "-M2" }, { "mint": "*", "fermata": true }]
        },
        "groupBy": [{ "reads": [{ "feature": "deg", "notesOfVoice": "bass" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    const auto label = [](const Group& group) { return group.label; };
    std::set<std::string> labels;
    std::transform(root.groups.begin(), root.groups.end(), std::inserter(labels, labels.end()), label);
    // The bass moves on while the soprano holds: chor001, measure 6.
    CHECK(labels.count("4 5 1") == 1u);
    // A note the bass holds into the match keeps its degree, and is a member of the group of the note struck.
    const auto heldNote = std::find_if(root.groups.begin(), root.groups.end(), [](const Group& group) {
        return std::any_of(group.members.begin(), group.members.end(), [](const auto& member) { return member.label.rfind("\u203F", 0) == 0; });
    });
    REQUIRE(heldNote != root.groups.end());
    CHECK(heldNote->label.find("\u203F") == std::string::npos);
    CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
}

TEST_CASE(a_held_note_of_a_voice_is_a_member_of_its_group) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "mint",
            "voices": "soprano",
            "metweightSkipUnclassified": true,
            "pattern": [{ "mint": "*" }, { "mint": "*", "fermata": true }]
        },
        "groupBy": [{ "reads": [{ "feature": "mint", "notesOfVoice": "bass" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    bool held = false;
    for (const Group& group : root.groups) {
        for (const std::string& interval : group.values[0]) CHECK(interval != choralesearch::kHeldNoteValue);
        CHECK(group.label.find("\u203F") == std::string::npos);
        for (const auto& member : group.members) {
            const auto& intervals = member.values[0];
            if (std::find(intervals.begin(), intervals.end(), choralesearch::kHeldNoteValue) != intervals.end()) {
                held = true;
                CHECK(member.label.find("\u203F") != std::string::npos);
                CHECK(!member.query);
            }
        }
    }
    CHECK(held);
    CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
}

TEST_CASE(a_duration_is_labelled_as_its_note) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "mint",
            "voices": "soprano",
            "durationAllowMergedNotes": true,
            "durationAllowSplitNotes": true,
            "pattern": [{ "duration": "4" }, { "mint": "*", "fermata": true }]
        },
        "groupBy": [{ "reads": [{ "feature": "mint", "positions": [1] }, { "feature": "duration", "positions": [0] }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    REQUIRE(!root.groups.empty());
    for (const Group& group : root.groups) {
        // The note before the interval into the note with the fermata: "\U0001D15F -M2".
        const std::string note = "\U0001D15F ";
        CHECK_EQ(group.label.substr(0, note.size()), note);
        CHECK_EQ(group.label.substr(note.size()), group.values[0][0]);
    }
}

TEST_CASE(a_group_shows_the_unornamented_example_first_then_one_for_each_set_of_ornamented_voices) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": {
            "feature": "mint",
            "voices": "soprano",
            "metweightSkipUnclassified": true,
            "pattern": [{ "mint": "*" }, { "mint": "*", "fermata": true }]
        },
        "groupBy": [{ "reads": [{ "feature": "mint", "notesOfVoice": "bass" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    for (const Group& group : root.groups) {
        REQUIRE(!group.examples.empty());
        std::set<std::vector<std::size_t>> ornamentations;
        std::set<std::pair<std::string, std::size_t>> passages;
        std::size_t ornamentedVoices = 0;
        for (const auto& example : group.examples) {
            CHECK(example.firstMeasure <= example.lastMeasure);
            CHECK(passages.emplace(example.choraleId, example.startLine).second);
            // A set of ornamented voices first shown after one with more voices would be out of order.
            if (ornamentations.insert(example.ornamentedVoices).second) {
                CHECK(ornamentedVoices <= example.ornamentedVoices.size());
                ornamentedVoices = example.ornamentedVoices.size();
            }
        }
    }
}

TEST_CASE(without_max_count_a_group_shows_one_example_for_each_group_or_member_below) {
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, cadenceGroupQuery());
    REQUIRE(root.groups.size() > 5u);
    CHECK_EQ(root.examples.size(), root.groups.size());
    for (const Group& group : root.groups) {
        if (!group.groups.empty()) {
            CHECK_EQ(group.examples.size(), group.groups.size());
        } else if (!group.members.empty()) {
            CHECK_EQ(group.examples.size(), group.members.size());
        } else {
            // One for each set of ornamented voices, no further chorales.
            std::set<std::vector<std::size_t>> ornamentations;
            for (const auto& example : group.examples) CHECK(ornamentations.insert(example.ornamentedVoices).second);
        }
    }
}

TEST_CASE(max_count_sets_how_many_examples_each_group_shows) {
    CorpusSearch search(FIXTURES_DIR);
    for (const std::size_t maxCount : {std::size_t{0}, std::size_t{2}}) {
        GroupQuery groupQuery = cadenceGroupQuery();
        groupQuery.examples.maxCount = maxCount;
        const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
        CHECK(root.examples.size() <= maxCount);
        for (const Group& group : root.groups) {
            CHECK(group.examples.size() <= maxCount);
            if (maxCount > 0) CHECK(!group.examples.empty());
        }
    }
}

TEST_CASE(a_group_with_groups_below_it_shows_an_example_of_each_of_the_most_frequent) {
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, cadenceGroupQuery());
    for (const Group& cantusFirmus : root.groups) {
        REQUIRE(!cantusFirmus.groups.empty());
        CHECK_EQ(cantusFirmus.examples.size(), std::min<std::size_t>(cantusFirmus.groups.size(), 5));
        for (std::size_t i = 0; i < cantusFirmus.examples.size(); ++i) {
            const GroupExample& example = cantusFirmus.examples[i];
            const Group& bass = cantusFirmus.groups[i];
            CHECK_EQ(example.choraleId, bass.examples.front().choraleId);
            CHECK_EQ(example.startLine, bass.examples.front().startLine);
            CHECK(!example.groupLabel.empty());
        }
    }
}

TEST_CASE(max_group_count_keeps_the_most_frequent_groups_and_counts_the_rest) {
    GroupQuery groupQuery = cadenceGroupQuery();
    groupQuery.levels.resize(1);
    groupQuery.levels[0].maxGroupCount = 2;
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    CHECK_EQ(root.groups.size(), std::size_t{2});
    CHECK(root.omittedMatchCount > 0u);
    CHECK_EQ(sumOfGroupsBelow(root), root.matchCount);
}

TEST_MAIN()

TEST_CASE(key_regions_are_grouped_by_the_degree_and_the_mode_of_their_key) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "key", "pattern": [{ "keyChange": true }] },
        "groupBy": [{ "reads": [{ "feature": "keyDeg" }, { "feature": "mode" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    const auto dominant = std::find_if(root.groups.begin(), root.groups.end(), [](const Group& group) {
        return group.values == choralesearch::LevelValues{{"5"}, {"major"}};
    });
    REQUIRE(dominant != root.groups.end());
    CHECK_EQ(dominant->label, std::string("V"));
    CHECK_EQ(dominant->matchCount, std::size_t{4});
}

TEST_CASE(keys_read_by_degree_and_mode_are_labelled_as_roman_numerals_from_one_to_the_next) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "key", "pattern": [{}, { "keyChange": true }] },
        "groupBy": [{ "reads": [{ "feature": "keyDeg" }, { "feature": "mode" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    const auto labelOf = [&](const choralesearch::LevelValues& values) {
        const auto group = std::find_if(root.groups.begin(), root.groups.end(), [&](const Group& group) { return group.values == values; });
        return group == root.groups.end() ? std::string() : group->label;
    };
    // A key with a minor third is written small.
    CHECK_EQ(labelOf({{"1", "6"}, {"major", "minor"}}), std::string("I → vi"));
    CHECK_EQ(labelOf({{"5", "1"}, {"major", "major"}}), std::string("V → I"));
}

TEST_CASE(the_example_of_a_key_region_shows_the_whole_region) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "key", "choraleFilter": { "ids": 1 }, "pattern": [{ "keyChange": true, "keyDeg": "1" }] },
        "groupBy": [{ "reads": [{ "feature": "key" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    REQUIRE(!root.groups.empty());
    REQUIRE(!root.groups.front().examples.empty());
    // chor001 returns to G major on line 80 and leaves it on line 89.
    CHECK_EQ(root.groups.front().examples.front().startLine, std::size_t{80});
    CHECK_EQ(root.groups.front().examples.front().endLine, std::size_t{88});
}

TEST_CASE(a_chord_is_read_by_its_figures_or_by_their_numbers) {
    const auto mostFrequentChord = [](const char* feature) {
        const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(std::string(R"({
            "query": { "feature": "deg", "voices": "bass", "pattern": [{ "deg": "7", "keyChange": true }] },
            "groupBy": [{ "reads": [{ "feature": ")") + feature + "\" }] }]}"));
        CorpusSearch search(FIXTURES_DIR);
        const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
        return root.groups.empty() ? std::string() : root.groups.front().label;
    };
    CHECK_EQ(mostFrequentChord("fb"), std::string("m6 m3"));
    CHECK_EQ(mostFrequentChord("fb.numbers"), std::string("6 3"));
}

TEST_CASE(a_level_is_labelled_by_its_reads_or_by_its_positions) {
    const auto labelOfFromTonicToDominant = [](const std::string& labelGrouping) {
        const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
            "query": { "feature": "key", "pattern": [{}, { "keyChange": true }] },
            "groupBy": [{ "reads": [{ "feature": "keyDeg" }, { "feature": "mode" }])" + labelGrouping + "}]}"));
        CorpusSearch search(FIXTURES_DIR);
        const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
        const auto group = std::find_if(root.groups.begin(), root.groups.end(), [](const Group& group) {
            return group.values == choralesearch::LevelValues{{"1", "5"}, {"major", "major"}};
        });
        return group == root.groups.end() ? std::string() : group->label;
    };
    CHECK_EQ(labelOfFromTonicToDominant(R"(, "labelGrouping": "read")"), std::string("1 5 · major major"));
    CHECK_EQ(labelOfFromTonicToDominant(R"(, "labelGrouping": "position")"), std::string("1:major → 5:major"));
    CHECK_EQ(labelOfFromTonicToDominant(R"(, "labelGrouping": "auto")"), std::string("I → V"));
    CHECK_EQ(labelOfFromTonicToDominant(""), std::string("I → V"));

    // Only a step from key to key is an arrow.
    const GroupQuery chords = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "deg", "voices": "bass", "pattern": [{ "deg": "7" }, { "deg": "1", "fermata": true }] },
        "groupBy": [{ "reads": [{ "feature": "deg" }, { "feature": "fb.numbers" }], "labelGrouping": "position" }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, chords);
    REQUIRE(!root.groups.empty());
    CHECK_EQ(root.groups.front().label, std::string("7:6 5 3 · 1:5 3"));
}

TEST_CASE(the_chords_of_a_read_are_set_apart_by_a_comma) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "deg", "voices": "bass", "pattern": [{ "deg": "7" }, { "deg": "1", "fermata": true }] },
        "groupBy": [{ "reads": [{ "feature": "deg" }, { "feature": "fb.numbers" }] }]
    })"));
    CorpusSearch search(FIXTURES_DIR);
    const Group root = choralesearch::groupMatchesInCorpus(search, groupQuery);
    REQUIRE(!root.groups.empty());
    CHECK_EQ(root.groups.front().label, std::string("7 1 · 6 5 3, 5 3"));
}

TEST_CASE(a_variant_adds_fields_to_the_chorale_filter_of_the_query) {
    const GroupQuery groupQuery = choralesearch::groupQueryFromJson(nlohmann::json::parse(R"({
        "query": { "feature": "key", "choraleFilter": { "meter": "4/4" }, "pattern": [{ "key": "*" }] },
        "groupBy": [{ "reads": [{ "feature": "keyDeg" }, { "feature": "mode" }] }],
        "variants": {
            "major": { "choraleFilter": { "startMode": "major" } },
            "notMajor": { "choraleFilter": { "startMode": ["minor", "dorian", "phrygian", "lydian", "mixolydian", "locrian"] } }
        }
    })"));
    REQUIRE(groupQuery.variants.size() == 2u);
    CorpusSearch search(FIXTURES_DIR);
    const Group all = choralesearch::groupMatchesInCorpus(search, groupQuery);
    std::size_t matches = 0;
    for (const auto& variant : groupQuery.variants) {
        const Group root = choralesearch::groupMatchesInCorpus(search, choralesearch::applyVariant(groupQuery, variant));
        CHECK(root.matchCount > 0u);
        CHECK(choralesearch::verifyGroupMatchQueries(search, root).empty());
        matches += root.matchCount;
    }
    // The filter of the query stays, so the chorales of both variants are those of the query.
    CHECK_EQ(matches, all.matchCount);
}
