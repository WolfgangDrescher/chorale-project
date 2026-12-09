#include "test_framework.hpp"

#include "JsonIO.hpp"

using choralesearch::queryArrayFromJson;
using choralesearch::queryFromJson;
using choralesearch::PatternValue;
using choralesearch::NoteSection;
using choralesearch::Result;
using choralesearch::Query;
using choralesearch::resultsToJson;
using choralesearch::resultToJson;
using choralesearch::ComparisonOperator;
using choralesearch::resultsGroupedByChoraleToJson;
using nlohmann::json;

TEST_CASE(query_from_json_parses_minimal_query) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}]})"));
    CHECK_EQ(q.feature, std::string("deg"));
    CHECK_EQ(q.voices, std::string("all")); // default when omitted
    REQUIRE(q.pattern.size() == 1u);
    REQUIRE(q.pattern[0].keys.count("deg") == 1u);
    CHECK_EQ(q.pattern[0].keys["deg"], (std::vector<choralesearch::PatternValue>{"1"}));
    CHECK(!q.limit.has_value());
    CHECK(!q.mintStartAtPreviousToken); // default when omitted
}

TEST_CASE(query_from_json_reads_another_voice_at_a_position_and_writes_it_back_as_written) {
    const json written = json::parse(R"({"feature":"deg","voices":"soprano","pattern":[{"deg":"3","@1":{"deg":"5","!attack":"true"}}]})");
    Query q = queryFromJson(written);
    CHECK_EQ(q.pattern[0].keys.at("@1:deg"), (std::vector<PatternValue>{"5"}));
    CHECK_EQ(q.pattern[0].keys.at("@1:!attack"), (std::vector<PatternValue>{"true"}));
    CHECK_EQ(choralesearch::queryToJson(q)["pattern"], written["pattern"]);
}

TEST_CASE(query_from_json_rejects_another_voice_it_cannot_check) {
    const auto parse = [](const char* position) {
        return queryFromJson(json::parse(std::string(R"({"feature":"deg","pattern":[)") + position + "]}"));
    };
    CHECK_THROWS(parse(R"({"@5": {"deg": "1"}})"));
    CHECK_THROWS(parse(R"({"@1": {}})"));
    CHECK_THROWS(parse(R"({"@1": {"mint": "+2"}})"));
    CHECK_THROWS(parse(R"({"@1:deg": "1"})"));
    CHECK_NOTHROW(parse(R"({"@1": {"kern.pitch": {"operator": "lt", "value": "c"}, "fermata": true}})"));
    CHECK_NOTHROW(parse(R"({"@1": {"metweight": ["s", "hs"], "attack": true}})"));
    CHECK_THROWS(parse(R"({"@1": {"metweight": "x"}})"));
    CHECK_THROWS(parse(R"({"@1": {"deg": "9"}})"));
    CHECK_THROWS(parse(R"({"@1": {"duration": "@2"}})"));
}

TEST_CASE(query_from_json_keeps_the_own_value_of_another_voice_over_every_position) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","everyPosition":{"@1":{"deg":"1"}},"pattern":[{"@1":{"!deg":"1"}},{"deg":"2"}]})"));
    CHECK(!q.pattern[0].keys.count("@1:deg"));
    CHECK(q.pattern[1].keys.count("@1:deg"));
}

TEST_CASE(query_from_json_reads_the_key_a_note_is_in) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"3+","mode":"minor","!key":["e","b"],"keyDeg":"5"}]})"));
    CHECK_EQ(q.pattern[0].keys.at("mode"), (std::vector<PatternValue>{"minor"}));
    CHECK_EQ(q.pattern[0].keys.at("!key"), (std::vector<PatternValue>{"e", "b"}));
    CHECK_EQ(q.pattern[0].keys.at("keyDeg"), (std::vector<PatternValue>{"5"}));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"mode":"blues"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"key":"H"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"keyDeg":"r"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"keyDeg":{"operator":"gt","value":"3"}}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"mode","pattern":[{"mode":"minor"}]})")));
}

TEST_CASE(query_from_json_reads_a_pattern_driven_by_key) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"key","pattern":[{"keyChange":true,"duration":{"operator":"gt","value":"1"},"fermata":true}]})"));
    CHECK_EQ(q.pattern[0].keys.at("keyChange"), (std::vector<PatternValue>{"true"}));
    CHECK(q.pattern[0].keys.at("duration")[0].hasComparisonOperator());
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"key","pattern":[{"deg":"1"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"key","pattern":[{"duration":"@2"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"key","pattern":[{"key":"*"}],"metweightSkipUnclassified":true})")));
}

TEST_CASE(query_from_json_reads_key_split_at_phrases_only_for_key) {
    Query q = queryFromJson(json::parse(R"({"feature":"key","pattern":[{"key":"*"}],"keySplitAtPhrases":true})"));
    CHECK(q.keySplitAtPhrases);
    CHECK_EQ(queryToJson(q).at("keySplitAtPhrases"), json(true));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}],"keySplitAtPhrases":true})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"key","pattern":[{"key":"*"}],"keySplitAtPhrases":"yes"})")));
}

TEST_CASE(query_from_json_adds_every_position_to_each_position_without_the_key) {
    Query q = queryFromJson(json::parse(R"({
        "feature": "deg",
        "everyPosition": { "mode": "minor", "fermata": false },
        "pattern": [{ "deg": "2" }, { "deg": "1", "fermata": true }, { "deg": "5", "!mode": "minor" }]
    })"));
    REQUIRE(q.pattern.size() == 3u);
    CHECK_EQ(q.pattern[0].keys.at("mode"), (std::vector<PatternValue>{"minor"}));
    CHECK_EQ(q.pattern[0].keys.at("fermata"), (std::vector<PatternValue>{"false"}));
    CHECK_EQ(q.pattern[1].keys.at("mode"), (std::vector<PatternValue>{"minor"}));
    CHECK_EQ(q.pattern[1].keys.at("fermata"), (std::vector<PatternValue>{"true"})); // the position's own value
    CHECK(!q.pattern[2].keys.count("mode")); // "!mode" is the same key
    CHECK_EQ(q.pattern[2].keys.at("!mode"), (std::vector<PatternValue>{"minor"}));
    CHECK_EQ(q.pattern[2].keys.size(), std::size_t{3});
}

TEST_CASE(query_from_json_keeps_every_position_out_of_what_must_not_come) {
    Query q = queryFromJson(json::parse(R"({
        "feature": "deg",
        "everyPosition": { "fermata": false },
        "pattern": [{ "deg": "7" }, { "repeat": 0, "deg": "1" }]
    })"));
    CHECK(q.pattern[0].keys.count("fermata"));
    CHECK_EQ(q.pattern[1].keys.size(), std::size_t{1});
}

TEST_CASE(query_from_json_applies_every_position_of_a_group_to_the_group_only) {
    Query q = queryFromJson(json::parse(R"({
        "feature": "deg",
        "everyPosition": { "mode": "major" },
        "pattern": [{ "deg": "1" }],
        "simultaneousWith": [{ "feature": "deg", "voices": "bass", "everyPosition": { "keyDeg": "5" }, "pattern": [{ "deg": "1" }] }]
    })"));
    CHECK_EQ(q.pattern[0].keys.at("mode"), (std::vector<PatternValue>{"major"}));
    REQUIRE(q.simultaneousWith.size() == 1u);
    CHECK_EQ(q.simultaneousWith[0].pattern[0].keys.at("keyDeg"), (std::vector<PatternValue>{"5"}));
    CHECK(!q.simultaneousWith[0].pattern[0].keys.count("mode"));
}

TEST_CASE(query_from_json_rejects_an_every_position_it_cannot_read) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}],"everyPosition":[{"mode":"minor"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}],"everyPosition":{"tonality":"minor"}})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}],"everyPosition":{"mode":"blues"}})")));
    try {
        queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}],"everyPosition":{"key":"H"}})"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("'everyPosition[key]'") != std::string::npos);
    }
}

TEST_CASE(query_from_json_reads_voices_and_limit) {
    Query q = queryFromJson(json::parse(R"({"feature":"mint","voices":"1234","pattern":[{"mint":"+2"}],"limit":5})"));
    CHECK_EQ(q.voices, std::string("1234"));
    REQUIRE(q.limit.has_value());
    CHECK_EQ(*q.limit, 5u);
}

TEST_CASE(query_from_json_reads_mint_start_at_previous_token) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-M2"}],"mintStartAtPreviousToken":true})"));
    CHECK(q.mintStartAtPreviousToken);
}

TEST_CASE(query_from_json_accepts_mint_start_at_previous_token_for_any_driving_feature) {
    CHECK(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"mintStartAtPreviousToken":true})")).mintStartAtPreviousToken);
    CHECK(queryFromJson(json::parse(
        R"({"feature":"hint-14","pattern":[{"hint-14":"3"}],"mintStartAtPreviousToken":true})")).mintStartAtPreviousToken);
}

TEST_CASE(query_from_json_accepts_mint_start_at_previous_token_set_to_false_for_any_feature) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"mintStartAtPreviousToken":false})"));
    CHECK(!q.mintStartAtPreviousToken);
}

TEST_CASE(query_from_json_accepts_mint_start_at_previous_token_for_a_non_mint_simultaneous_group) {
    CHECK_NOTHROW(queryFromJson(json::parse(R"({
        "feature":"mint",
        "pattern":[{"mint":"-2"}],
        "simultaneousWith":[{
            "feature":"kern",
            "pattern":[{"kern":"G"}],
            "mintStartAtPreviousToken":true
        }]
    })")));
}

TEST_CASE(query_from_json_reads_mint_allow_interval_complementation_array) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":["4","5"]})"));
    CHECK_EQ(q.mintAllowIntervalComplementation, (std::vector<std::string>{"4", "5"}));
}

TEST_CASE(query_from_json_reads_a_single_mint_allow_interval_complementation_value) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":"5"})"));
    CHECK_EQ(q.mintAllowIntervalComplementation, (std::vector<std::string>{"5"}));
}

TEST_CASE(query_from_json_reads_mint_allow_interval_complementation_written_as_numbers) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":[4,5]})"));
    CHECK_EQ(q.mintAllowIntervalComplementation, (std::vector<std::string>{"4", "5"}));

    Query bare = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":5})"));
    CHECK_EQ(bare.mintAllowIntervalComplementation, (std::vector<std::string>{"5"}));
}

TEST_CASE(query_from_json_reads_the_mint_allow_interval_complementation_wildcard) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":["*"]})"));
    CHECK_EQ(q.mintAllowIntervalComplementation, (std::vector<std::string>{"*"}));

    Query q2 = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":"*"})"));
    CHECK_EQ(q2.mintAllowIntervalComplementation, (std::vector<std::string>{"*"}));
}

