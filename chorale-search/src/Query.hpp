#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ChoraleFilter.hpp"
#include "PatternKeys.hpp"

namespace choralesearch {

// How a pattern value is held against what the score has. EqualTo is the feature's own matching
// (a literal, or the partial forms the feature pages describe); the other four order the score's
// value against the one given. Named after Symfony's comparison constraints.
enum class ComparisonOperator { EqualTo, GreaterThan, GreaterThanOrEqual, LessThan, LessThanOrEqual };

// What a position reference ("#1", "$start.hint-14.number") reads, see PositionReference.hpp: a key, or a part of
// one, at a position of the pattern.
struct PositionReference {
    std::size_t position = 0; // counted from 0, like the pattern array
    std::string key;          // "kern", "mint.number", "hint-14"

    bool operator==(const PositionReference& other) const { return position == other.position && key == other.key; }
};

// For test failure messages: "#2.mint.number".
inline std::ostream& operator<<(std::ostream& os, const PositionReference& reference) {
    return os << '#' << reference.position + 1 << '.' << reference.key;
}

// One acceptable value of a pattern key, and how it is held against the score.
struct PatternValue {
    ComparisonOperator comparisonOperator = ComparisonOperator::EqualTo;
    std::string text;
    // Set by resolvePositionReferences() for a position reference, see PositionReference.hpp.
    std::optional<PositionReference> positionReference;

    PatternValue() = default;
    // Both string types, because a braced list of string literals, {"4", "8"}, would otherwise need
    // two implicit conversions per entry, const char* to std::string to PatternValue.
    PatternValue(const char* value) : text(value) {}
    PatternValue(std::string value) : text(std::move(value)) {}
    PatternValue(ComparisonOperator o, std::string value) : comparisonOperator(o), text(std::move(value)) {}

    // Whether the value is compared (greater than "4", at most "g") rather than matched as EqualTo is.
    bool hasComparisonOperator() const { return comparisonOperator != ComparisonOperator::EqualTo; }
    // Whether the value names a voice ("@2", "@below", see VoiceReference.hpp) instead of stating one:
    // what it is held against is whatever that voice has at the same position in the score.
    bool isVoiceReference() const { return !text.empty() && text[0] == '@'; }
    // Whether the value names a position of the pattern ("#2", "$start"), see PositionReference.hpp. "#" and
    // "##" are kern accidentals, not references.
    bool isPositionReference() const {
        return text.size() >= 2 && ((text[0] == '#' && text[1] >= '0' && text[1] <= '9') ||
                                    (text[0] == '$' && ((text[1] >= 'A' && text[1] <= 'Z') || (text[1] >= 'a' && text[1] <= 'z'))));
    }
    bool operator==(const PatternValue& other) const {
        return comparisonOperator == other.comparisonOperator && text == other.text;
    }
};

inline const char* comparisonOperatorName(ComparisonOperator comparisonOperator) {
    switch (comparisonOperator) {
        case ComparisonOperator::EqualTo: return "equalTo";
        case ComparisonOperator::GreaterThan: return "greaterThan";
        case ComparisonOperator::GreaterThanOrEqual: return "greaterThanOrEqual";
        case ComparisonOperator::LessThan: return "lessThan";
        case ComparisonOperator::LessThanOrEqual: return "lessThanOrEqual";
    }
    return "equalTo";
}

// For diagnostics (test failure messages): the plain string, or "greaterThan 4" for an order comparison.
inline std::ostream& operator<<(std::ostream& os, const PatternValue& value) {
    if (value.hasComparisonOperator()) os << comparisonOperatorName(value.comparisonOperator) << " ";
    return os << value.text;
}

// The list of values that is a string list's EqualTo entries.
inline std::vector<PatternValue> toPatternValues(const std::vector<std::string>& texts) {
    return std::vector<PatternValue>(texts.begin(), texts.end());
}

// How often a position of the pattern is matched in a row, see docs/repetitions.
struct PatternRepeat {
    std::size_t min = 0;
    std::optional<std::size_t> max; // nullopt: as often as the voice allows
    bool greedy = false;            // as often as possible instead of as rarely as possible
    // How long the onsets of all repeats last together: a recip like a duration ("2."), and in quarter notes.
    std::optional<std::string> minDuration;
    std::optional<std::string> maxDuration;
    std::optional<std::size_t> minQuarterNotes;
    std::optional<std::size_t> maxQuarterNotes;

