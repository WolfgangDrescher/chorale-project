#include "Grouping.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>
#include <utility>

#include "AttributeMatcher.hpp"
#include "GroupMatchQueries.hpp"
#include "GroupingExamples.hpp"
#include "HintPairs.hpp"
#include "HumdrumChorale.hpp"
#include "Intervals.hpp"
#include "JsonIO.hpp"
#include "PatternKeys.hpp"
#include "Segmentation.hpp"

namespace choralesearch {

namespace {

using Matches = std::vector<const MatchReading*>;

// ---- Intervals and durations as they are grouped and shown ----

// "-P5", "+P4" and "-P12" as "+P4"; empty for a unison or an octave.
std::string intervalIgnoringOctave(const std::string& value) {
    const std::optional<IntervalParts> interval = parseMintValue(reduceMintValue(value));
    if (!interval || interval->quality.empty() || interval->number.empty()) return value;
    const int number = std::stoi(interval->number); // 1 to 8
    if ((number == 1 || number == 8) && interval->quality == "P") return "";
    if (number == 8) return interval->direction + interval->quality + "1";
    if (number < 5) return interval->direction + interval->quality + interval->number;
    return complementMintValue(interval->direction + interval->quality + interval->number).value_or(value);
}

// A duration as its note symbol: "4" as a quarter note, "2." as a dotted half note.
std::string noteSymbolOfDuration(const std::string& recip) {
    static const std::map<std::string, std::string> notes = {
        {"1", "\U0001D15D"}, {"2", "\U0001D15E"}, {"4", "\U0001D15F"}, {"8", "\U0001D160"}, {"16", "\U0001D161"}};
    const std::size_t dots = recip.find('.');
    const auto note = notes.find(recip.substr(0, dots));
    if (note == notes.end()) return recip;
    std::string symbol = note->second;
    if (dots != std::string::npos) {
        for (std::size_t i = dots; i < recip.size(); ++i) symbol += "\U0001D16D";
    }
    return symbol;
}

// A held note as shown: a tie (U+203F) hugging the interval next to it, "‿P1" or "+P5‿".
const std::string kHeldNoteSymbol = "‿";

// ---- Reading a match ----

// The notes a voice attacks as the search sees them, without the ornaments it skips.
std::vector<AttributeMatcher::Onset> onsetsSeenBySearch(const HumdrumChorale& chorale, const std::string& feature, std::size_t voice,
                                                        const Query& query) {
    const AttributeMatcher matcher(feature, {}, MatcherOptions{.metweightSkipUnclassified = query.metweightSkipUnclassified});
    return matcher.buildOnsets(chorale, voice);
}

// Whether the note on `line` repeats the pitch of the note on `previousLine`.
bool repeatsPitch(const HumdrumChorale& chorale, std::size_t voice, std::size_t previousLine, std::size_t line) {
    hum::HTp previous = chorale.tokenAtLine("kern", voice, static_cast<int>(previousLine));
    hum::HTp current = chorale.tokenAtLine("kern", voice, static_cast<int>(line));
    if (!previous || !current || previous->isRest() || current->isRest()) return false;
    return hum::Convert::kernToBase40(std::string(*previous)) == hum::Convert::kernToBase40(std::string(*current));
}

// What `voice` sounds on `line` in the spine of `feature`, the note it holds included.
std::string soundingValue(const HumdrumChorale& chorale, const std::string& feature, std::size_t voice, std::size_t line) {
    if (feature == "deg") return chorale.soundingDegreeAtLine(voice, static_cast<int>(line)).value_or("");
    hum::HTp token = chorale.soundingTokenAtLine(feature, voice, static_cast<int>(line));
    return token ? std::string(*token) : "";
}

// The intervals or scale degrees of the other voice across the match; kHeldNoteValue where it holds a
// note into it. As written, an interval is not replaced by its complement.
std::vector<std::string> notesInOwnRhythm(const FeatureRead& read, const FoundMatch& match, bool asWritten) {
    const bool readsIntervals = read.feature == "mint"; // the interval into the first note lies before the match
    std::vector<std::string> values;
    bool attacksFirstNote = false;
    bool attacksLastNote = false;
    for (const auto& onset : onsetsSeenBySearch(match.chorale, read.feature, *read.notesOfVoice, match.query)) {
        if (onset.token->isNull()) continue; // a note of an undefined key, which has no degree
        const auto line = static_cast<std::size_t>(onset.token->getLineNumber());
        if (line < match.firstLine()) continue;
        if (line > match.lastLine()) break;
        if (line == match.firstLine()) {
            attacksFirstNote = true;
            if (readsIntervals && match.firstLine() != match.lastLine()) continue;
        }
        std::string value = onset.mint ? *onset.mint : std::string(*onset.token);
        if (read.mintAllowIntervalComplementation && !asWritten) {
            value = intervalIgnoringOctave(value);
            if (value.empty()) continue; // a repeated note
        }
        attacksLastNote = line == match.lastLine();
        values.push_back(std::move(value));
    }
    if (!attacksFirstNote && !readsIntervals) {
        values.insert(values.begin(), soundingValue(match.chorale, read.feature, *read.notesOfVoice, match.firstLine()));
    }
    if (!attacksFirstNote) values.insert(values.begin(), kHeldNoteValue);
    if (!attacksLastNote) values.push_back(kHeldNoteValue);
    return values;
}

// The interval into the note on `line` as the search measured it, across the ornaments it skipped.
std::string intervalAsSearched(const FoundMatch& match, std::size_t line) {
    for (const auto& onset : onsetsSeenBySearch(match.chorale, "mint", match.result.voice, match.query)) {
        if (static_cast<std::size_t>(onset.token->getLineNumber()) != line) continue;
        return onset.mint ? *onset.mint : std::string(*onset.token);
    }
    return "";
}

// The value of `read` at `position`; empty for a note the voice holds, as the search finds none.
std::string valueAt(const FeatureRead& read, const FoundMatch& match, std::size_t position) {
    if (read.feature == "duration") return match.durationOfNoteAt(position);
    const std::size_t line = match.lineAt(position);
    if (read.feature == "mint" && match.query.metweightSkipUnclassified) return intervalAsSearched(match, line);
    if (read.feature == "key" || read.feature == "keyDeg" || read.feature == "mode") {
        const KeyContext* keyContext = match.chorale.keyContextAtLine(static_cast<int>(line));
        if (!keyContext) return "";
        return read.feature == "key" ? keyContext->key : read.feature == "keyDeg" ? keyContext->keyDeg : keyContext->mode;
    }
    if (read.voice) return soundingValue(match.chorale, read.feature, *read.voice, line);
    // The spines of the hint pairs and of fb belong to the bass.
    const std::size_t spineVoice = isHintPairFeature(read.feature) || read.feature == "fb" ? 1 : match.result.voice;
    hum::HTp token = match.chorale.tokenAtLine(read.feature, spineVoice, static_cast<int>(line));
    return token ? std::string(*token) : "";
}

// The part of a value that `read` names: "+M2" as "+" for mint.direction; empty where it has none.
std::string partOfValue(const FeatureRead& read, const std::string& value) {
    if (read.part.empty()) return value;
    if (read.feature == "mint") {
        const std::optional<IntervalParts> interval = parseMintValue(value);
        if (!interval || interval->number.empty()) return "";
        if (read.part == "direction") return interval->direction.empty() ? kNoDirection : interval->direction;
        if (read.part == "number") return interval->number;
        return interval->quality + interval->number;
    }
    if (read.feature == "fb") { // the numbers of its figures
        std::string numbers;
        std::istringstream figures(value);
        for (std::string figure; figures >> figure;) {
            if (const std::optional<FbValue> parsed = parseFbValue(figure)) numbers += (numbers.empty() ? "" : " ") + parsed->figure;
        }
        return numbers;
    }
    const std::optional<FbValue> interval = parseFbValue(value); // the number of a hint pair
    return interval ? interval->figure : "";
}

std::vector<std::string> withoutHeldNotes(std::vector<std::string> values) {
    values.erase(std::remove(values.begin(), values.end(), kHeldNoteValue), values.end());
    return values;
}

// The values of `read` at the match, compared as it asks and put into its categories; as written,
// without the categories and complements and with the held notes.
std::vector<std::string> valuesOf(const FeatureRead& read, const FoundMatch& match, bool asWritten) {
    std::vector<std::string> values;
    if (read.notesOfVoice) {
        values = notesInOwnRhythm(read, match, asWritten);
        if (!asWritten) values = withoutHeldNotes(values);
    } else {
        for (std::size_t position : positionsStartingANote(read, match.notes)) values.push_back(valueAt(read, match, position));
    }
    for (std::string& value : values) {
        if (value.empty() || value == kHeldNoteValue) continue; // a held note has no value
        if (isHintPairFeature(read.feature) && match.query.hintReduceCompound) value = reduceHintInterval(value);
        if (read.ignoreQuality && (read.feature == "mint" || isHintPairFeature(read.feature))) value = withoutQuality(value);
        value = partOfValue(read, value);
        if (!read.categories.empty() && !asWritten && !value.empty()) value = read.categories.categoryNameFor(value);
    }
    return values;
}

LevelValues valuesOfReads(const std::vector<FeatureRead>& reads, const FoundMatch& match, bool asWritten) {
    LevelValues values;
    for (const FeatureRead& read : reads) values.push_back(valuesOf(read, match, asWritten));
    return values;
}

bool anyReadGroupsSeveralValues(const std::vector<FeatureRead>& reads) {
    return std::any_of(reads.begin(), reads.end(), [](const FeatureRead& read) { return read.groupsSeveralValues(); });
}

MatchReading readMatch(const FoundMatch& match, const GroupQuery& groupQuery, const std::set<std::size_t>& voicesReadInOwnRhythm) {
    MatchReading reading;
    reading.result = match.result;
    for (const GroupingLevel& level : groupQuery.levels) {
        LevelValues values = valuesOfReads(level.reads, match, false);
        reading.writtenValuesByLevel.push_back(anyReadGroupsSeveralValues(level.reads) ? valuesOfReads(level.reads, match, true) : values);
        reading.valuesByLevel.push_back(std::move(values));
    }
    reading.notes = match.notes;
    // Only where examples are shown, as it walks the score.
    if (groupQuery.examples.maxCount != 0) reading.example = exampleOf(match, voicesReadInOwnRhythm);
    return reading;
}

// ---- Labels ----

std::string valueAsShown(const FeatureRead& read, const std::string& value) {
    if (value.empty()) return ".";
    if (value == kHeldNoteValue) return kHeldNoteSymbol;
    return read.feature == "duration" ? noteSymbolOfDuration(value) : value;
}

// The values of a read in one string: "-M2 +m2", a tie hugging the interval next to it.
std::string joinedValues(const std::vector<std::string>& shownValues) {
    std::string text;
    for (const std::string& value : shownValues) {
        const bool tiedBefore = text.size() >= kHeldNoteSymbol.size() && text.compare(text.size() - kHeldNoteSymbol.size(), std::string::npos, kHeldNoteSymbol) == 0;
        const bool ties = value == kHeldNoteSymbol || tiedBefore;
        if (!text.empty() && !ties) text += " ";
        text += value;
    }
    return text;
}

// A key as a Roman numeral, small where its mode has a minor third: "V", "vi", "♭III", "i (dorian)".
std::string keyAsNumeral(const std::string& keyDeg, const std::string& mode) {
    static const std::vector<std::string> numerals = {"I", "II", "III", "IV", "V", "VI", "VII"};
    if (keyDeg.empty() || keyDeg.front() < '1' || keyDeg.front() > '7') return kUndefinedKey;
    std::string numeral = numerals[static_cast<std::size_t>(keyDeg.front() - '1')];
    const bool minorThird = mode == "minor" || mode == "dorian" || mode == "phrygian" || mode == "locrian";
    if (minorThird) std::transform(numeral.begin(), numeral.end(), numeral.begin(), [](unsigned char c) { return std::tolower(c); });
    std::string alteration;
    for (char sign : keyDeg.substr(1)) alteration += sign == '-' ? "♭" : "♯";
    return alteration + numeral + (mode == "major" || mode == "minor" ? "" : " (" + mode + ")");
}

// The keys a level reads by keyDeg and mode at the same positions, from one to the next: "I → vi".
std::optional<std::string> labelOfKeys(const std::vector<FeatureRead>& reads, const LevelValues& values) {
    if (reads.size() != 2 || reads[0].feature != "keyDeg" || reads[1].feature != "mode") return std::nullopt;
    if (reads[0].positions != reads[1].positions || !reads[0].categories.empty() || !reads[1].categories.empty()) return std::nullopt;
    std::string label;
    for (std::size_t i = 0; i < values[0].size() && i < values[1].size(); ++i) {
        label += (label.empty() ? "" : " → ") + keyAsNumeral(values[0][i], values[1][i]);
    }
    return label;
}

// The values of each read in turn: "-M2 +m2 · s w"; chords, of several figures each, set apart: "6 5 3, 5 3".
std::string labelByRead(const std::vector<FeatureRead>& reads, const LevelValues& values) {
    std::string label;
    for (std::size_t r = 0; r < values.size(); ++r) {
        std::vector<std::string> shownValues;
        for (const std::string& value : values[r]) {
            if (reads[r].feature == "fb" && !shownValues.empty()) shownValues.back() += ",";
            shownValues.push_back(valueAsShown(reads[r], value));
        }
        label += (label.empty() ? "" : " · ") + joinedValues(shownValues);
    }
    return label;
}

// The values note by note as a melody reads, the interval into a note before its duration:
// "(quarter note) -M2 (half note)".
std::string labelFollowingNotes(const std::vector<FeatureRead>& reads, const LevelValues& values, const MatchNotes& notes) {
    std::map<std::size_t, std::vector<std::string>> shownByNote;
    for (const bool durations : {false, true}) {
        for (std::size_t r = 0; r < reads.size(); ++r) {
            if ((reads[r].feature == "duration") != durations) continue;
            const std::vector<std::size_t> positions = positionsStartingANote(reads[r], notes);
            for (std::size_t i = 0; i < values[r].size() && i < positions.size(); ++i) {
                shownByNote[notes.noteIndexOfPosition[positions[i]]].push_back(valueAsShown(reads[r], values[r][i]));
            }
        }
    }
    std::vector<std::string> shownValues;
    for (const auto& [note, shown] : shownByNote) shownValues.insert(shownValues.end(), shown.begin(), shown.end());
    return joinedValues(shownValues);
}

// The values of each position in turn, those of its reads joined: "7:6 3 · 1:5 3", and from key to key "1:minor → 5:major".
std::string labelByPosition(const std::vector<FeatureRead>& reads, const LevelValues& values) {
    const bool readsKeys = std::any_of(reads.begin(), reads.end(), [](const FeatureRead& read) { return read.feature == "keyDeg"; });
    std::string label;
    for (std::size_t i = 0; i < values.front().size(); ++i) {
        std::string atPosition;
        for (std::size_t r = 0; r < values.size() && i < values[r].size(); ++r) {
            atPosition += (atPosition.empty() ? "" : ":") + valueAsShown(reads[r], values[r][i]);
        }
        label += (label.empty() ? "" : readsKeys ? " → " : " · ") + atPosition;
    }
    return label;
}

// The label of a group: its values as shown, following `notes` where a read of the durations lets them.
std::string labelOf(const GroupingLevel& level, const LevelValues& values, const MatchNotes& notes) {
    const std::vector<FeatureRead>& reads = level.reads;
    if (level.labelGrouping == "position") return labelByPosition(reads, values);
    if (level.labelGrouping == "read") return labelByRead(reads, values);
    if (const std::optional<std::string> keys = labelOfKeys(reads, values)) return *keys;
    const auto readsDurations = [](const FeatureRead& read) { return read.feature == "duration"; };
    const auto readsNotesOfVoice = [](const FeatureRead& read) { return read.notesOfVoice.has_value(); };
    const bool followsNotes = !notes.noteIndexOfPosition.empty() && std::any_of(reads.begin(), reads.end(), readsDurations) &&
                              std::none_of(reads.begin(), reads.end(), readsNotesOfVoice);
    return followsNotes ? labelFollowingNotes(reads, values, notes) : labelByRead(reads, values);
}

// ---- Building the groups ----

// The matches by the values `valuesOf` picks of each, in the order of the values.
template <typename ValuesOf>
std::map<LevelValues, Matches> matchesByValues(const Matches& matches, ValuesOf valuesOf) {
    std::map<LevelValues, Matches> byValues;
    for (const MatchReading* match : matches) byValues[valuesOf(*match)].push_back(match);
    return byValues;
}

std::size_t choraleCountOf(const Matches& matches) {
    std::set<std::string> choraleIds;
    for (const MatchReading* match : matches) choraleIds.insert(match->result.choraleId);
    return choraleIds.size();
}

// The most matches first, then the most chorales; ties keep the order of the values.
std::vector<const Matches*> mostFrequentFirst(const std::map<LevelValues, Matches>& byValues) {
    std::vector<std::pair<const Matches*, std::size_t>> ranked; // with the chorale count
    for (const auto& [values, matches] : byValues) ranked.emplace_back(&matches, choraleCountOf(matches));
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        if (a.first->size() != b.first->size()) return a.first->size() > b.first->size();
        return a.second > b.second;
    });
    std::vector<const Matches*> order;
    for (const auto& [matches, choraleCount] : ranked) order.push_back(matches);
    return order;
}

