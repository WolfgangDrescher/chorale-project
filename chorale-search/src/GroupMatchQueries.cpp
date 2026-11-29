#include "GroupMatchQueries.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "PatternKeys.hpp"
#include "PatternRepeat.hpp"

namespace choralesearch {

namespace {

bool asksForFbValue(const std::vector<PatternPosition>& pattern) {
    return std::any_of(pattern.begin(), pattern.end(), [](const PatternPosition& position) {
        const bool inOwnKeys = std::any_of(position.keys.begin(), position.keys.end(), [](const auto& key) {
            const bool chord = std::any_of(key.second.begin(), key.second.end(), [](const PatternValue& value) { return value.text != "*"; });
            return chord && findPatternKey(key.first).is(PatternKeyId::Fb);
        });
        return inOwnKeys || asksForFbValue(position.subPattern);
    });
}

bool asksForFbValueWithoutExactChord(const Query& query) {
    if (!query.fbCompareExactChord && asksForFbValue(query.pattern)) return true;
    return std::any_of(query.simultaneousWith.begin(), query.simultaneousWith.end(), [&](const SimultaneousGroup& group) {
        return !group.fbCompareExactChord.value_or(query.fbCompareExactChord) && asksForFbValue(group.pattern);
    });
}

} // namespace

GroupMatchQueryBuilder::GroupMatchQueryBuilder(const Query& searchQuery, const MatchNotes& notes)
    : m_searchQuery(searchQuery), m_notes(notes), m_query(searchQuery), m_keepsPositions(searchQuery.durationAllowSplitNotes) {
    m_query.id.reset();
    // Asked for more, a repeat of varying length may end elsewhere and skipOverlappingMatches leave out other
    // matches: the query would find more than the group.
    if (searchQuery.skipOverlappingMatches || hasRepeatWithoutFixedCount(searchQuery.pattern)) {
        m_askable = false;
        return;
    }
    if (m_keepsPositions) {
        askForNotesAtPositions();
    } else {
        askForOneNotePerPosition();
    }
}

void GroupMatchQueryBuilder::askFor(const FeatureRead& read, const std::vector<std::string>& values, bool asWritten) {
    if (!m_askable) return;
    if (read.groupsSeveralValues() && !asWritten) {
        m_askable = false; // asked for by the queries of its members
    } else if (read.notesOfVoice) {
        askForNotesOfVoice(read, values);
    } else {
        askForPatternPositions(read, values);
    }
}

void GroupMatchQueryBuilder::askForLevel(const std::vector<FeatureRead>& reads, const LevelValues& values, bool asWritten) {
    for (std::size_t r = 0; r < reads.size(); ++r) askFor(reads[r], values[r], asWritten);
}

std::size_t GroupMatchQueryBuilder::queryPositionOf(std::size_t position) const {
    return m_keepsPositions ? position : m_notes.noteIndexOfPosition[position];
}

// With durationAllowSplitNotes the positions stay, each continuing the note before it ("mint":
// "P1") or starting a new one ("!mint": "P1").
void GroupMatchQueryBuilder::askForNotesAtPositions() {
    for (const auto& position : m_searchQuery.pattern) {
        const auto duration = position.keys.find("duration");
        if (duration != position.keys.end() && duration->second.size() != 1) m_askable = false;
    }
    for (std::size_t p = 1; p < m_query.pattern.size(); ++p) {
        if (!m_searchQuery.pattern[p - 1].keys.count("duration") || !m_searchQuery.pattern[p].keys.count("duration")) continue;
        if (m_notes.repeatsAtPosition[p - 1] || m_notes.repeatsAtPosition[p]) continue;
        const bool sameNote = m_notes.noteIndexOfPosition[p] == m_notes.noteIndexOfPosition[p - 1];
        m_query.pattern[p].keys[sameNote ? "mint" : "!mint"] = {PatternValue("P1")};
    }
}

// One position per note, with the duration of its note where the group query asks for one.
void GroupMatchQueryBuilder::askForOneNotePerPosition() {
    m_query.durationAllowMergedNotes = false;
    m_query.pattern.assign(m_notes.noteDurations.size(), PatternPosition{});
    for (std::size_t p = 0; p < m_searchQuery.pattern.size(); ++p) {
        const std::size_t note = m_notes.noteIndexOfPosition[p];
        if (m_notes.repeatsAtPosition[p]) {
            m_query.pattern[note] = m_searchQuery.pattern[p];
            continue;
        }
        for (const auto& [key, patternValues] : m_searchQuery.pattern[p].keys) {
            if (key != "duration") {
                m_query.pattern[note].keys.emplace(key, patternValues);
            } else if (m_notes.noteDurations[note].empty()) {
                m_askable = false;
            } else {
                m_query.pattern[note].keys["duration"] = {PatternValue(m_notes.noteDurations[note])};
            }
        }
    }
}

// The notes of the other voice, as a simultaneous group spanning the match. A note held into
// the match or into its last note has no onset the group could begin or end with.
void GroupMatchQueryBuilder::askForNotesOfVoice(const FeatureRead& read, const std::vector<std::string>& values) {
    if (std::find(values.begin(), values.end(), kHeldNoteValue) != values.end()) {
        m_askable = false;
        return;
    }
    SimultaneousGroup voiceLine;
    voiceLine.feature = read.feature;
    voiceLine.voices = std::to_string(*read.notesOfVoice);
    if (read.feature == "mint") voiceLine.pattern.push_back({.keys = {{read.feature, {PatternValue("*")}}}});
    for (const std::string& value : values) voiceLine.pattern.push_back({.keys = {{read.key(), {PatternValue(value)}}}});
    voiceLine.simultaneousAlignment = "start-end";
    m_query.simultaneousWith.push_back(std::move(voiceLine));
}

void GroupMatchQueryBuilder::askForPatternPositions(const FeatureRead& read, const std::vector<std::string>& values) {
    const std::vector<std::size_t> positions = positionsStartingANote(read, m_notes);
    // With the positions kept, the pattern already asks for the durations where it has them.
    if (m_keepsPositions && read.feature == "duration") {
        for (std::size_t position : positions) {
            if (!m_searchQuery.pattern[position].keys.count("duration")) m_askable = false;
        }
        return;
    }
    // The chord of a group is asked for exactly, which the fb values of the search would be too.
    if (read.feature == "fb" && !m_searchQuery.fbCompareExactChord) {
        if (asksForFbValueWithoutExactChord(m_searchQuery)) m_askable = false;
        m_query.fbCompareExactChord = true;
    }
    for (std::size_t i = 0; i < positions.size() && m_askable; ++i) {
        if (values[i].empty()) {
            m_askable = false; // a held note
        } else {
            const std::string key = read.voice ? otherVoiceKey("@" + std::to_string(*read.voice), read.key()) : read.key();
            m_query.pattern[queryPositionOf(positions[i])].keys[key] = {PatternValue(values[i])};
        }
    }
}

namespace {

// The query of a group or a member, and how many matches it should find.
struct QueryCheck {
    Query query;
    std::size_t expectedMatchCount = 0;
    std::string label;
};

// The checks of the groups and members below `group`, each query named by its place: "3.2" is
// the second group below the third, "1~2" the second member of the first.
void addQueryChecksBelow(const Group& group, const std::string& place, std::vector<QueryCheck>& checks) {
    const auto add = [&](Query query, std::size_t expectedMatchCount, const std::string& label, const std::string& at) {
        query.id = at;
        checks.push_back({std::move(query), expectedMatchCount, label});
    };
    for (std::size_t i = 0; i < group.groups.size(); ++i) {
        const Group& groupBelow = group.groups[i];
        const std::string placeBelow = place.empty() ? std::to_string(i + 1) : place + "." + std::to_string(i + 1);
        if (groupBelow.query) add(*groupBelow.query, groupBelow.matchCount, groupBelow.label, placeBelow);
        for (std::size_t k = 0; k < groupBelow.members.size(); ++k) {
            const GroupMember& member = groupBelow.members[k];
            if (member.query) add(*member.query, member.matchCount, member.label, placeBelow + "~" + std::to_string(k + 1));
        }
        addQueryChecksBelow(groupBelow, placeBelow, checks);
    }
}

} // namespace

std::vector<std::string> verifyGroupMatchQueries(const CorpusSearch& search, const Group& root) {
    std::vector<QueryCheck> checks;
    addQueryChecksBelow(root, "", checks);
    if (checks.empty()) return {};
    // All queries in one search, told apart by their place.
    std::vector<Query> queries;
    for (const QueryCheck& check : checks) queries.push_back(check.query);
    std::map<std::string, std::size_t> foundMatchCount;
    search.forEachMatch(queries, [&](const HumdrumChorale&, const Result& match) { foundMatchCount[match.queryId.value_or("")]++; });

    std::vector<std::string> messages;
    for (const QueryCheck& check : checks) {
        const std::string& place = *check.query.id;
        if (foundMatchCount[place] == check.expectedMatchCount) continue;
        messages.push_back("group " + place + " (" + check.label + ") counts " + std::to_string(check.expectedMatchCount) +
                           " matches, its query finds " + std::to_string(foundMatchCount[place]));
    }
    return messages;
}

} // namespace choralesearch