    bool limitsDuration() const { return minDuration || maxDuration || minQuarterNotes || maxQuarterNotes; }
    // A repeat of 0: the position must not come here, and takes no onset.
    bool never() const { return max == 0; }
    bool operator==(const PatternRepeat&) const = default;
};

// feature name -> OR-list of acceptable values ("*" anywhere in the list = wildcard)
using AttributeMap = std::map<std::string, std::vector<PatternValue>>;

// A position of a pattern: the keys it checks, and how often it repeats, with its keys or with a pattern of its own.
struct PatternPosition {
    AttributeMap keys;
    std::optional<PatternRepeat> repeat;
    // Matched as a whole on every repeat. Its positions take the keys above that they do not check themselves.
    std::vector<PatternPosition> subPattern;

    bool operator==(const PatternPosition&) const = default;
};

// Gives `keys` each of `defaults` it has no value of its own for, negated or not.
inline void addMissingKeys(AttributeMap& keys, const AttributeMap& defaults) {
    AttributeMap missing;
    for (const auto& [rawKey, values] : defaults) {
        const std::string key = unnegatedKey(rawKey);
        const bool hasOwn = std::any_of(keys.begin(), keys.end(), [&](const auto& own) { return unnegatedKey(own.first) == key; });
        if (!hasOwn) missing[rawKey] = values;
    }
    keys.insert(missing.begin(), missing.end());
}

// What AttributeMatcher is allowed to treat as equal beyond a literal comparison
struct MatcherOptions {
    bool mintStartAtPreviousToken = false;
    std::vector<std::string> mintAllowIntervalComplementation;
    bool fbCompareExactChord = false;
    bool kernIgnoreOctave = false;
    bool hintReduceCompound = false;
    bool durationAllowSplitNotes = false;
    bool durationAllowMergedNotes = false;
    bool metweightSkipUnclassified = false;
    bool skipOverlappingMatches = false;
    std::vector<std::string> regolaTags;
    bool keySplitAtPhrases = false;
};

// An additional pattern that must have a match starting at the exact same musical position
// (hum::HumNum, quarter notes from the start of the piece) as each match of the query's own
// top-level pattern -- e.g. "whatever the bass is doing when this soprano line happens".
// Only whether a match exists at that position matters; the group's own matches aren't
// themselves returned as results.
struct SimultaneousGroup {
    std::string feature;
    std::string voices = "all";
    // With its own "everyPosition" applied, not the query's.
    std::vector<PatternPosition> pattern;

    // nullopt means "inherit the top-level Query's own value of the same name" -- these
    // are only ever overrides, not independent defaults.
    std::optional<bool> mintStartAtPreviousToken;
    std::optional<std::vector<std::string>> mintAllowIntervalComplementation;
    std::optional<bool> fbCompareExactChord;
    std::optional<bool> kernIgnoreOctave;
    std::optional<bool> hintReduceCompound;
    std::optional<bool> durationAllowSplitNotes;
    std::optional<bool> durationAllowMergedNotes;
    std::optional<bool> metweightSkipUnclassified;
    std::optional<std::vector<std::string>> regolaTags;
    std::optional<bool> keySplitAtPhrases;
    std::optional<std::string> simultaneousAlignment;
};

struct Query {
    // Only meaningful when this query is run as part of a combined array of queries (see
    // CorpusSearch::run(const std::vector<Query>&)): echoed onto every Result's queryId so
    // the caller can tell which of the combined queries produced it. nullopt means "use this
    // query's own position in the array instead" -- resolved to a string once up front, not
    // re-derived per result. Ignored entirely for a single, non-array query.
    std::optional<std::string> id;