// As the search lists them: all of one query, which needs no id.
Results resultsOf(const Matches& matches) {
    Results results;
    for (const MatchReading* match : matches) {
        results.push_back(match->result);
        results.back().queryId.reset();
    }
    return results;
}

bool answerWithTheSameNotes(const Matches& matches) {
    return std::all_of(matches.begin(), matches.end(), [&](const MatchReading* match) { return match->notes == matches.front()->notes; });
}

// The query that finds exactly the matches of a group of `level`, which share the values of the
// levels down to it.
std::optional<Query> queryOfGroup(const GroupQuery& groupQuery, const Matches& matches, std::size_t level) {
    if (!answerWithTheSameNotes(matches)) return std::nullopt;
    const MatchReading& first = *matches.front();
    GroupMatchQueryBuilder builder(groupQuery.query, first.notes);
    for (std::size_t l = 0; l < level; ++l) builder.askForLevel(groupQuery.levels[l].reads, first.valuesByLevel[l], false);
    return builder.query();
}

// The same for a member of a group of `level`: read as written at that level.
std::optional<Query> queryOfMember(const GroupQuery& groupQuery, const Matches& matches, std::size_t level) {
    if (!answerWithTheSameNotes(matches)) return std::nullopt;
    const MatchReading& first = *matches.front();
    GroupMatchQueryBuilder builder(groupQuery.query, first.notes);
    for (std::size_t l = 0; l + 1 < level; ++l) builder.askForLevel(groupQuery.levels[l].reads, first.valuesByLevel[l], false);
    builder.askForLevel(groupQuery.levels[level - 1].reads, first.writtenValuesByLevel[level - 1], true);
    return builder.query();
}