TEST_CASE(query_from_json_defaults_mint_allow_interval_complementation_to_empty) {
    Query q = queryFromJson(json::parse(R"({"feature":"mint","pattern":[{"mint":"-5"}]})"));
    CHECK(q.mintAllowIntervalComplementation.empty());
}

TEST_CASE(query_from_json_reads_simultaneous_with_group_mint_allow_interval_complementation_override) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{
            "feature":"mint",
            "pattern":[{"mint":"-5"}],
            "mintAllowIntervalComplementation":["5"]
        }]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    REQUIRE(q.simultaneousWith[0].mintAllowIntervalComplementation.has_value());
    CHECK_EQ(*q.simultaneousWith[0].mintAllowIntervalComplementation, (std::vector<std::string>{"5"}));
}

TEST_CASE(query_from_json_reads_fb_compare_exact_chord) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"fb","pattern":[{"fb":"6 3"}],"fbCompareExactChord":true})"));
    CHECK(q.fbCompareExactChord);
}

TEST_CASE(query_from_json_reads_kern_ignore_octave) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"kernIgnoreOctave":true})"));
    CHECK(q.kernIgnoreOctave);
}

TEST_CASE(query_from_json_defaults_kern_ignore_octave_to_false) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}]})"));
    CHECK(!q.kernIgnoreOctave);
}

TEST_CASE(query_from_json_reads_hint_reduce_compound) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"hint-14","pattern":[{"hint-14":"3"}],"hintReduceCompound":true})"));
    CHECK(q.hintReduceCompound);
}

TEST_CASE(query_from_json_defaults_hint_reduce_compound_to_false) {
    Query q = queryFromJson(json::parse(R"({"feature":"hint-14","pattern":[{"hint-14":"3"}]})"));
    CHECK(!q.hintReduceCompound);
}

TEST_CASE(query_from_json_reads_duration_allow_split_notes) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"duration":"2"}],"durationAllowSplitNotes":true})"));
    CHECK(q.durationAllowSplitNotes);
}

TEST_CASE(query_from_json_defaults_duration_allow_split_notes_to_false) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"duration":"2"}]})"));
    CHECK(!q.durationAllowSplitNotes);
}

TEST_CASE(query_from_json_reads_duration_allow_merged_notes) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"duration":"4"}],"durationAllowMergedNotes":true})"));
    CHECK(q.durationAllowMergedNotes);
}

TEST_CASE(query_from_json_defaults_duration_allow_merged_notes_to_false) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"duration":"4"}]})"));
    CHECK(!q.durationAllowMergedNotes);
}

TEST_CASE(query_from_json_reads_metweight_skip_unclassified) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"duration":"4"}],"metweightSkipUnclassified":true})"));
    CHECK(q.metweightSkipUnclassified);
}

TEST_CASE(query_from_json_defaults_metweight_skip_unclassified_to_false) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"duration":"4"}]})"));
    CHECK(!q.metweightSkipUnclassified);
}

TEST_CASE(query_from_json_reads_regola_tags_and_writes_them_back) {
    const json written = json::parse(
        R"({"feature":"kern","voices":"234","pattern":[{"regolaChordTone":"false"}],"regolaTags":["core","leap","!enriched"]})");
    Query q = queryFromJson(written);
    CHECK(q.regolaTags == (std::vector<std::string>{"core", "leap", "!enriched"}));
    CHECK_EQ(choralesearch::queryToJson(q)["regolaTags"], written["regolaTags"]);
    CHECK(!choralesearch::queryToJson(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"*"}]})"))).contains("regolaTags"));
}

TEST_CASE(query_from_json_rejects_regola_tags_no_chord_has_and_an_empty_list) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"*"}],"regolaTags":["green"]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"*"}],"regolaTags":[]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"*"}],"regolaTags":"core"})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"regolaChordTone":"yes"}]})")));
}

TEST_CASE(query_from_json_reads_simultaneous_with_group_regola_tags_override) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{"feature":"kern","pattern":[{"regolaChordTone":"true"}],"regolaTags":["extended"]}]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    CHECK(q.simultaneousWith[0].regolaTags == std::optional<std::vector<std::string>>({"extended"}));
}

TEST_CASE(query_from_json_reads_simultaneous_with_group_metweight_skip_unclassified_override) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{
            "feature":"kern",
            "pattern":[{"duration":"4"}],
            "metweightSkipUnclassified":true
        }]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    REQUIRE(q.simultaneousWith[0].metweightSkipUnclassified.has_value());
    CHECK(*q.simultaneousWith[0].metweightSkipUnclassified);
}

TEST_CASE(query_from_json_reads_simultaneous_with_group_duration_allow_merged_notes_override) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{
            "feature":"kern",
            "pattern":[{"duration":"4"}],
            "durationAllowMergedNotes":true
        }]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    REQUIRE(q.simultaneousWith[0].durationAllowMergedNotes.has_value());
    CHECK(*q.simultaneousWith[0].durationAllowMergedNotes);
}

TEST_CASE(query_from_json_reads_simultaneous_with_group_duration_allow_split_notes_override) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{
            "feature":"kern",
            "pattern":[{"duration":"2"}],
            "durationAllowSplitNotes":true
        }]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    REQUIRE(q.simultaneousWith[0].durationAllowSplitNotes.has_value());
    CHECK(*q.simultaneousWith[0].durationAllowSplitNotes);
}

TEST_CASE(query_from_json_reads_simultaneous_with_group_hint_reduce_compound_override) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{
            "feature":"hint-14",
            "pattern":[{"hint-14":"3"}],
            "hintReduceCompound":true
        }]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    REQUIRE(q.simultaneousWith[0].hintReduceCompound.has_value());
    CHECK(*q.simultaneousWith[0].hintReduceCompound);
}

TEST_CASE(query_from_json_defaults_simultaneous_alignment_to_start) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}]})"));
    CHECK_EQ(q.simultaneousAlignment, std::string("start"));
}

TEST_CASE(query_from_json_reads_simultaneous_alignment) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"simultaneousAlignment":"end"})"));
    CHECK_EQ(q.simultaneousAlignment, std::string("end"));
}

TEST_CASE(query_from_json_accepts_start_end_as_simultaneous_alignment) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"simultaneousAlignment":"start-end"})"));
    CHECK_EQ(q.simultaneousAlignment, std::string("start-end"));
}

TEST_CASE(query_from_json_rejects_unknown_simultaneous_alignment) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"simultaneousAlignment":"middle"})")));
}

TEST_CASE(query_from_json_defaults_simultaneous_with_to_empty) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}]})"));
    CHECK(q.simultaneousWith.empty());
}

TEST_CASE(query_from_json_reads_a_minimal_simultaneous_with_group) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{"feature":"kern","pattern":[{"fermata":true}]}]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    const auto& group = q.simultaneousWith[0];
    CHECK_EQ(group.feature, std::string("kern"));
    CHECK_EQ(group.voices, std::string("all")); // default when omitted
    REQUIRE(group.pattern.size() == 1u);

    // nullopt everywhere: a group with no options of its own inherits the query's.
    CHECK(!group.mintStartAtPreviousToken.has_value());
    CHECK(!group.mintAllowIntervalComplementation.has_value());
    CHECK(!group.fbCompareExactChord.has_value());
    CHECK(!group.kernIgnoreOctave.has_value());
    CHECK(!group.simultaneousAlignment.has_value());
}

TEST_CASE(query_from_json_reads_simultaneous_with_group_options_as_overrides) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{
            "feature":"mint",
            "voices":"bass",
            "pattern":[{"mint":"-2"}],
            "mintStartAtPreviousToken":true,
            "fbCompareExactChord":true,
            "kernIgnoreOctave":true,
            "simultaneousAlignment":"end"
        }]
    })"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    const auto& group = q.simultaneousWith[0];
    CHECK_EQ(group.voices, std::string("bass"));
    REQUIRE(group.mintStartAtPreviousToken.has_value());
    CHECK(*group.mintStartAtPreviousToken);
    REQUIRE(group.fbCompareExactChord.has_value());
    CHECK(*group.fbCompareExactChord);
    REQUIRE(group.kernIgnoreOctave.has_value());
    CHECK(*group.kernIgnoreOctave);
    REQUIRE(group.simultaneousAlignment.has_value());
    CHECK_EQ(*group.simultaneousAlignment, std::string("end"));
}

TEST_CASE(query_from_json_reads_several_simultaneous_with_groups_in_order) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[
            {"feature":"kern","voices":"bass","pattern":[{"fermata":true}]},
            {"feature":"kern","voices":"tenor","pattern":[{"fermata":true}]}
        ]
    })"));
    REQUIRE(q.simultaneousWith.size() == 2u);
    CHECK_EQ(q.simultaneousWith[0].voices, std::string("bass"));
    CHECK_EQ(q.simultaneousWith[1].voices, std::string("tenor"));
}

TEST_CASE(query_from_json_rejects_non_array_simultaneous_with) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"simultaneousWith":"nope"})")));
}

TEST_CASE(query_from_json_rejects_non_object_simultaneous_with_entry) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"simultaneousWith":["nope"]})")));
}

TEST_CASE(query_from_json_rejects_simultaneous_with_entry_missing_feature) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"simultaneousWith":[{"pattern":[{"fermata":true}]}]})")));
}

TEST_CASE(query_from_json_rejects_simultaneous_with_entry_missing_pattern) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"simultaneousWith":[{"feature":"kern"}]})")));
}

TEST_CASE(query_from_json_error_message_references_the_failing_simultaneous_with_index) {
    try {
        queryFromJson(json::parse(R"({
            "feature":"kern",
            "pattern":[{"kern":"G"}],
            "simultaneousWith":[
                {"feature":"kern","pattern":[{"fermata":true}]},
                {"feature":"kern"}
            ]
        })"));
        REQUIRE(false); // must throw
    } catch (const std::invalid_argument& e) {
        std::string msg = e.what();
        CHECK(msg.find("simultaneousWith[1]") != std::string::npos);
    }
}

TEST_CASE(query_from_json_reads_an_optional_id) {
    Query q = queryFromJson(json::parse(R"({"id":"my-id","feature":"kern","pattern":[{"kern":"G"}]})"));
    REQUIRE(q.id.has_value());
    CHECK_EQ(*q.id, std::string("my-id"));
}

TEST_CASE(query_from_json_defaults_id_to_nullopt) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}]})"));
    CHECK(!q.id.has_value());
}

TEST_CASE(query_from_json_rejects_non_string_id) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"id":5,"feature":"kern","pattern":[{"kern":"G"}]})")));
}