    // The driving feature (see drivingFeatureNames()), or a set of voice pairs ("hint-**", "hint-*4"), which is
    // searched pair by pair, see CorpusSearch::runOne.
    std::string feature;
    std::string voices = "all";

    // With "everyPosition" applied.
    std::vector<PatternPosition> pattern;

    // Which chorales are searched at all. The default filter lets every chorale in. See ChoraleFilter.hpp.
    ChoraleFilter choraleFilter;

    // Additional patterns (typically in other voices) that must each have a match starting
    // at the same musical position as a match of the query's own pattern, for that match to
    // be kept. Empty means no such constraint. See SimultaneousGroup.
    std::vector<SimultaneousGroup> simultaneousWith;

    std::optional<std::size_t> limit;

    // Moves startLine/startPosition back to the note the first mint interval comes from, in
    // every walk. An explicit {"mint": "*"} first position already includes that note.
    bool mintStartAtPreviousToken = false;

    // Affects any "mint" key comparison (driving or cross-referenced): the diatonic numbers
    // whose pattern values may also be satisfied by their complementary interval, i.e. the
    // interval filling the rest of the octave in the opposite direction ("-P5" <-> "+P4",
    // "+M2" <-> "-m7"). A number listed here opts in every pattern value *written* with that
    // number, so {"mint": "-5"} with {"5"} also matches "+4"; "*" opts in every number.
    // Empty (the default) means no complementation at all. Listing the unison-octave pair
    // itself ("1", "8" or "*") additionally lets an octave leap continue a
    // durationAllowSplitNotes run (see there).
    std::vector<std::string> mintAllowIntervalComplementation;

    // Only relevant when feature == "fb": by default an fb pattern value's figures are a
    // minimum requirement, so "2 4" also matches a chord actually voiced as "2 4 6". When
    // set, the chord must have exactly as many figures as the pattern value -- no extras.
    bool fbCompareExactChord = false;

    // Affects any "kern" key comparison (driving or cross-referenced): by default, a pitch
    // pattern value's register must match exactly, so "G" only matches "G", not "g"/"GG"/etc.
    // When set, register is ignored -- "G" matches every octave of that pitch class.
    bool kernIgnoreOctave = false;

    // Affects any "hint-<pair>"/"hint-<voice>" and "mint" key comparison: by default a pattern
    // value's interval size must match exactly, so "3" only matches a genuine third, not a compound
    // third (a tenth, seventeenth, ...). When set, both the actual interval and the pattern
    // value are reduced to their simple (within-octave) equivalent before comparing -- a
    // unison and an octave stay distinct from each other.
    bool hintReduceCompound = false;

    // Affects any "duration" pattern key: by default a position's duration must be the sounding
    // duration of the single onset it is checked against. When set, a position may instead be
    // satisfied by a run of consecutive onsets that re-articulate one and the same note (the
    // same pitch in every voice of the driving spine, or an octave leap with "1"/"8"/"*" in
    // mintAllowIntervalComplementation) and whose durations add up to one of the position's
    // allowed values -- so a pattern asking for a half note also finds it written as two
    // repeated quarters. Of the other keys of that
    // position those with PatternKey::everyOnset hold for the whole run, the others for its
    // first onset; "fermata" is checked on its closing onset.
    bool durationAllowSplitNotes = false;

    // The converse of durationAllowSplitNotes, and independent of it: when set, a *single*
    // onset may satisfy several consecutive pattern positions at once, as long as their
    // durations add up to exactly that onset's sounding duration -- so a pattern spelling a
    // note out as two quarters also finds it written as one half note. Every position of such
    // a run is checked against that one onset; the driving feature's own key is only checked
    // on the run's first position, since the later ones describe re-attacks that aren't there.
    bool durationAllowMergedNotes = false;