Group buildGroup(const GroupQuery& groupQuery, const Matches& matches, std::size_t level);

// The members of a group of several values, the most frequent first. A category keeps its name,
// any other group is named after its most frequent member, without its held notes, and the group
// shows the preferred example of each member.
void addMembers(Group& group, const GroupQuery& groupQuery, const Matches& matches, std::size_t level) {
    const GroupingLevel& ownLevel = groupQuery.levels[level - 1];
    const std::map<LevelValues, Matches> byWrittenValues =
        matchesByValues(matches, [&](const MatchReading& match) { return match.writtenValuesByLevel[level - 1]; });
    const std::vector<const Matches*> members = mostFrequentFirst(byWrittenValues);
    for (const Matches* member : members) {
        const LevelValues& values = member->front()->writtenValuesByLevel[level - 1];
        group.members.push_back({values, labelOf(ownLevel, values, {}), member->size(), choraleCountOf(*member),
                                 queryOfMember(groupQuery, *member, level)});
        if (!group.members.back().query) group.members.back().matches = resultsOf(*member);
    }
    const bool readsCategories = std::any_of(ownLevel.reads.begin(), ownLevel.reads.end(),
                                             [](const FeatureRead& read) { return !read.categories.empty(); });
    if (!readsCategories) {
        LevelValues spelling = group.members.front().values;
        for (std::vector<std::string>& values : spelling) values = withoutHeldNotes(values);
        group.label = labelOf(ownLevel, spelling, {});
    }
    // A group of one value is its own member, unless the member tells something the group does not.
    if (group.members.size() == 1 && group.members.front().label == group.label) {
        group.query = group.members.front().query;
        group.members.clear();
        return;
    }
    group.examples.clear();
    const std::size_t shown = groupQuery.examples.maxCountFor(members.size());
    for (std::size_t i = 0; i < shown; ++i) {
        group.examples.push_back(preferredExampleOf(*members[i]));
        group.examples.back().groupLabel = group.members[i].label;
    }
}