TEST_CASE(query_array_from_json_parses_each_element) {
    auto queries = queryArrayFromJson(json::parse(R"([
        {"feature":"kern","pattern":[{"kern":"G"}]},
        {"id":"second","feature":"deg","pattern":[{"deg":"1"}]}
    ])"));
    REQUIRE(queries.size() == 2u);
    CHECK_EQ(queries[0].feature, std::string("kern"));
    CHECK(!queries[0].id.has_value());
    CHECK_EQ(queries[1].feature, std::string("deg"));
    REQUIRE(queries[1].id.has_value());
    CHECK_EQ(*queries[1].id, std::string("second"));
}

TEST_CASE(query_array_from_json_rejects_a_plain_object) {
    CHECK_THROWS(queryArrayFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}]})")));
}

TEST_CASE(query_array_from_json_rejects_an_empty_array) {
    CHECK_THROWS(queryArrayFromJson(json::parse("[]")));
}

TEST_CASE(query_array_from_json_error_message_references_the_failing_element_index) {
    try {
        queryArrayFromJson(json::parse(R"([
            {"feature":"kern","pattern":[{"kern":"G"}]},
            {"feature":"kern"}
        ])"));
        REQUIRE(false); // must throw
    } catch (const std::invalid_argument& e) {
        std::string msg = e.what();
        CHECK(msg.find("queries[1]") != std::string::npos);
    }
}

TEST_CASE(result_to_json_omits_query_id_when_not_set) {
    Result r;
    r.choraleId = "chor029";
    json j = resultToJson(r);
    CHECK(!j.contains("queryId"));
}

TEST_CASE(result_to_json_includes_query_id_when_set) {
    Result r;
    r.choraleId = "chor029";
    r.queryId = "my-id";
    json j = resultToJson(r);
    REQUIRE(j.contains("queryId"));
    CHECK_EQ(j.at("queryId").get<std::string>(), std::string("my-id"));
}

TEST_CASE(query_from_json_accepts_a_set_of_voice_pairs_and_the_voices_of_the_pair) {
    Query q = queryFromJson(json::parse(R"({
        "feature": "hint-**", "voices": "@upper",
        "pattern": [{"hint-@pair": "P5", "hint-*4": "M3"}],
        "simultaneousWith": [{"feature": "mint", "voices": "@lower", "pattern": [{"mint": "+", "!hint-@pair": "P8"}]}]
    })"));
    CHECK_EQ(q.feature, std::string("hint-**"));
    CHECK_EQ(q.voices, std::string("@upper"));
    REQUIRE(q.simultaneousWith.size() == 1u);
    CHECK_EQ(q.simultaneousWith[0].voices, std::string("@lower"));
}

TEST_CASE(query_from_json_rejects_the_voices_and_the_interval_of_a_pair_without_a_set_of_voice_pairs) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature": "hint-14", "voices": "@upper", "pattern": [{"hint-14": "P5"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature": "mint", "pattern": [{"mint": "+"}],
        "simultaneousWith": [{"feature": "mint", "voices": "@lower", "pattern": [{"mint": "+"}]}]
    })")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature": "hint-14", "pattern": [{"hint-@pair": "P5"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature": "kern", "pattern": [{"kern": "*"}],
        "simultaneousWith": [{"feature": "kern", "pattern": [{"!hint-@pair": "P5"}]}]
    })")));
}

TEST_CASE(query_from_json_accepts_a_set_of_voice_pairs_with_a_pair_only_as_driving_feature) {
    for (const char* feature : {"hint-**", "hint-1*", "hint-2*", "hint-*2", "hint-*4"}) {
        Query q = queryFromJson(json::parse(std::string(R"({"feature": ")") + feature + R"(", "voices": "@upper", "pattern": [{"hint-@pair": "P5"}]})"));
        CHECK_EQ(q.feature, std::string(feature));
    }
    // The soprano is never the lower voice of a pair, nor the bass the upper one.
    for (const char* feature : {"hint-4*", "hint-*1"}) {
        CHECK_THROWS(queryFromJson(json::parse(std::string(R"({"feature": ")") + feature + R"(", "pattern": [{"hint-@pair": "P5"}]})")));
    }
}

TEST_CASE(query_from_json_rejects_a_set_of_voice_pairs_in_a_simultaneous_group) {
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature": "mint", "pattern": [{"mint": "+"}],
        "simultaneousWith": [{"feature": "hint-**", "pattern": [{"hint-**": "P5"}]}]
    })")));
}

TEST_CASE(query_from_json_reads_a_query_over_voice_pairs_with_all_voices_or_the_voices_of_the_pair_only) {
    for (const char* voices : {"all", "ALL", "1234", "@upper", "@lower,@upper", " @lower , @upper "}) {
        CHECK_EQ(queryFromJson(json::parse(std::string(R"({"feature": "hint-**", "voices": ")") + voices +
                                           R"(", "pattern": [{"hint-@pair": "P5"}]})")).voices,
                 std::string(voices));
    }
    for (const char* voices : {"4", "soprano", "124", "@lower,4"}) {
        CHECK_THROWS(queryFromJson(json::parse(std::string(R"({"feature": "hint-**", "voices": ")") + voices +
                                               R"(", "pattern": [{"hint-@pair": "P5"}]})")));
    }
    // A group of such a query may read a voice of its own.
    CHECK_NOTHROW(queryFromJson(json::parse(R"({
        "feature": "hint-**", "voices": "@upper", "pattern": [{"hint-@pair": "P5"}],
        "simultaneousWith": [{"feature": "kern", "voices": "bass", "pattern": [{"kern": "*"}]}]
    })")));
}

TEST_CASE(query_from_json_rejects_a_position_that_names_the_pair_searched_twice) {
    // hint-@pair and one of the pairs of the set, also negated, in the query and in a group.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature": "hint-**", "pattern": [{"hint-@pair": "P5", "hint-24": "P8"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature": "hint-*4", "pattern": [{"!hint-@pair": "P5", "!hint-14": "P8"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature": "hint-**", "pattern": [{"hint-@pair": "P5"}],
        "simultaneousWith": [{"feature": "mint", "voices": "@lower", "pattern": [{"hint-@pair": "P5", "hint-12": "P5"}]}]
    })")));
    // Once negated and once not, a pair the set does not have, another set, or the pair in another position, are fine.
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature": "hint-**", "pattern": [{"hint-@pair": "P5", "!hint-24": "P8"}]})")));
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature": "hint-*4", "pattern": [{"hint-@pair": "P5", "hint-12": "P8"}]})")));
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature": "hint-*4", "pattern": [{"hint-@pair": "P5", "hint-*4": "P8"}]})")));
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature": "hint-**", "pattern": [{"hint-@pair": "P5"}, {"hint-24": "P8"}]})")));
}

TEST_CASE(result_to_json_lists_the_linked_sections_only_when_there_are_some) {
    Result r;
    r.choraleId = "chor029";
    r.startLineNumber = 25;
    CHECK(!resultToJson(r).contains("linkedSections"));
    CHECK_EQ(resultToJson(r).at("startLine").get<std::size_t>(), std::size_t{25});

    NoteSection section;
    section.feature = "hint-24";
    section.voice = 4;
    section.startLineNumber = 25;
    section.endLineNumber = 26;
    section.startPosition = "5";
    section.endPosition = "5+1/2";
    r.linkedSections = {section};
    json j = resultToJson(r);
    REQUIRE(j.contains("linkedSections"));
    REQUIRE(j.at("linkedSections").size() == 1u);
    const json& linked = j.at("linkedSections")[0];
    CHECK_EQ(linked.at("feature").get<std::string>(), std::string("hint-24"));
    CHECK_EQ(linked.at("voice").get<std::size_t>(), std::size_t{4});
    CHECK_EQ(linked.at("startLine").get<std::size_t>(), std::size_t{25});
    CHECK_EQ(linked.at("endLine").get<std::size_t>(), std::size_t{26});
    CHECK_EQ(linked.at("startPosition").get<std::string>(), std::string("5"));
    CHECK_EQ(linked.at("endPosition").get<std::string>(), std::string("5+1/2"));
}

TEST_CASE(result_to_json_lists_the_gaps_only_when_there_are_some) {
    Result r;
    r.startLineNumber = 25;
    r.endLineNumber = 30;
    NoteSection section;
    section.voice = 1;
    section.startLineNumber = 25;
    section.endLineNumber = 30;
    r.linkedSections = {section};
    CHECK(!resultToJson(r).contains("gaps"));
    CHECK(!resultToJson(r).at("linkedSections")[0].contains("gaps"));

    r.gaps = {{26, 27}, {29, 29}};
    r.linkedSections[0].gaps = {{26, 29}};
    const json j = resultToJson(r);
    CHECK_EQ(j.at("gaps"), json::parse(R"([{"startLine":26,"endLine":27},{"startLine":29,"endLine":29}])"));
    CHECK_EQ(j.at("linkedSections")[0].at("gaps"), json::parse(R"([{"startLine":26,"endLine":29}])"));
}

TEST_CASE(query_from_json_accepts_boolean_attribute_value) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"fermata":true}]})"));
    CHECK_EQ(q.pattern[0].keys["fermata"], (std::vector<choralesearch::PatternValue>{"true"}));
}

TEST_CASE(query_from_json_accepts_boolean_in_or_list) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"fermata":[false]}]})"));
    CHECK_EQ(q.pattern[0].keys["fermata"], (std::vector<choralesearch::PatternValue>{"false"}));
}

TEST_CASE(query_from_json_accepts_array_or_list_for_attribute_value) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":["1","3","5"]}]})"));
    CHECK_EQ(q.pattern[0].keys["deg"], (std::vector<choralesearch::PatternValue>{"1", "3", "5"}));
}

TEST_CASE(query_from_json_preserves_a_negated_key_as_is) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"!deg":["1","3"]}]})"));
    REQUIRE(q.pattern[0].keys.count("!deg") == 1u);
    CHECK_EQ(q.pattern[0].keys["!deg"], (std::vector<choralesearch::PatternValue>{"1", "3"}));
}

TEST_CASE(query_from_json_requires_feature_field) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"pattern":[{"deg":"1"}]})")));
}

TEST_CASE(query_from_json_requires_feature_to_be_string) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":42,"pattern":[{"deg":"1"}]})")));
}

TEST_CASE(query_from_json_requires_pattern_field) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg"})")));
}

TEST_CASE(query_from_json_rejects_non_array_pattern) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":"not-an-array"})")));
}

TEST_CASE(query_from_json_rejects_empty_pattern) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[]})")));
}

TEST_CASE(query_from_json_rejects_non_object_pattern_entry) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":["nope"]})")));
}

TEST_CASE(query_from_json_rejects_empty_or_list) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":[]}]})")));
}

TEST_CASE(query_from_json_rejects_non_string_array_entries) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":[1,2]}]})")));
}