    // When set, an onset the walked voice attacks on a metrically unclassified position (its
    // **metweight is "u") counts as an ornament rather than as a note of its own: the pattern
    // never sees it, its duration falls to the note it decorates, and the next note's "mint" is
    // measured across it, from the note before it. So one pattern spelling out the plain
    // skeleton of a phrase finds both the plain reading and the diminished one -- a neighbour
    // note, an anticipation, a leap away and back. Rests are never ornaments, and neither is a
    // voice's very first onset (there is no note in front of it to decorate).
    bool metweightSkipUnclassified = false;

    // The chords of the regola that regolaChordTone and regolaChord choose from, by their tags: "core", "!affect".
    // See allowedRegolaChords() for which a list allows. Empty: the core.
    std::vector<std::string> regolaTags;

    // When set, a match that begins on an onset of the match before it in the same voice is left out, so a
    // sequence that repeats as often as it goes is found once and not again from each of its onsets.
    bool skipOverlappingMatches = false;

    // Driven by key, every phrase starts a key region of its own, without a key change where the key goes on.
    bool keySplitAtPhrases = false;

    // Only relevant with simultaneousWith: which of a group's own match's positions must
    // line up with the primary match's. One of "start" (default -- just start together),
    // "end" (just end together), or "start-end" (both -- runs for the same duration).
    std::string simultaneousAlignment = "start";
};

// A plain string for an EqualTo value, the {"operator", "value"} object for an order comparison.
inline nlohmann::json patternValueToJson(const PatternValue& value) {
    if (!value.hasComparisonOperator()) return value.text;
    return {{"operator", comparisonOperatorName(value.comparisonOperator)}, {"value", value.text}};
}

// "*", "+", "?" and a number of times as a query would spell them, else the object with its limits and "greedy".
inline nlohmann::json repeatToJson(const PatternRepeat& repeat) {
    if (!repeat.limitsDuration()) {
        if (!repeat.greedy && !repeat.max && repeat.min <= 1) return repeat.min == 0 ? "*" : "+";
        if (repeat == PatternRepeat{.min = 0, .max = 1, .greedy = true}) return "?";
        if (!repeat.greedy && repeat.max == repeat.min) return repeat.min;
    }
    nlohmann::json j = nlohmann::json::object();
    if (repeat.min > 0) j["min"] = repeat.min;
    if (repeat.max) j["max"] = *repeat.max;
    if (repeat.minDuration) j["minDuration"] = *repeat.minDuration;
    if (repeat.maxDuration) j["maxDuration"] = *repeat.maxDuration;
    if (repeat.minQuarterNotes) j["minQuarterNotes"] = *repeat.minQuarterNotes;
    if (repeat.maxQuarterNotes) j["maxQuarterNotes"] = *repeat.maxQuarterNotes;
    if (repeat.greedy) j["greedy"] = true;
    return j;
}

inline nlohmann::json patternToJson(const std::vector<PatternPosition>& pattern) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& position : pattern) {
        nlohmann::json posJson = nlohmann::json::object();
        for (const auto& [key, values] : position.keys) {
            // A single acceptable value is written as the plain string a query would spell it
            // as, not as a one-entry OR-list -- the two mean the same thing (see
            // docs/patterns#values), and the array form only earns its brackets with a choice
            // in it.
            nlohmann::json valuesJson;
            if (values.size() == 1) valuesJson = patternValueToJson(values.front());
            else {
                valuesJson = nlohmann::json::array();
                for (const PatternValue& value : values) valuesJson.push_back(patternValueToJson(value));
            }
            if (isOtherVoiceKey(key)) {
                const auto [voiceReference, otherKey] = splitOtherVoiceKey(key);
                posJson[voiceReference][otherKey] = std::move(valuesJson);
            } else {
                posJson[key] = std::move(valuesJson);
            }
        }
        if (position.repeat) posJson["repeat"] = repeatToJson(*position.repeat);
        if (!position.subPattern.empty()) posJson["subPattern"] = patternToJson(position.subPattern);
        arr.push_back(posJson);
    }
    return arr;
}