// The groups of the next level, the most frequent first, as many as the level keeps. A group
// with groups below it shows the first example of each.
void addGroupsBelow(Group& group, const GroupQuery& groupQuery, const Matches& matches, std::size_t level) {
    const GroupingLevel& nextLevel = groupQuery.levels[level];
    const std::map<LevelValues, Matches> byValues =
        matchesByValues(matches, [&](const MatchReading& match) { return match.valuesByLevel[level]; });
    for (const Matches* below : mostFrequentFirst(byValues)) {
        if (!nextLevel.keeps(below->size(), group.groups.size())) {
            group.omittedMatchCount += below->size();
            continue;
        }
        group.groups.push_back(buildGroup(groupQuery, *below, level + 1));
    }
    if (group.groups.empty()) return;
    group.examples.clear();
    for (const Group& groupBelow : group.groups) {
        if (groupBelow.examples.empty()) continue;
        group.examples.push_back(groupBelow.examples.front());
        group.examples.back().groupLabel = groupBelow.label;
    }
    group.examples.resize(groupQuery.examples.maxCountFor(group.examples.size()));
}

// The group of `matches`, which share the values of the levels down to `level` (0 for the root),
// with its groups down to the last level.
Group buildGroup(const GroupQuery& groupQuery, const Matches& matches, std::size_t level) {
    Group group;
    group.matchCount = matches.size();
    group.choraleCount = choraleCountOf(matches);
    group.examples = chooseExamples(matches, groupQuery.examples);
    if (level == 0) {
        group.query = groupQuery.query;
        group.query->id.reset();
    } else {
        const GroupingLevel& ownLevel = groupQuery.levels[level - 1];
        const MatchReading& first = *matches.front();
        group.values = first.valuesByLevel[level - 1];
        group.label = labelOf(ownLevel, group.values, first.notes);
        group.query = queryOfGroup(groupQuery, matches, level);
        if (anyReadGroupsSeveralValues(ownLevel.reads)) addMembers(group, groupQuery, matches, level);
        const bool everyMemberAsked = !group.members.empty() && std::all_of(group.members.begin(), group.members.end(),
                                                                            [](const GroupMember& member) { return member.query.has_value(); });
        if (!group.query && !everyMemberAsked) group.matches = resultsOf(matches);
    }
    if (level < groupQuery.levels.size()) addGroupsBelow(group, groupQuery, matches, level);
    return group;
}

} // namespace