TEST_CASE(query_from_json_rejects_wrong_typed_attribute_value) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":3.14}]})")));
}

TEST_CASE(query_from_json_accepts_every_known_driving_feature) {
    for (const std::string& feature :
         {"kern", "deg", "mint", "fb", "metweight", "hint-12", "hint-13", "hint-14", "hint-23", "hint-24", "hint-34"}) {
        Query q = queryFromJson(json::parse(R"({"feature":")" + feature + R"(","pattern":[{"kern":"*"}]})"));
        CHECK_EQ(q.feature, feature);
    }
}

TEST_CASE(query_from_json_rejects_an_unknown_feature) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"unknown","pattern":[{"kern":"*"}]})")));
}

TEST_CASE(query_from_json_rejects_duration_or_fermata_as_the_driving_feature) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"duration","pattern":[{"kern":"*"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"fermata","pattern":[{"kern":"*"}]})")));
}

TEST_CASE(query_from_json_rejects_hint_voice_relative_form_as_the_driving_feature) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"hint-2","pattern":[{"kern":"*"}]})")));
}

TEST_CASE(query_from_json_rejects_a_non_real_hint_pair_as_the_driving_feature) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"hint-11","pattern":[{"kern":"*"}]})")));
}

TEST_CASE(query_from_json_rejects_an_unresolvable_voices_selector) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","voices":"baritone","pattern":[{"kern":"*"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","voices":"5","pattern":[{"kern":"*"}]})")));
}

TEST_CASE(query_from_json_accepts_a_resolvable_voices_selector) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","voices":"soprano,bass","pattern":[{"kern":"*"}]})"));
    CHECK_EQ(q.voices, std::string("soprano,bass"));
}

TEST_CASE(query_from_json_rejects_an_unknown_pattern_key) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"unknown":"4"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"!unknown":"4"}]})")));
}

TEST_CASE(query_from_json_accepts_every_known_pattern_key) {
    for (const std::string& key : {"kern", "deg", "mint", "fb", "metweight", "duration", "fermata", "hint-12", "hint-1",
                                    "hint-2", "hint-3", "hint-4", "hint-*4", "hint-1*", "hint-**"}) {
        Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{")" + key + R"(":"*"}]})"));
        REQUIRE(q.pattern[0].keys.count(key) == 1u);
    }
}

TEST_CASE(query_from_json_rejects_a_non_real_hint_pair_pattern_key) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"hint-11":"3"}]})")));
}

TEST_CASE(query_from_json_rejects_a_hint_wildcard_key_with_a_non_voice_digit) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"hint-*9":"3"}]})")));
}

TEST_CASE(query_from_json_accepts_valid_deg_values) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":["1","4+","6--","r"]}]})"));
    CHECK_EQ(q.pattern[0].keys["deg"], (std::vector<choralesearch::PatternValue>{"1", "4+", "6--", "r"}));
}

TEST_CASE(query_from_json_rejects_invalid_deg_values) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"8"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"nope"}]})")));
}

TEST_CASE(query_from_json_rejects_invalid_fermata_values) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"fermata":"yes"}]})")));
}

TEST_CASE(query_from_json_accepts_fermata_bool_value) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"fermata":true}]})"));
    CHECK_EQ(q.pattern[0].keys["fermata"], std::vector<choralesearch::PatternValue>{"true"});
}

TEST_CASE(query_from_json_accepts_every_way_to_write_a_metweight_value) {
    for (const std::string& v : {"s", "hs", "w", "u", "strong", "half-strong", "weak", "unclassified", "1", "2", "3", "4"}) {
        Query q = queryFromJson(json::parse(R"({"feature":"metweight","pattern":[{"metweight":")" + v + R"("}]})"));
        CHECK_EQ(q.pattern[0].keys["metweight"], (std::vector<choralesearch::PatternValue>{v}));
    }
}

TEST_CASE(query_from_json_rejects_an_invalid_metweight_value) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"metweight","pattern":[{"metweight":"invalid"}]})")));
}

TEST_CASE(query_from_json_accepts_the_mint_first_note_bracket_literal) {
    Query q = queryFromJson(json::parse(R"({"feature":"mint","pattern":[{"mint":"[gg]"}]})"));
    CHECK_EQ(q.pattern[0].keys["mint"], (std::vector<choralesearch::PatternValue>{"[gg]"}));
}

TEST_CASE(query_from_json_rejects_an_invalid_mint_value) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"mint","pattern":[{"mint":"nope123$"}]})")));
}

TEST_CASE(query_from_json_rejects_an_invalid_fb_value) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"fb","pattern":[{"fb":"six"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"fb","pattern":[{"fb":""}]})")));
}

TEST_CASE(query_from_json_rejects_an_invalid_hint_value) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"hint-14","pattern":[{"hint-14":"six"}]})")));
}

TEST_CASE(query_from_json_rejects_an_invalid_duration_value) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"duration":"invalid"}]})")));
}

TEST_CASE(query_from_json_accepts_wildcard_for_any_key) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"*","deg":"*","mint":"*","fb":"*","hint-14":"*","metweight":"*","duration":"*","fermata":"*"}]})"));
    CHECK_EQ(q.pattern[0].keys["deg"], (std::vector<choralesearch::PatternValue>{"*"}));
}

TEST_CASE(query_from_json_rejects_an_empty_pattern_value) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"deg":""}]})")));
}

TEST_CASE(query_from_json_applies_all_the_same_validation_inside_simultaneous_with) {
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"*"}],
        "simultaneousWith":[{"feature":"baritone","pattern":[{"kern":"*"}]}]
    })")));
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"*"}],
        "simultaneousWith":[{"feature":"kern","voices":"baritone","pattern":[{"kern":"*"}]}]
    })")));
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"*"}],
        "simultaneousWith":[{"feature":"kern","pattern":[{"durration":"4"}]}]
    })")));
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"*"}],
        "simultaneousWith":[{"feature":"deg","pattern":[{"deg":"8"}]}]
    })")));
}

TEST_CASE(query_from_json_rejects_an_unknown_top_level_field) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"unknown":true})")));
}

TEST_CASE(query_from_json_rejects_an_unknown_simultaneous_with_field) {
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature":"kern",
        "pattern":[{"kern":"G"}],
        "simultaneousWith":[{"feature":"kern","pattern":[{"fermata":true}],"limit":5}]
    })")));
}

TEST_CASE(query_from_json_rejects_non_string_voices) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","voices":4,"pattern":[{"kern":"G"}]})")));
}

TEST_CASE(query_from_json_rejects_non_boolean_mint_start_at_previous_token) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-M2"}],"mintStartAtPreviousToken":"true"})")));
}

TEST_CASE(query_from_json_rejects_non_boolean_fb_compare_exact_chord) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"fb","pattern":[{"fb":"6 3"}],"fbCompareExactChord":1})")));
}

TEST_CASE(query_from_json_rejects_non_boolean_kern_ignore_octave) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"kern":"G"}],"kernIgnoreOctave":"yes"})")));
}

TEST_CASE(query_from_json_rejects_non_boolean_hint_reduce_compound) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"hint-14","pattern":[{"hint-14":"3"}],"hintReduceCompound":null})")));
}

TEST_CASE(query_from_json_rejects_non_boolean_duration_allow_split_notes) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"duration":"2"}],"durationAllowSplitNotes":"yes"})")));
}

TEST_CASE(query_from_json_rejects_non_boolean_duration_allow_merged_notes) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"duration":"4"}],"durationAllowMergedNotes":"yes"})")));
}

TEST_CASE(query_from_json_rejects_non_boolean_metweight_skip_unclassified) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"duration":"4"}],"metweightSkipUnclassified":"yes"})")));
}

TEST_CASE(query_from_json_rejects_a_compound_mint_allow_interval_complementation_value) {
    // Only simple intervals (1-8) have a complement inside the octave.
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":["10"]})")));
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":9})")));
}

TEST_CASE(query_from_json_rejects_a_non_numeric_mint_allow_interval_complementation_value) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":["P5"]})")));
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":[true]})")));
}

TEST_CASE(query_from_json_rejects_an_empty_mint_allow_interval_complementation_array) {
    CHECK_THROWS(queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":"-5"}],"mintAllowIntervalComplementation":[]})")));
}

TEST_CASE(query_from_json_rejects_negative_limit) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}],"limit":-1})")));
}

TEST_CASE(query_from_json_rejects_non_integer_limit) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}],"limit":"5"})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"G"}],"limit":5.5})")));
}

TEST_CASE(result_to_json_round_trips_fields) {
    Result r;
    r.choraleId = "chor029";
    r.feature = "deg";
    r.voice = 4;
    r.startPosition = "4";
    r.endPosition = "5";
    r.startLineNumber = 12;
    r.endLineNumber = 13;

    json j = resultToJson(r);
    CHECK_EQ(j.at("chorale").get<std::string>(), std::string("chor029"));
    CHECK_EQ(j.at("feature").get<std::string>(), std::string("deg"));
    CHECK_EQ(j.at("voice").get<std::size_t>(), 4u);
    CHECK_EQ(j.at("startPosition").get<std::string>(), std::string("4"));
    CHECK_EQ(j.at("endPosition").get<std::string>(), std::string("5"));
    CHECK_EQ(j.at("startLine").get<std::size_t>(), 12u);
    CHECK_EQ(j.at("endLine").get<std::size_t>(), 13u);
}

TEST_CASE(results_to_json_produces_array_in_order) {
    Result a;
    a.choraleId = "chor001";
    Result b;
    b.choraleId = "chor002";

    json arr = resultsToJson({a, b});
    REQUIRE(arr.is_array());
    REQUIRE(arr.size() == 2u);
    CHECK_EQ(arr[0].at("chorale").get<std::string>(), std::string("chor001"));
    CHECK_EQ(arr[1].at("chorale").get<std::string>(), std::string("chor002"));
}

TEST_CASE(results_to_json_handles_empty_list) {
    json arr = resultsToJson({});
    REQUIRE(arr.is_array());
    CHECK_EQ(arr.size(), 0u);
}

TEST_CASE(results_grouped_by_chorale_to_json) {
    Result a;
    a.choraleId = "chor001";
    a.startPosition = "1";
    Result b;
    b.choraleId = "chor002";
    b.startPosition = "2";
    Result c;
    c.choraleId = "chor001";
    c.startPosition = "3";

    json obj = resultsGroupedByChoraleToJson({a, b, c});
    REQUIRE(obj.is_object());
    REQUIRE(obj.size() == 2u);

    REQUIRE(obj.at("chor001").is_array());
    REQUIRE(obj.at("chor001").size() == 2u);
    CHECK_EQ(obj.at("chor001")[0].at("startPosition").get<std::string>(), std::string("1"));
    CHECK_EQ(obj.at("chor001")[1].at("startPosition").get<std::string>(), std::string("3"));

    REQUIRE(obj.at("chor002").is_array());
    REQUIRE(obj.at("chor002").size() == 1u);
    CHECK_EQ(obj.at("chor002")[0].at("startPosition").get<std::string>(), std::string("2"));
}