inline nlohmann::json simultaneousGroupToJson(const SimultaneousGroup& g) {
    nlohmann::json j;
    j["feature"] = g.feature;
    j["voices"] = g.voices;
    j["pattern"] = patternToJson(g.pattern);
    if (g.mintStartAtPreviousToken) j["mintStartAtPreviousToken"] = *g.mintStartAtPreviousToken;
    if (g.mintAllowIntervalComplementation) j["mintAllowIntervalComplementation"] = *g.mintAllowIntervalComplementation;
    if (g.fbCompareExactChord) j["fbCompareExactChord"] = *g.fbCompareExactChord;
    if (g.kernIgnoreOctave) j["kernIgnoreOctave"] = *g.kernIgnoreOctave;
    if (g.hintReduceCompound) j["hintReduceCompound"] = *g.hintReduceCompound;
    if (g.durationAllowSplitNotes) j["durationAllowSplitNotes"] = *g.durationAllowSplitNotes;
    if (g.durationAllowMergedNotes) j["durationAllowMergedNotes"] = *g.durationAllowMergedNotes;
    if (g.metweightSkipUnclassified) j["metweightSkipUnclassified"] = *g.metweightSkipUnclassified;
    if (g.regolaTags) j["regolaTags"] = *g.regolaTags;
    if (g.keySplitAtPhrases) j["keySplitAtPhrases"] = *g.keySplitAtPhrases;
    if (g.simultaneousAlignment) j["simultaneousAlignment"] = *g.simultaneousAlignment;
    return j;
}

// The inverse of JsonIO's queryFromJson: a query written back out in the form the CLI and the
// webapp send it in. Every option is omitted while it still holds its default, so a query only
// ever states what it actually asks for.
inline nlohmann::json queryToJson(const Query& q) {
    nlohmann::json j;
    if (q.id) j["id"] = *q.id;
    j["feature"] = q.feature;
    j["voices"] = q.voices;
    j["pattern"] = patternToJson(q.pattern);

    if (!q.choraleFilter.empty()) j["choraleFilter"] = choraleFilterToJson(q.choraleFilter);
    if (q.limit) j["limit"] = *q.limit;
    if (q.mintStartAtPreviousToken) j["mintStartAtPreviousToken"] = true;
    if (!q.mintAllowIntervalComplementation.empty()) j["mintAllowIntervalComplementation"] = q.mintAllowIntervalComplementation;
    if (q.fbCompareExactChord) j["fbCompareExactChord"] = true;
    if (q.kernIgnoreOctave) j["kernIgnoreOctave"] = true;
    if (q.hintReduceCompound) j["hintReduceCompound"] = true;
    if (q.durationAllowSplitNotes) j["durationAllowSplitNotes"] = true;
    if (q.durationAllowMergedNotes) j["durationAllowMergedNotes"] = true;
    if (q.metweightSkipUnclassified) j["metweightSkipUnclassified"] = true;
    if (q.skipOverlappingMatches) j["skipOverlappingMatches"] = true;
    if (!q.regolaTags.empty()) j["regolaTags"] = q.regolaTags;
    if (q.keySplitAtPhrases) j["keySplitAtPhrases"] = true;
    if (q.simultaneousAlignment != "start") j["simultaneousAlignment"] = q.simultaneousAlignment;

    if (!q.simultaneousWith.empty()) {
        nlohmann::json groups = nlohmann::json::array();
        for (const auto& g : q.simultaneousWith) groups.push_back(simultaneousGroupToJson(g));
        j["simultaneousWith"] = groups;
    }

    return j;
}

inline std::ostream& operator<<(std::ostream& os, const Query& q) {
    return os << queryToJson(q).dump(1, '\t') << std::endl;
}

} // namespace choralesearch