FoundMatch::FoundMatch(const HumdrumChorale& chorale, const Query& query, const Result& result)
    : chorale(chorale), query(query), result(result) {
    std::vector<std::size_t>& noteIndex = notes.noteIndexOfPosition;
    for (std::size_t p = 0; p < result.positionOnsets.size(); ++p) notes.repeatsAtPosition.push_back(query.pattern[p].repeat.has_value());
    for (std::size_t p = 0; p < result.positionOnsets.size(); ++p) {
        if (p == 0) {
            noteIndex.push_back(0);
            continue;
        }
        const std::size_t previousLine = lineAt(p - 1);
        const std::size_t line = lineAt(p);
        const bool splitNote = query.durationAllowSplitNotes && query.pattern[p - 1].keys.count("duration") &&
                               query.pattern[p].keys.count("duration") && repeatsPitch(chorale, result.voice, previousLine, line);
        const bool besideARun = notes.repeatsAtPosition[p - 1] || notes.repeatsAtPosition[p];
        const bool sameNote = !besideARun && (line == previousLine || splitNote);
        noteIndex.push_back(noteIndex.back() + (sameNote ? 0 : 1));
    }
    for (std::size_t p = 0; p < noteIndex.size(); ++p) {
        if (p > 0 && noteIndex[p] == noteIndex[p - 1]) continue;
        if (notes.repeatsAtPosition[p]) {
            notes.noteDurations.push_back("");
            continue;
        }
        bool durationAsked = false;
        for (std::size_t q = p; q < noteIndex.size() && noteIndex[q] == noteIndex[p]; ++q) {
            durationAsked = durationAsked || query.pattern[q].keys.count("duration");
        }
        notes.noteDurations.push_back(durationAsked ? durationOfNoteAt(p) : "");
    }
}