TEST_CASE(results_grouped_by_chorale_to_json_handles_empty_list) {
    json obj = resultsGroupedByChoraleToJson({});
    REQUIRE(obj.is_object());
    CHECK_EQ(obj.size(), 0u);
}

// Comparisons: {"operator": "gt", "value": "4"} as one entry of a value list.

TEST_CASE(query_from_json_parses_a_comparison_object) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"duration":{"operator":"gt","value":"4"}}]})"));
    REQUIRE(q.pattern[0].keys["duration"].size() == 1u);
    const PatternValue& v = q.pattern[0].keys["duration"][0];
    CHECK(v.comparisonOperator == ComparisonOperator::GreaterThan);
    CHECK_EQ(v.text, std::string("4"));
}

TEST_CASE(query_from_json_accepts_the_name_the_abbreviation_and_the_symbol_of_every_operator) {
    struct Case { std::vector<const char*> spellings; ComparisonOperator comparisonOperator; };
    for (const Case& c : {Case{{"greaterThan", "gt", ">"}, ComparisonOperator::GreaterThan},
                          Case{{"greaterThanOrEqual", "gte", ">="}, ComparisonOperator::GreaterThanOrEqual},
                          Case{{"lessThan", "lt", "<"}, ComparisonOperator::LessThan},
                          Case{{"lessThanOrEqual", "lte", "<="}, ComparisonOperator::LessThanOrEqual}}) {
        for (const char* spelling : c.spellings) {
            json j = {{"feature", "kern"}, {"pattern", {{{"kern", {{"operator", spelling}, {"value", "g"}}}}}}};
            Query q = queryFromJson(j);
            CHECK(q.pattern[0].keys["kern"][0].comparisonOperator == c.comparisonOperator);
        }
    }
}

TEST_CASE(query_from_json_mixes_plain_values_and_comparisons_in_one_list) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"mint","pattern":[{"mint":[{"operator":"gt","value":"+3"},"P1"]}]})"));
    REQUIRE(q.pattern[0].keys["mint"].size() == 2u);
    CHECK(q.pattern[0].keys["mint"][0] == PatternValue(ComparisonOperator::GreaterThan, "+3"));
    CHECK(q.pattern[0].keys["mint"][1] == PatternValue("P1"));
}

TEST_CASE(query_from_json_accepts_a_comparison_under_a_negated_key) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"!kern":{"operator":"lte","value":"c"}}]})"));
    CHECK(q.pattern[0].keys["!kern"][0] == PatternValue(ComparisonOperator::LessThanOrEqual, "c"));
}

TEST_CASE(query_from_json_accepts_comparisons_for_hint_keys) {
    for (const char* key : {"hint-14", "hint-2", "hint-*4"}) {
        json j = {{"feature", "kern"}, {"pattern", {{{key, {{"operator", "gt"}, {"value", "10"}}}}}}};
        CHECK_NOTHROW(queryFromJson(j));
    }
}

TEST_CASE(query_from_json_reads_a_mint_key_measured_from_a_position) {
    auto parse = [](const char* positions) {
        return queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":[)") + positions + "]}"));
    };
    const Query q = parse(R"({"as":"$start"},{"kern":"*"},{"mint-$start":"-2","!mint-#2.number":["1","2"],"mint-#2":{"operator":"gt","value":"3"}})");
    CHECK_EQ(q.pattern[2].keys.at("mint-#1"), (std::vector<PatternValue>{"-2"}));
    CHECK_EQ(q.pattern[2].keys.count("!mint-#2.number"), std::size_t{1});

    CHECK_THROWS(parse(R"({"kern":"*"},{"mint-#1":"x"})"));                                  // no interval
    CHECK_THROWS(parse(R"({"kern":"*"},{"mint-#1.pitch":"g"})"));                            // no such part
    CHECK_THROWS(parse(R"({"kern":"*"},{"mint-#1.direction":{"operator":"gt","value":"+"}})")); // no size
    CHECK_THROWS(parse(R"({"kern":"*"},{"mint-#2":"2"})"));                                  // its own position
    CHECK_THROWS(parse(R"({"kern":"*"},{"mint-$start":"2"})"));                              // no such name
    CHECK_THROWS(parse(R"({"kern":"*"},{"mint-1":"2"})"));                                   // no position
    CHECK_THROWS(parse(R"({"as":"$start"},{"mint-$start":"2","mint-#1":"3"})"));             // one key twice
    CHECK_THROWS(parse(R"({"kern":"*"},{"@1":{"mint-#1":"2"}})"));                           // not of another voice
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"mint-#1","pattern":[{"kern":"*"}]})"))); // drives no query
}

TEST_CASE(query_from_json_rejects_a_malformed_comparison) {
    auto parse = [](const char* position) {
        return [position] {
            queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":[)") + position + "]}"));
        };
    };
    CHECK_THROWS(parse(R"({"duration":{"operator":"gt"}})")());                              // no value
    CHECK_THROWS(parse(R"({"duration":{"value":"4"}})")());                                  // no operator
    CHECK_THROWS(parse(R"({"duration":{"operator":"between","value":"4"}})")());             // unknown operator
    CHECK_THROWS(parse(R"({"duration":{"operator":">>","value":"4"}})")());
    CHECK_THROWS(parse(R"({"duration":{"operator":"equalTo","value":"4"}})")());            // equal is the plain string
    CHECK_THROWS(parse(R"({"duration":{"operator":"GT","value":"4"}})")());                  // spelled exactly
    CHECK_THROWS(parse(R"({"duration":{"operator":"gt","value":["4","1"]}})")());            // one value per comparison
    CHECK_THROWS(parse(R"({"duration":{"operator":"gt","value":4}})")());                    // a string, like any value
    CHECK_THROWS(parse(R"({"duration":{"operator":"gt","value":"4","extra":1}})")());        // unknown field
    CHECK_THROWS(parse(R"({"duration":{"operator":"gt","value":"*"}})")());                  // no wildcard comparison
    CHECK_THROWS(parse(R"({"duration":[{"operator":"gt","value":"4"},5]})")());              // not a string or an object
}

TEST_CASE(query_from_json_rejects_a_comparison_value_the_feature_cannot_compare_with) {
    auto parse = [](const char* position) {
        return [position] {
            queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":[)") + position + "]}"));
        };
    };
    CHECK_THROWS(parse(R"({"kern":{"operator":"gt","value":"4"}})")());      // a pitch, not a rhythm
    CHECK_THROWS(parse(R"({"kern":{"operator":"gt","value":"4g"}})")());
    CHECK_THROWS(parse(R"({"kern":{"operator":"gt","value":"gG"}})")());     // upper and lower case do not mix
    CHECK_THROWS(parse(R"({"mint":{"operator":"gt","value":"P3"}})")());     // no perfect third
    CHECK_THROWS(parse(R"({"mint":{"operator":"gt","value":"+"}})")());      // a size is needed
    CHECK_THROWS(parse(R"({"hint-14":{"operator":"gt","value":"+3"}})")()); // never signed
    CHECK_THROWS(parse(R"({"hint-14":{"operator":"gt","value":"M5"}})")()); // no major fifth
    CHECK_THROWS(parse(R"({"duration":{"operator":"gt","value":"g"}})")());
}

TEST_CASE(query_from_json_rejects_a_comparison_on_a_feature_that_cannot_be_compared) {
    for (const char* key : {"deg", "fb", "metweight", "fermata", "phrase", "!deg"}) {
        json j = {{"feature", "kern"}, {"pattern", {{{key, {{"operator", "gt"}, {"value", "1"}}}}}}};
        CHECK_THROWS(queryFromJson(j));
    }
}

TEST_CASE(query_to_json_writes_a_comparison_back_as_the_object_it_came_from) {
    // Whichever way the operator was spelled, it is written back as the name of the constraint.
    json in = json::parse(R"({"feature":"mint","voices":"all","pattern":[
        {"mint":[{"operator":">=","value":"-m3"},"P1"],"duration":{"operator":"lt","value":"4"}}]})");
    json out = choralesearch::queryToJson(queryFromJson(in));
    CHECK_EQ(out["pattern"][0]["duration"], json::parse(R"({"operator":"lessThan","value":"4"})"));
    CHECK_EQ(out["pattern"][0]["mint"], json::parse(R"([{"operator":"greaterThanOrEqual","value":"-m3"},"P1"])"));
    // And what was written reads back as the same query.
    CHECK_EQ(choralesearch::queryToJson(queryFromJson(out)), out);
}

// Voice references: "@2", "@below", ... as a value, or as the value of a comparison.
TEST_CASE(query_from_json_reads_a_voice_reference_as_a_value) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"@2","duration":["4","@below"]}]})"));
    REQUIRE(q.pattern.size() == 1u);
    CHECK_EQ(q.pattern[0].keys["kern"], (std::vector<PatternValue>{"@2"}));
    CHECK_EQ(q.pattern[0].keys["duration"], (std::vector<PatternValue>{"4", "@below"}));
    CHECK(q.pattern[0].keys["kern"][0].isVoiceReference());
    CHECK(!q.pattern[0].keys["duration"][0].isVoiceReference());
}

TEST_CASE(query_from_json_reads_a_voice_reference_in_a_comparison) {
    Query q = queryFromJson(json::parse(
        R"({"feature":"kern","voices":"all","pattern":[{"kern":{"operator":"lt","value":"@anyBelow"}}]})"));
    REQUIRE(q.pattern.size() == 1u);
    CHECK_EQ(q.pattern[0].keys["kern"], (std::vector<PatternValue>{{ComparisonOperator::LessThan, "@anyBelow"}}));

    Query negated = queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"!duration":[{"operator":">","value":"@2"},"@3"]}]})"));
    CHECK_EQ(negated.pattern[0].keys["!duration"],
              (std::vector<PatternValue>{{ComparisonOperator::GreaterThan, "@2"}, "@3"}));
}

TEST_CASE(query_from_json_reads_part_keys) {
    Query q = queryFromJson(json::parse(R"({"feature":"mint","pattern":[
        {"mint.direction":"+","mint.number":{"operator":"gt","value":"2"},"!mint.interval":"P5"},
        {"kern.pitch":"@4","fb.numbers":"6 3"}
    ]})"));
    REQUIRE(q.pattern.size() == 2u);
    CHECK_EQ(q.pattern[0].keys["mint.direction"], (std::vector<PatternValue>{"+"}));
    CHECK_EQ(q.pattern[0].keys["mint.number"], (std::vector<PatternValue>{{ComparisonOperator::GreaterThan, "2"}}));
    CHECK_EQ(q.pattern[1].keys["kern.pitch"], (std::vector<PatternValue>{"@4"}));
}

TEST_CASE(query_from_json_rejects_a_part_key_it_does_not_know_and_a_value_its_part_does_not_take) {
    auto parse = [](const std::string& position) {
        return [position] { return queryFromJson(json::parse(R"({"feature":"mint","pattern":[)" + position + "]}")); };
    };
    CHECK_THROWS(parse(R"({"mint.pitch":"g"})")());
    CHECK_THROWS(parse(R"({"mint.directedNumber":"+2"})")());
    CHECK_THROWS(parse(R"({"deg.number":"1"})")());
    CHECK_THROWS(parse(R"({"mint.direction":"P1"})")());
    CHECK_THROWS(parse(R"({"mint.number":"+2"})")());
    CHECK_THROWS(parse(R"({"mint.direction":{"operator":"gt","value":"+"}})")()); // a direction has no order
    CHECK_THROWS(parse(R"({"mint.number":"@4"})")());                            // no voice reference
    CHECK_THROWS(parse(R"({"kern.pitch":"4g"})")());                             // a pitch without a rhythm
    CHECK_NOTHROW(parse(R"({"mint.direction":"none"})")());
}

TEST_CASE(query_from_json_reads_a_part_of_the_pair_a_query_over_voice_pairs_searches) {
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature":"hint-**","voices":"@lower","pattern":[{"hint-@pair.number":"5"}]})")));
    // Only in a query over voice pairs.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"hint-14","pattern":[{"hint-@pair.number":"5"}]})")));
    // Not next to the same part of one of the pairs, which it is while that pair is searched.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"hint-**","voices":"@lower","pattern":[{"hint-@pair.number":"5","hint-14.number":"8"}]})")));
}

TEST_CASE(query_from_json_reads_a_position_name_and_a_reference_to_it) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[
        {"as":"$first","kern":"*"},
        {"mint":"2"},
        {"kern":["$first","#1"],"mint.direction":"#2","duration":{"operator":"gt","value":"#1"}}
    ]})"));
    REQUIRE(q.pattern.size() == 3u);
    CHECK_EQ(q.pattern[0].keys["as"], (std::vector<PatternValue>{"$first"}));
    CHECK_EQ(q.pattern[2].keys["kern"], (std::vector<PatternValue>{"$first", "#1"}));
    CHECK_EQ(q.pattern[2].keys["duration"], (std::vector<PatternValue>{{ComparisonOperator::GreaterThan, "#1"}}));
    CHECK(q.pattern[2].keys["kern"][0].isPositionReference());
    CHECK(!q.pattern[0].keys["kern"][0].isPositionReference());
    // Resolved against the pattern as read: the name is the first position, the part is the direction.
    REQUIRE(q.pattern[2].keys["kern"][0].positionReference.has_value());
    CHECK_EQ(q.pattern[2].keys["kern"][0].positionReference->position, std::size_t{0});
    CHECK_EQ(q.pattern[2].keys["mint.direction"][0].positionReference->key, std::string("mint.direction"));

    // Written back out as it was read, the name included.
    json out = choralesearch::queryToJson(q);
    CHECK_EQ(out["pattern"][0]["as"], json("$first"));
    CHECK_EQ(out["pattern"][2]["kern"], json::parse(R"(["$first","#1"])"));
    CHECK_EQ(choralesearch::queryToJson(queryFromJson(out)), out);
}

TEST_CASE(query_from_json_rejects_a_position_name_that_is_no_name) {
    auto parse = [](const std::string& position) {
        return [position] { return queryFromJson(json::parse(R"({"feature":"kern","pattern":[)" + position + "]}")); };
    };
    CHECK_NOTHROW(parse(R"({"as":"$a","kern":"*"})")());
    CHECK_NOTHROW(parse(R"({"as":"$a"})")()); // a name alone takes any onset
    CHECK_THROWS(parse(R"({"as":"a","kern":"*"})")());
    CHECK_THROWS(parse(R"({"as":"$1","kern":"*"})")());
    CHECK_THROWS(parse(R"({"as":["$a"],"kern":"*"})")());
    CHECK_THROWS(parse(R"({"as":true,"kern":"*"})")());
    CHECK_THROWS(parse(R"({"!as":"$a","kern":"*"})")());
    CHECK_THROWS(parse(R"({"as":"start","kern":"*"})")());
}

TEST_CASE(query_from_json_rejects_a_position_reference_it_cannot_read) {
    auto parse = [](const std::string& positions) {
        return [positions] { return queryFromJson(json::parse(R"({"feature":"kern","pattern":[)" + positions + "]}")); };
    };
    CHECK_THROWS(parse(R"({"kern":"#2"},{"kern":"*"})")());                               // a later position
    CHECK_THROWS(parse(R"({"kern":"#0"})")());                                            // counted from 1
    CHECK_THROWS(parse(R"({"kern":"$b"})")());                                            // no such name
    CHECK_THROWS(parse(R"({"kern":"*"},{"phrase":"#1"})")());                             // a phrase is no value
    CHECK_THROWS(parse(R"({"kern":"*"},{"deg":"#1.mint"})")());                           // another kind of value
    CHECK_THROWS(parse(R"({"kern":"*"},{"kern":"#1.mint.sign"})")());                    // no such key
    CHECK_THROWS(parse(R"({"mint":"*"},{"mint":"#1.mint.number"})")());                  // a part under its whole key
    CHECK_THROWS(parse(R"({"mint":"*"},{"mint.direction":{"operator":"gt","value":"#1"}})")()); // no size
    CHECK_THROWS(parse(R"({"kern":"*"},{"deg":{"operator":"gt","value":"#1"}})")());     // deg is not ordered
    CHECK_THROWS(parse(R"({"as":"$a","kern":"*"},{"as":"$a","kern":"*"})")());           // a name once
    CHECK_NOTHROW(parse(R"({"as":"$a","kern":"*"},{"as":"$b","kern":"$a"})")());
    CHECK_THROWS(parse(R"({"kern":"*"},{"kern":"#3"})")());
}

TEST_CASE(query_from_json_applies_a_reference_of_every_position_to_every_position) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","everyPosition":{"key":"#1"},
        "pattern":[{"deg":"3"},{"deg":"2"},{"deg":"1","key":"G"}]})"));
    REQUIRE(q.pattern.size() == 3u);
    // Every position reads the key of the first; the first reads itself, and the last keeps its own value.
    for (std::size_t position = 0; position < 2; ++position) {
        REQUIRE(q.pattern[position].keys["key"].size() == 1u);
        REQUIRE(q.pattern[position].keys["key"][0].positionReference.has_value());
        CHECK_EQ(q.pattern[position].keys["key"][0].positionReference->position, std::size_t{0});
    }
    CHECK_EQ(q.pattern[2].keys["key"], (std::vector<PatternValue>{"G"}));
    // By name too.
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature":"deg","everyPosition":{"mode":"$a"},
        "pattern":[{"as":"$a","deg":"3"},{"deg":"2"}]})")));
}

TEST_CASE(query_from_json_rejects_a_reference_of_every_position_that_not_every_position_can_read) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","everyPosition":{"key":"#2"},"pattern":[{"deg":"3"},{"deg":"2"}]})")));
    // A name belongs to one position.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","everyPosition":{"as":"$a"},"pattern":[{"deg":"3"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","everyPosition":{"key":"$b"},"pattern":[{"deg":"3"}]})")));
}

TEST_CASE(query_from_json_reads_a_position_name_within_its_own_pattern) {
    // The query and a group may give the same name, each to a position of its own pattern.
    CHECK_NOTHROW(queryFromJson(json::parse(R"({
        "feature":"kern","pattern":[{"as":"$a","kern":"*"},{"kern":"$a"}],
        "simultaneousWith":[{"feature":"kern","voices":"bass","pattern":[{"as":"$a","kern":"*"},{"kern":"$a"}]}]
    })")));
    // A name of the query is unknown to a group.
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature":"kern","pattern":[{"as":"$a","kern":"*"}],
        "simultaneousWith":[{"feature":"kern","voices":"bass","pattern":[{"kern":"$a"}]}]
    })")));
}

TEST_CASE(query_from_json_reads_a_reference_to_the_pair_a_query_over_voice_pairs_searches) {
    Query q = queryFromJson(json::parse(R"({"feature":"hint-**","voices":"@lower","pattern":[
        {"hint-@pair":["P5","P8"]},{"hint-@pair":"#1"},{"hint-@pair.number":"#1"}
    ]})"));
    REQUIRE(q.pattern.size() == 3u);
    CHECK_EQ(q.pattern[1].keys["hint-@pair"][0].positionReference->key, std::string("hint-@pair"));
    CHECK_EQ(q.pattern[2].keys["hint-@pair.number"][0].positionReference->key, std::string("hint-@pair.number"));
    // A part does not stand under its whole key.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"hint-**","voices":"@lower","pattern":[
        {"hint-@pair":"*"},{"hint-@pair":"#1.hint-@pair.number"}]})")));
}

TEST_CASE(query_from_json_rejects_a_voice_reference_it_cannot_judge) {
    auto parse = [](const std::string& position) {
        return [position] { return queryFromJson(json::parse(R"({"feature":"kern","pattern":[)" + position + "]}")); };
    };
    CHECK_NOTHROW(parse(R"({"kern":"@4"})")());
    CHECK_THROWS(parse(R"({"deg":"@2"})")());                                         // only kern and duration
    CHECK_THROWS(parse(R"({"mint":{"operator":"gt","value":"@2"}})")());
    CHECK_THROWS(parse(R"({"kern":"@5"})")());                                        // no such voice
    CHECK_THROWS(parse(R"({"kern":"@sideways"})")());                                 // no such reference
    CHECK_THROWS(parse(R"({"kern":{"operator":"gt","value":"@"}})")());
    CHECK_THROWS(parse(R"({"kern":{"operator":"gt","value":["@2","@3"]}})")());       // one value per comparison
}

TEST_CASE(query_from_json_reads_chorales) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"deg","pattern":[{"deg":"1"}],
        "choraleFilter":{"ids":[1,"5-20"],"title":"Herz","measureCount":{"min":8},"startMode":"minor"}
    })"));
    CHECK(!q.choraleFilter.empty());
    CHECK_EQ(q.choraleFilter.ids.size(), std::size_t{2});
    CHECK(q.choraleFilter.matchesId("chor012"));
    CHECK(!q.choraleFilter.matchesId("chor030"));
    CHECK_EQ(q.choraleFilter.title, (std::vector<std::string>{"Herz"}));
    CHECK_EQ(q.choraleFilter.startMode, (std::vector<std::string>{"minor"}));
    REQUIRE(q.choraleFilter.measureCount.has_value());
    CHECK_EQ(*q.choraleFilter.measureCount->min, std::size_t{8});
}

TEST_CASE(query_without_chorales_has_an_empty_filter) {
    Query q = queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}]})"));
    CHECK(q.choraleFilter.empty());
    CHECK(!queryToJson(q).contains("choraleFilter"));
}

TEST_CASE(query_from_json_rejects_a_malformed_chorale_filter_and_names_the_query) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}],"choraleFilter":[]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1"}],"choraleFilter":{"startMode":"blues"}})")));
    try {
        queryArrayFromJson(json::parse(R"([
            {"feature":"deg","pattern":[{"deg":"1"}]},
            {"feature":"deg","pattern":[{"deg":"1"}],"choraleFilter":{"ids":"abc"}}
        ])"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("queries[1]") != std::string::npos);
    }
}