std::size_t FoundMatch::lastLine() const {
    if (query.feature == "key") return result.endLineNumber; // a key region ends lines after its onset
    for (std::size_t p = result.positionOnsets.size(); p-- > 0;) {
        const PositionOnset& onset = result.positionOnsets[p];
        if (onset.onsetCount == 0) continue;
        return notes.repeatsAtPosition[p] ? onset.endLine : onset.line;
    }
    return lineAt(0);
}

std::string FoundMatch::durationOfNoteAt(std::size_t position) const {
    const std::vector<std::size_t>& noteIndex = notes.noteIndexOfPosition;
    hum::HumNum duration(0);
    for (std::size_t p = position; p < noteIndex.size() && noteIndex[p] == noteIndex[position]; ++p) {
        duration += result.positionOnsets[p].duration;
    }
    return duration > 0 ? hum::Convert::durationToRecip(duration) : "";
}

std::vector<std::size_t> positionsStartingANote(const FeatureRead& read, const MatchNotes& notes) {
    const std::vector<std::size_t>& noteIndexOfPosition = notes.noteIndexOfPosition;
    std::vector<std::size_t> positions;
    for (std::size_t position = 0; position < noteIndexOfPosition.size(); ++position) {
        const bool readHere = read.positions.empty() ||
                              std::find(read.positions.begin(), read.positions.end(), position) != read.positions.end();
        const bool startsNote = position == 0 || noteIndexOfPosition[position] != noteIndexOfPosition[position - 1];
        if (readHere && startsNote && !notes.repeatsAtPosition[position]) positions.push_back(position);
    }
    return positions;
}