TEST_CASE(chorales_belong_to_the_query_and_not_to_its_simultaneous_groups) {
    CHECK_THROWS(queryFromJson(json::parse(R"({
        "feature":"deg","pattern":[{"deg":"1"}],
        "simultaneousWith":[{"feature":"deg","voices":"bass","pattern":[{"deg":"1"}],"choraleFilter":{"startMode":"minor"}}]
    })")));
}

TEST_CASE(every_query_of_an_array_has_a_chorale_filter_of_its_own) {
    std::vector<Query> queries = queryArrayFromJson(json::parse(R"([
        {"id":"a","feature":"deg","pattern":[{"deg":"1"}],"choraleFilter":{"ids":1}},
        {"id":"b","feature":"deg","pattern":[{"deg":"1"}]}
    ])"));
    REQUIRE(queries.size() == 2u);
    CHECK(!queries[0].choraleFilter.matchesId("chor002"));
    CHECK(queries[1].choraleFilter.matchesId("chor002"));
}

TEST_CASE(query_to_json_writes_the_chorale_filter_back_and_reads_it_again) {
    Query q = queryFromJson(json::parse(R"({
        "feature":"deg","pattern":[{"deg":"1"}],
        "choraleFilter":{"ids":["chor005-chor020"],"meter":["4/4"],"phraseCount":6,"startKey":"e"}
    })"));
    Query again = queryFromJson(queryToJson(q));
    CHECK(q.choraleFilter == again.choraleFilter);
    CHECK(queryToJson(q).contains("choraleFilter"));
}

TEST_MAIN()

TEST_CASE(query_from_json_reads_the_lyrics_keys) {
    Query q = queryFromJson(json::parse(R"({"feature":"word","voices":"soprano","pattern":[{"word":"Jesu"},{"word":"*","sylpos":"initial"}]})"));
    CHECK_EQ(q.feature, std::string("word"));
    CHECK_EQ(q.pattern[0].keys.at("word"), (std::vector<PatternValue>{"Jesu"}));
    CHECK_EQ(choralesearch::queryToJson(q)["pattern"][1]["sylpos"], json("initial"));
    Query syl = queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"syl":"*"}]})"));
    CHECK_EQ(syl.feature, std::string("syl"));
    Query keyed = queryFromJson(json::parse(R"({"feature":"deg","pattern":[{"deg":"1","!sylpos":["single","i"]}]})"));
    CHECK_EQ(keyed.pattern[0].keys.at("!sylpos"), (std::vector<PatternValue>{"single", "i"}));
    Query melisma = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"melisma":["initial","m","t"]},{"melisma":true},{"!melisma":false}]})"));
    CHECK_EQ(melisma.pattern[0].keys.at("melisma"), (std::vector<PatternValue>{"initial", "m", "t"}));
    CHECK_EQ(melisma.pattern[1].keys.at("melisma"), (std::vector<PatternValue>{"true"}));
    CHECK_EQ(melisma.pattern[2].keys.at("!melisma"), (std::vector<PatternValue>{"false"}));
    Query glob = queryFromJson(json::parse(R"({"feature":"word","pattern":[{"word":["Her*","*zen","*erz*"]}]})"));
    CHECK_EQ(glob.pattern[0].keys.at("word"), (std::vector<PatternValue>{"Her*", "*zen", "*erz*"}));

    // The search reads every verse itself, a query names none.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"word","pattern":[{"word":"*"}],"verse":1})")));
}

TEST_CASE(query_from_json_rejects_what_the_lyrics_keys_cannot_hold) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"sylpos":"middle"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"sylpos":"final"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"melisma":"start"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"melisma":"x"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"melisma":{"operator":"gt","value":"initial"}}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"word":""}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"word":"Gott,"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"syl":"Her-"}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"word":{"operator":"gt","value":"a"}}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"sylpos":{"operator":"gt","value":"initial"}}]})")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"word":"@4"}]})")));
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"!word":["Gott","Herr"],"sylpos":["initial","medial"]}]})")));
    // A word or a syllable is matched as a whole.
    for (const char* option : {"mintStartAtPreviousToken", "durationAllowSplitNotes", "durationAllowMergedNotes",
                               "metweightSkipUnclassified"}) {
        const std::string name = std::string("\"") + option + "\"";
        CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"word","pattern":[{"word":"*"}],)" + name + ":true}")));
        CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature":"syl","pattern":[{"syl":"*"}],)" + name + ":false}")));
        CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"*"}],"simultaneousWith":[{"feature":"word","pattern":[{"word":"*"}],)" + name + ":true}]}")));
    }
    try {
        queryFromJson(json::parse(R"({"feature":"word","pattern":[{"word":"*"}],"durationAllowSplitNotes":true})"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("'durationAllowSplitNotes' in Query JSON cannot be true when 'feature' is 'word'") != std::string::npos);
    }
}

TEST_CASE(result_to_json_writes_the_verses_only_where_the_match_has_some) {
    Result r;
    r.choraleId = "chor001";
    r.feature = "word";
    r.voice = 4;
    CHECK(!resultToJson(r).contains("verses"));
    r.verses = {1, 2};
    CHECK_EQ(resultToJson(r)["verses"], json::parse("[1, 2]"));
}

TEST_CASE(query_from_json_adds_a_key_of_every_position_and_the_same_key_negated) {
    // A range: at least a third, and no more than a fifth.
    Query q = queryFromJson(json::parse(R"({"feature":"mint","pattern":[{"mint":"*"},{"mint":"-2"}],
        "everyPosition":{"mint":{"operator":"gte","value":"3"},"!mint":{"operator":"gt","value":"5"},"mode":"minor"}})"));
    CHECK_EQ(q.pattern[0].keys.count("!mint"), std::size_t{0});
    CHECK_EQ(q.pattern[1].keys.count("!mint"), std::size_t{0});
    q = queryFromJson(json::parse(R"({"feature":"mint","pattern":[{"deg":"1"}],
        "everyPosition":{"mint":{"operator":"gte","value":"3"},"!mint":{"operator":"gt","value":"5"}}})"));
    CHECK_EQ(q.pattern[0].keys.count("mint"), std::size_t{1});
    CHECK_EQ(q.pattern[0].keys.count("!mint"), std::size_t{1});
}

TEST_CASE(query_from_json_reads_how_often_a_position_repeats) {
    using choralesearch::PatternRepeat;
    const Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"repeat":"*"},{"repeat":"+"},{"repeat":"?"},{"repeat":3},
        {"repeat":{"max":8}},{"repeat":{"min":2,"greedy":true}},{"kern":"c"}]})"));
    CHECK(*q.pattern[0].repeat == (PatternRepeat{.min = 0}));
    CHECK(*q.pattern[1].repeat == (PatternRepeat{.min = 1}));
    CHECK(*q.pattern[2].repeat == (PatternRepeat{.min = 0, .max = 1, .greedy = true}));
    CHECK(*q.pattern[3].repeat == (PatternRepeat{.min = 3, .max = 3}));
    CHECK(*q.pattern[4].repeat == (PatternRepeat{.min = 0, .max = 8}));
    CHECK(*q.pattern[5].repeat == (PatternRepeat{.min = 2, .greedy = true}));
    for (const char* refused : {R"("!")", "-1", "1.5", R"({"min":"2"})", R"({"times":2})", R"({"greedy":1})",
                                R"({"min":3,"max":2})", "[1,2]"}) {
        CHECK_THROWS(queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":[{"repeat":)") + refused + R"(},{"kern":"c"}]})")));
    }
    try {
        queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"},{"repeat":{"min":3,"max":2}},{"kern":"d"}]})"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("'pattern[1]'") != std::string::npos);
    }
}

TEST_CASE(query_from_json_reads_what_must_not_come) {
    const char* written = R"({"feature":"kern","voices":"all","pattern":[{"kern":"c"},{"repeat":"*"},{"repeat":0,"kern":"d"}]})";
    const Query q = queryFromJson(json::parse(written));
    CHECK(q.pattern[2].repeat->never());
    CHECK_EQ(queryToJson(q)["pattern"], json::parse(written)["pattern"]);
    // A max of 0 is the same.
    for (const char* same : {R"({"max":0})", R"({"min":0,"max":0})"}) {
        const Query other = queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":[{"kern":"c"},{"repeat":)") + same + R"(,"kern":"d"}]})"));
        CHECK(*other.pattern[1].repeat == *q.pattern[2].repeat);
    }
    // Nothing, a name, and nothing else in the pattern.
    for (const char* refused : {R"([{"kern":"c"},{"repeat":0}])", R"([{"kern":"c"},{"as":"$d","repeat":0,"kern":"d"}])",
                                R"([{"repeat":0,"kern":"d"}])"}) {
        CHECK_THROWS(queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":)") + refused + "}")));
    }
}