void validateReadPositions(const GroupQuery& groupQuery) {
    const std::vector<PatternPosition>& pattern = groupQuery.query.pattern;
    for (const GroupingLevel& level : groupQuery.levels) {
        for (const FeatureRead& read : level.reads) {
            if (read.notesOfVoice) continue;
            for (std::size_t position : read.positions) {
                if (pattern[position].repeat) {
                    throw std::invalid_argument("a read of position " + std::to_string(position) + ", which repeats and has no single value");
                }
            }
            const bool allRepeat = std::all_of(pattern.begin(), pattern.end(), [](const PatternPosition& p) { return p.repeat.has_value(); });
            if (read.positions.empty() && allRepeat) throw std::invalid_argument("a read of every position, all of which repeat");
        }
    }
}

GroupQuery applyVariant(const GroupQuery& groupQuery, const GroupQueryVariant& variant) {
    GroupQuery varied = groupQuery;
    varied.variants.clear();
    if (!variant.pattern.empty() || !variant.choraleFilter.empty()) {
        nlohmann::json query = queryToJson(groupQuery.query);
        for (std::size_t position = 0; position < variant.pattern.size(); ++position) {
            for (const auto& [key, value] : variant.pattern[position].items()) query["pattern"][position][key] = value;
        }
        for (const auto& [field, value] : variant.choraleFilter.items()) query["choraleFilter"][field] = value;
        varied.query = queryFromJson(query);
        validateReadPositions(varied);
    }
    if (variant.ignoreQuality) {
        for (GroupingLevel& level : varied.levels) {
            for (FeatureRead& read : level.reads) read.ignoreQuality = true;
        }
    }
    return varied;
}

Group groupMatchesInCorpus(const CorpusSearch& search, const GroupQuery& groupQuery) {
    std::set<std::size_t> voicesReadInOwnRhythm;
    for (const GroupingLevel& level : groupQuery.levels) {
        for (const FeatureRead& read : level.reads) {
            if (read.notesOfVoice) voicesReadInOwnRhythm.insert(*read.notesOfVoice);
        }
    }
    std::vector<MatchReading> readings;
    search.forEachMatch({groupQuery.query}, [&](const HumdrumChorale& chorale, const Result& result) {
        readings.push_back(readMatch(FoundMatch(chorale, groupQuery.query, result), groupQuery, voicesReadInOwnRhythm));
    });
    Matches all;
    for (const MatchReading& reading : readings) all.push_back(&reading);
    return buildGroup(groupQuery, all, 0);
}

} // namespace choralesearch