TEST_CASE(query_from_json_reads_a_sub_pattern_that_repeats) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"},
        {"repeat":{"min":2,"greedy":true},"mode":"minor","subPattern":[{"mint":"-P4"},{"repeat":{"greedy":true},"subPattern":[{"mint":"+2"}]}]}]})"));
    REQUIRE(q.pattern[1].subPattern.size() == 2u);
    CHECK_EQ(q.pattern[1].keys.at("mode"), (std::vector<PatternValue>{"minor"}));
    CHECK_EQ(q.pattern[1].subPattern[0].keys.at("mint"), (std::vector<PatternValue>{"-P4"}));
    CHECK_EQ(q.pattern[1].subPattern[1].subPattern[0].keys.at("mint"), (std::vector<PatternValue>{"+2"}));

    // Without a repeat it is matched once.
    q = queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"},{"subPattern":[{"kern":"d"}]}]})"));
    CHECK(*q.pattern[1].repeat == (choralesearch::PatternRepeat{.min = 1, .max = 1}));
    // Empty, with a repeat of nothing, and a pattern of nothing.
    for (const char* refused : {R"([{"kern":"c"},{"repeat":"+","subPattern":[]}])",
                                R"([{"kern":"c"},{"repeat":"+","subPattern":[{"repeat":"*"}]}])", R"([{"repeat":"*"},{"repeat":{"max":3}}])"}) {
        CHECK_THROWS(queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":)") + refused + "}")));
    }
    try {
        queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"},{"repeat":"+","subPattern":[{"tonality":"x"}]}]})"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("'pattern[...][subPattern][...]' has an unknown key 'tonality'") != std::string::npos);
    }
    // Up to 16 subPatterns inside each other.
    std::string nested = R"({"kern":"c"})";
    for (int level = 1; level <= 17; ++level) {
        nested = R"({"repeat":1,"subPattern":[)" + nested + "]}";
        const json query = json::parse(R"({"feature":"kern","pattern":[)" + nested + "]}");
        if (level <= 16) CHECK_NOTHROW(queryFromJson(query));
        else CHECK_THROWS(queryFromJson(query));
    }
    // A number of times beyond any voice is no error.
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"repeat":9223372036854775808,"subPattern":[{"kern":"c"},{"kern":"d"}]}]})")));
}

TEST_CASE(query_from_json_writes_a_repeat_back_as_it_reads_it) {
    const char* written = R"({"feature":"kern","voices":"all","pattern":[{"kern":"c"},{"repeat":"*"},{"repeat":"+","!kern":"d"},{"repeat":2},
        {"repeat":"?","kern":"e"},{"repeat":{"max":1}},{"repeat":{"max":8}},
        {"repeat":{"min":2,"max":4,"greedy":true},"subPattern":[{"kern":"e"},{"kern":"f"}]}]})";
    CHECK_EQ(choralesearch::queryToJson(queryFromJson(json::parse(written))), json::parse(written));
}

TEST_CASE(query_from_json_adds_every_position_to_the_position_of_a_sub_pattern) {
    Query q = queryFromJson(json::parse(R"({"feature":"kern","everyPosition":{"mode":"minor","duration":"4"},"pattern":[{"kern":"c"},
        {"repeat":"+","mode":"major","subPattern":[{"kern":"d"},{"kern":"e","duration":"2"}]},{"kern":"f"}]})"));
    // The position keeps its own mode and gets the duration; its subPattern takes both from it when matched.
    CHECK_EQ(q.pattern[1].keys.at("mode"), (std::vector<PatternValue>{"major"}));
    CHECK_EQ(q.pattern[1].keys.at("duration"), (std::vector<PatternValue>{"4"}));
    CHECK(!q.pattern[1].subPattern[0].keys.count("duration"));
    CHECK_EQ(q.pattern[1].subPattern[1].keys.at("duration"), (std::vector<PatternValue>{"2"}));
    // A repeat belongs to one position.
    for (const char* refused : {R"({"repeat":"+"})", R"({"repeat":"+","subPattern":[{"kern":"c"}]})"}) {
        CHECK_THROWS(queryFromJson(json::parse(std::string(R"({"feature":"kern","pattern":[{"kern":"c"}],"everyPosition":)") + refused + "}")));
    }
}

TEST_CASE(query_from_json_refuses_a_reference_to_a_position_that_repeats) {
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"as":"$gap","repeat":"+"},{"kern":"$gap"}]})")));
    try {
        queryFromJson(json::parse(R"({"feature":"kern","everyPosition":{"key":"#1"},"pattern":[{"repeat":"+"},{"kern":"c"}]})"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("everyPosition") != std::string::npos);
    }
    CHECK_NOTHROW(queryFromJson(json::parse(
        R"({"feature":"kern","pattern":[{"as":"$start","kern":"*"},{"repeat":"+","subPattern":[{"!key":"$start"}]},{"kern":"*"}]})")));
    // Nor can it be named.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"},{"as":"$gap","repeat":"+"},{"kern":"d"}]})")));
}

TEST_CASE(query_from_json_refuses_a_duration_that_repeats_when_durations_add_up) {
    const std::string repeatedDuration = R"("pattern":[{"kern":"c"},{"repeat":"+","duration":"4"},{"kern":"d"}])";
    CHECK_NOTHROW(queryFromJson(json::parse(R"({"feature":"kern",)" + repeatedDuration + "}")));
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","durationAllowSplitNotes":true,)" + repeatedDuration + "}")));
    // A group takes the option over from the query.
    try {
        queryFromJson(json::parse(R"({"feature":"kern","durationAllowMergedNotes":true,"pattern":[{"kern":"c"}],
            "simultaneousWith":[{"feature":"kern",)" + repeatedDuration + "}]}"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("'simultaneousWith[0]'") != std::string::npos);
    }
}

TEST_CASE(query_from_json_refuses_a_repeat_at_the_end_that_would_take_no_more_than_its_min) {
    const std::string afterC = R"({"feature":"kern","pattern":[{"kern":"c"},)";
    for (const char* last : {R"({"repeat":"*"})", R"({"repeat":"+","mint":"-2"})", R"({"repeat":{"min":2},"subPattern":[{"kern":"d"}]})",
                             R"({"repeat":{"max":3}},{"repeat":"?"})", R"({"repeat":2,"subPattern":[{"kern":"d"},{"repeat":"*"}]})"}) {
        CHECK_THROWS(queryFromJson(json::parse(afterC + last + "]}")));
    }
    try {
        queryFromJson(json::parse(afterC + R"({"repeat":"+"},{"repeat":"?"}]})"));
        CHECK(false);
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("'pattern[1]'") != std::string::npos);
        CHECK(std::string(e.what()).find("nothing has to follow") != std::string::npos);
    }
    // Greedy it goes on, a number of times is all it may take, and "?" takes what is there.
    for (const char* last : {R"({"repeat":{"min":1,"greedy":true},"mint":"-2"})", R"({"repeat":2})", R"({"repeat":"?"})",
                             R"({"repeat":"*"},{"kern":"d"})"}) {
        CHECK_NOTHROW(queryFromJson(json::parse(afterC + last + "]}")));
    }
    // A group that ends with the match says where both end, unless it ends on such a repeat itself.
    CHECK_NOTHROW(queryFromJson(json::parse(afterC + R"({"repeat":"*"}],
        "simultaneousWith":[{"feature":"kern","simultaneousAlignment":"end","pattern":[{"kern":"c"},{"repeat":"*"},{"kern":"d"}]}]})")));
    CHECK_THROWS(queryFromJson(json::parse(afterC + R"({"repeat":"*"}],
        "simultaneousWith":[{"feature":"kern","simultaneousAlignment":"end","pattern":[{"kern":"c"},{"repeat":"*"}]}]})")));
    CHECK_THROWS(queryFromJson(json::parse(afterC + R"({"kern":"d"}],
        "simultaneousWith":[{"feature":"kern","pattern":[{"kern":"c"},{"repeat":"*"}]}]})")));
}

TEST_CASE(query_from_json_reads_whether_overlapping_matches_are_skipped) {
    CHECK(!queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"}]})")).skipOverlappingMatches);
    const json once = json::parse(R"({"feature":"kern","voices":"all","pattern":[{"kern":"c"}],"skipOverlappingMatches":true})");
    CHECK(queryFromJson(once).skipOverlappingMatches);
    CHECK_EQ(choralesearch::queryToJson(queryFromJson(once)), once);
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"}],"skipOverlappingMatches":"yes"})")));
    // A group only says whether a match of the query has one beside it.
    CHECK_THROWS(queryFromJson(json::parse(R"({"feature":"kern","pattern":[{"kern":"c"}],
        "simultaneousWith":[{"feature":"kern","pattern":[{"kern":"c"}],"skipOverlappingMatches":true}]})")));
}

TEST_CASE(query_from_json_reads_how_long_a_repeat_lasts) {
    const std::string afterC = R"({"feature":"kern","voices":"all","pattern":[{"kern":"c"},)";
    const Query q = queryFromJson(json::parse(
        afterC + R"({"repeat":{"min":1,"minDuration":"4.","maxDuration":"1","minQuarterNotes":1,"maxQuarterNotes":8}},{"kern":"d"}]})"));
    const choralesearch::PatternRepeat& repeat = *q.pattern[1].repeat;
    CHECK_EQ(*repeat.minDuration, std::string("4."));
    CHECK_EQ(*repeat.maxDuration, std::string("1"));
    CHECK_EQ(*repeat.minQuarterNotes, std::size_t{1});
    CHECK_EQ(*repeat.maxQuarterNotes, std::size_t{8});
    const json written = json::parse(afterC + R"({"repeat":{"maxDuration":"2"}},{"repeat":{"min":2,"max":2,"minQuarterNotes":3}},
        {"repeat":{"minDuration":"4","maxQuarterNotes":2,"greedy":true}},{"kern":"d"}]})");
    CHECK_EQ(choralesearch::queryToJson(queryFromJson(written)), written);
    for (const char* refused : {R"({"maxDuration":"x"})", R"({"maxDuration":"*"})", R"({"maxDuration":2})", R"({"minDuration":""})",
                                R"({"maxQuarterNotes":"2"})", R"({"maxQuarterNotes":1.5})", R"({"maxQuarterNotes":0})",
                                R"({"minDuration":"2","maxDuration":"4"})", R"({"minQuarterNotes":3,"maxDuration":"2"})",
                                R"({"minQuarterNotes":4294967298,"maxQuarterNotes":3})"}) {
        CHECK_THROWS(queryFromJson(json::parse(afterC + R"({"repeat":)" + refused + R"(},{"kern":"d"}]})")));
    }
    // At the end a run that has to last goes on until it does, one that only may not last longer takes nothing.
    CHECK_NOTHROW(queryFromJson(json::parse(afterC + R"({"repeat":{"minDuration":"2"}}]})")));
    CHECK_THROWS(queryFromJson(json::parse(afterC + R"({"repeat":{"maxDuration":"2"}}]})")));
    CHECK_NOTHROW(queryFromJson(json::parse(afterC + R"({"repeat":{"maxDuration":"2","greedy":true}}]})")));
}

TEST_CASE(result_to_json_writes_the_lines_of_the_named_positions_only_where_the_match_has_some) {
    Result r;
    r.choraleId = "chor001";
    r.feature = "kern";
    r.voice = 4;
    CHECK(!resultToJson(r).contains("positionLines"));
    r.namedPositionLines = {{"$note", 52}, {"$resolution", 53}};
    CHECK_EQ(resultToJson(r)["positionLines"], json::parse(R"({"$note": 52, "$resolution": 53})"));
}
