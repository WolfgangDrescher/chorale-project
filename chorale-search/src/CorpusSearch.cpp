#include "CorpusSearch.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "AttributeMatcher.hpp"
#include "FileDispatcher.hpp"
#include "HintPairs.hpp"
#include "HumdrumChorale.hpp"
#include "HumdrumUtils.hpp"
#include "PatternKeys.hpp"
#include "PatternRepeat.hpp"
#include "PositionReference.hpp"
#include "VoiceMap.hpp"
#include "VoiceReference.hpp"

namespace fs = std::filesystem;

namespace choralesearch {

namespace {

MatcherOptions matcherOptions(const Query& query) {
    return MatcherOptions{
        .mintStartAtPreviousToken = query.mintStartAtPreviousToken,
        .mintAllowIntervalComplementation = query.mintAllowIntervalComplementation,
        .fbCompareExactChord = query.fbCompareExactChord,
        .kernIgnoreOctave = query.kernIgnoreOctave,
        .hintReduceCompound = query.hintReduceCompound,
        .durationAllowSplitNotes = query.durationAllowSplitNotes,
        .durationAllowMergedNotes = query.durationAllowMergedNotes,
        .metweightSkipUnclassified = query.metweightSkipUnclassified,
        .skipOverlappingMatches = query.skipOverlappingMatches,
        .regolaTags = query.regolaTags,
        .keySplitAtPhrases = query.keySplitAtPhrases,
    };
}

// A group's own options are overrides -- nullopt falls back to the top-level query's own value
// of the same name, not an independent default.
MatcherOptions matcherOptions(const Query& query, const SimultaneousGroup& group) {
    return MatcherOptions{
        .mintStartAtPreviousToken = group.mintStartAtPreviousToken.value_or(query.mintStartAtPreviousToken),
        .mintAllowIntervalComplementation =
            group.mintAllowIntervalComplementation.value_or(query.mintAllowIntervalComplementation),
        .fbCompareExactChord = group.fbCompareExactChord.value_or(query.fbCompareExactChord),
        .kernIgnoreOctave = group.kernIgnoreOctave.value_or(query.kernIgnoreOctave),
        .hintReduceCompound = group.hintReduceCompound.value_or(query.hintReduceCompound),
        .durationAllowSplitNotes = group.durationAllowSplitNotes.value_or(query.durationAllowSplitNotes),
        .durationAllowMergedNotes = group.durationAllowMergedNotes.value_or(query.durationAllowMergedNotes),
        .metweightSkipUnclassified = group.metweightSkipUnclassified.value_or(query.metweightSkipUnclassified),
        .regolaTags = group.regolaTags.value_or(query.regolaTags),
        .keySplitAtPhrases = group.keySplitAtPhrases.value_or(query.keySplitAtPhrases),
    };
}

// simultaneousAlignment is resolved the same way, but it isn't a MatcherOptions field: it
// decides which of a group's match positions must line up with the primary match, which is
// this file's own job rather than anything the matcher does.
struct ResolvedSimultaneousGroup {
    std::vector<AttributeMatch> matches;
    bool checkStart;
    bool checkEnd;
    bool readsLyrics = false;
    // Set for a group that repeats a position and has to end with the match: it is searched for each match anew,
    // since on its own a repeat could stop or go on elsewhere than where the match ends.
    std::optional<AttributeMatcher> matcher;
    std::vector<std::size_t> voices;
    // What `matcher` found, by where its matches had to begin, if they had to, and end: many matches of the query
    // end in the same place.
    mutable std::map<std::pair<std::optional<hum::HumNum>, hum::HumNum>, std::vector<AttributeMatch>> searched;

    std::vector<AttributeMatch> matchesLinedUpWith(const HumdrumChorale& chorale, const MatchCandidate& match) const {
        std::vector<AttributeMatch> lined;
        if (matcher) {
            const MatchConditions conditions{.start = checkStart ? std::optional(match.startPosition) : std::nullopt, .end = match.endPosition};
            const auto [found, isNew] = searched.try_emplace({conditions.start, *conditions.end});
            if (isNew) {
                for (std::size_t voice : voices) {
                    for (AttributeMatch& m : matcher->findAll(chorale, voice, conditions)) found->second.push_back(std::move(m));
                }
            }
            return found->second;
        }
        for (const AttributeMatch& candidate : matches) {
            if (checkStart && candidate.startPosition != match.startPosition) continue;
            if (checkEnd && candidate.endPosition != match.endPosition) continue;
            lined.push_back(candidate);
        }
        return lined;
    }
};

// A key region belongs to all voices, so a search driven by key reads it once, in the soprano.
std::vector<std::size_t> voicesToSearch(const HumdrumChorale& chorale, const std::string& feature, const std::string& voices) {
    if (feature == "key") return {chorale.voiceCount()};
    return resolveVoices(voices);
}

ResolvedSimultaneousGroup resolveSimultaneousGroup(const HumdrumChorale& chorale, const Query& query,
                                                    const SimultaneousGroup& group) {
    ResolvedSimultaneousGroup resolved;
    std::string alignment = group.simultaneousAlignment.value_or(query.simultaneousAlignment);
    resolved.checkStart = alignment != "end";
    resolved.checkEnd = alignment != "start";

    if (!chorale.hasFeature(group.feature)) return resolved;

    AttributeMatcher matcher(group.feature, group.pattern, matcherOptions(query, group));
    resolved.readsLyrics = matcher.readsLyrics();
    if (resolved.checkEnd && matcher.hasRepeats()) {
        resolved.matcher = std::move(matcher);
        resolved.voices = voicesToSearch(chorale, group.feature, group.voices);
        return resolved;
    }
    for (std::size_t voice : voicesToSearch(chorale, group.feature, group.voices)) {
        for (const auto& m : matcher.findAll(chorale, voice)) resolved.matches.push_back(m);
    }
    return resolved;
}

// The matches of each group that line up with a match of the query, in a verse it holds in.
struct LinedUpGroupMatches {
    std::vector<std::vector<AttributeMatch>> matchesPerGroup;
    VerseSet verses = VerseSet::all();
    bool readsLyrics = false;
};

// nullopt where a group has no match that lines up with `match`.
std::optional<LinedUpGroupMatches> groupMatchesLinedUpWith(const HumdrumChorale& chorale,
                                                           const std::vector<ResolvedSimultaneousGroup>& groups,
                                                           const MatchCandidate& match) {
    LinedUpGroupMatches linedUp{.verses = match.verses};
    for (const ResolvedSimultaneousGroup& group : groups) {
        std::vector<AttributeMatch> lined = group.matchesLinedUpWith(chorale, match);
        std::erase_if(lined, [&](const AttributeMatch& m) { return (m.verses & linedUp.verses).empty(); });
        if (lined.empty()) return std::nullopt;
        VerseSet groupVerses = VerseSet::none();
        for (const AttributeMatch& m : lined) groupVerses |= m.verses;
        linedUp.verses &= groupVerses;
        linedUp.readsLyrics = linedUp.readsLyrics || group.readsLyrics;
        linedUp.matchesPerGroup.push_back(std::move(lined));
    }
    return linedUp;
}

// The files a run has to open: those whose chorale id matches the filter of at least one query. Any other
// is skipped without being parsed. (What else a filter asks is only known once a chorale is loaded, see runOne.)
std::vector<fs::path> filesWithMatchingId(std::vector<fs::path> files, const std::vector<Query>& queries) {
    files.erase(std::remove_if(files.begin(), files.end(),
                               [&](const fs::path& file) {
                                   const std::string id = file.stem().string();
                                   return std::none_of(queries.begin(), queries.end(), [&](const Query& query) {
                                       return query.choraleFilter.matchesId(id);
                                   });
                               }),
                files.end());
    return files;
}

// Whether the chorale has what drives a query: the spine of `feature`, or for a set of voice pairs ("hint-**")
// the spine of one of its pairs.
bool hasDrivingFeature(const HumdrumChorale& chorale, const std::string& feature) {
    if (!isHintPairWildcardKey(feature)) return chorale.hasFeature(feature);
    const std::vector<std::string> pairs = expandHintPairKey(feature);
    return std::any_of(pairs.begin(), pairs.end(), [&](const std::string& pair) { return chorale.hasFeature(pair); });
}

// `text` with every `from` in it replaced by `to`.
std::string replaceAll(std::string text, const std::string& from, const std::string& to) {
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
    return text;
}

// The voices of a pair ("hint-14": 1 and 4) in place of "@lower" and "@upper".
std::string voicesOfPair(const std::string& voices, const std::string& pair) {
    return replaceAll(replaceAll(voices, "@lower", pair.substr(5, 1)), "@upper", pair.substr(6, 1));
}

// A pattern with the pair in place of hint-@pair, the interval of the pair being searched, also when negated, in a
// part ("hint-@pair.number") and in a position reference ("#1.hint-@pair").
std::vector<PatternPosition> patternOfPair(const std::vector<PatternPosition>& pattern, const std::string& pair) {
    std::vector<PatternPosition> pairPattern;
    for (const PatternPosition& position : pattern) {
        PatternPosition pairPosition;
        pairPosition.repeat = position.repeat;
        pairPosition.subPattern = patternOfPair(position.subPattern, pair);
        for (const auto& [key, values] : position.keys) {
            std::vector<PatternValue>& pairValues = pairPosition.keys[isPairSearchedKey(key) ? replaceAll(key, kPairSearchedKey, pair) : key];
            pairValues = values;
            for (PatternValue& value : pairValues) {
                if (value.isPositionReference()) value.text = replaceAll(value.text, kPairSearchedKey, pair);
            }
        }
        pairPattern.push_back(std::move(pairPosition));
    }
    return pairPattern;
}

// The query for one pair of the voice pairs that drive `query`: driven by the spine of the pair, with the voices of
// the pair for "@lower" and "@upper" in its voices and in those of its groups. The chorale is already known to
// pass the filter, and the limit is that of the whole query.
Query queryOfPair(const Query& query, const std::string& pair) {
    Query pairQuery = query;
    pairQuery.feature = pair;
    // Voices that name neither voice of the pair are all of them (see JsonIO.cpp): the spine of a pair is the same
    // whichever voice reads it, so it is read once.
    pairQuery.voices = query.voices.find('@') == std::string::npos ? pair.substr(6, 1) : voicesOfPair(query.voices, pair);
    pairQuery.pattern = patternOfPair(query.pattern, pair);
    pairQuery.choraleFilter = ChoraleFilter();
    pairQuery.limit.reset();
    for (SimultaneousGroup& group : pairQuery.simultaneousWith) {
        group.voices = voicesOfPair(group.voices, pair);
        group.pattern = patternOfPair(group.pattern, pair);
    }
    return pairQuery;
}

// The other voice a hint-<voice> key compares the voice searched with ("hint-2": 2), possibly negated ("!hint-2"),
// or 0 for any other key.
std::size_t otherVoiceOfHintKey(const std::string& key) {
    const std::string bare = key.substr(!key.empty() && key[0] == '!' ? 1 : 0);
    const bool voiceKey = bare.size() == 6 && bare.rfind("hint-", 0) == 0 && bare[5] >= '1' && bare[5] <= '4';
    return voiceKey ? static_cast<std::size_t>(bare[5] - '0') : 0;
}

// The voices of the figures an fb key asks for, on a line: those above the bass whose interval with it is a figure of
// one of the values of the key.
std::vector<std::size_t> voicesOfFbFigures(const HumdrumChorale& chorale, std::size_t line,
                                           const std::vector<PatternValue>& values) {
    std::vector<std::size_t> voices;
    for (std::size_t voice = 2; voice <= chorale.voiceCount(); ++voice) {
        hum::HTp token = chorale.tokenAtLine("hint-1" + std::to_string(voice), 1, static_cast<int>(line));
        if (!token) continue;
        const std::string interval = *token;
        const bool figured = std::any_of(values.begin(), values.end(), [&](const PatternValue& value) {
            if (value.hasComparisonOperator()) return false;
            std::istringstream figures(value.text);
            for (std::string figure; figures >> figure;) {
                if (fbFigureMatchesInterval(figure, interval)) return true;
            }
            return false;
        });
        if (figured) voices.push_back(voice);
    }
    return voices;
}

// Both voices of each pair of a set ("hint-1*") whose interval on a line matches `values`; none for "*", as with fb.
std::vector<std::size_t> voicesOfHintPairsMatching(const HumdrumChorale& chorale, std::size_t line,
                                                   const std::string& key, const std::vector<PatternValue>& values,
                                                   bool reduceCompound) {
    std::vector<std::size_t> voices;
    if (std::any_of(values.begin(), values.end(), [](const PatternValue& value) { return value.text == "*"; })) {
        return voices;
    }
    for (const std::string& pair : expandHintPairKey(key)) {
        hum::HTp token = chorale.tokenAtLine(pair, 1, static_cast<int>(line));
        if (!token || !hintInList(values, std::string(*token), reduceCompound)) continue;
        for (std::size_t voice : voicesOfHintPair(pair)) {
            if (std::find(voices.begin(), voices.end(), voice) == voices.end()) voices.push_back(voice);
        }
    }
    return voices;
}

// An onset where the match checked keys, with the keys checked there.
struct CheckedOnset {
    PositionOnset onset;
    AttributeMap keys;
};

// Where the match checked which keys: each position at its onset, a position that repeats at each onset it took,
// with the keys of the position of its subPattern that took it and those around it.
std::vector<CheckedOnset> checkedOnsets(const AttributeMatch& match, const std::vector<PatternPosition>& pattern) {
    std::vector<CheckedOnset> checked;
    for (std::size_t position = 0; position < pattern.size() && position < match.positionOnsets.size(); ++position) {
        if (!pattern[position].repeat) checked.push_back({match.positionOnsets[position], pattern[position].keys});
    }
    for (const RepeatedOnset& onset : match.repeatedOnsets) {
        const PatternPosition* written = &pattern[onset.path[0]];
        AttributeMap keys = written->keys;
        for (std::size_t depth = 1; depth < onset.path.size(); ++depth) {
            written = &written->subPattern[onset.path[depth]];
            AttributeMap innerKeys = written->keys;
            addMissingKeys(innerKeys, keys);
            keys = std::move(innerKeys);
        }
        checked.push_back({{.line = onset.line, .position = onset.position}, std::move(keys)});
    }
    return checked;
}

// The voices a match spans from its start to its end, by the feature it was found with: both voices of the spine of a
// pair, none for fb, whose spine is no voice's own, all voices for a key region, and otherwise the voice searched.
std::vector<std::size_t> voicesSpannedByMatch(const HumdrumChorale& chorale, const AttributeMatch& attributeMatch,
                                              const std::string& feature) {
    const std::vector<std::size_t> pair = voicesOfHintPair(feature);
    if (!pair.empty()) return pair;
    if (feature == "fb") return {};
    if (feature == "key") {
        std::vector<std::size_t> voices(chorale.voiceCount());
        std::iota(voices.begin(), voices.end(), 1);
        return voices;
    }
    return {attributeMatch.voice};
}

// The stretches of a match its pattern does not ask for: the onsets a repeat took that may be empty, or one around
// it in a subPattern.
std::vector<LineRange> findGaps(const AttributeMatch& match, const std::vector<PatternPosition>& pattern) {
    std::vector<LineRange> gaps;
    std::optional<std::size_t> lastGapOnset;
    for (const RepeatedOnset& onset : match.repeatedOnsets) {
        const std::vector<PatternPosition>* positions = &pattern;
        bool inGap = false;
        for (std::size_t index : onset.path) {
            const PatternPosition& written = (*positions)[index];
            inGap = inGap || (written.repeat && mayBeEmpty(*written.repeat));
            positions = &written.subPattern;
        }
        if (!inGap) continue;
        if (lastGapOnset && *lastGapOnset + 1 == onset.onsetIndex) gaps.back().endLineNumber = onset.endLine;
        else gaps.push_back({.startLineNumber = onset.line, .endLineNumber = onset.endLine});
        lastGapOnset = onset.onsetIndex;
    }
    return gaps;
}

// The sections of notes a match is made of, by the feature and the pattern it was found with: the voices it spans,
// except those in `coveredVoices`, which another match covers, and at each position the voice of a hint-<voice> key,
// both voices of a hint-<pair> key, the voices of the matching pairs of a set ("hint-1*"), the voices forming the
// figures of an fb key, with the bass they are figures above, and the voices a key of another voice ("@1") names.
// A section over the whole match has the gaps of the match.
std::vector<NoteSection> buildLinkedSections(const HumdrumChorale& chorale, const AttributeMatch& attributeMatch,
                                             const std::string& feature, const std::vector<PatternPosition>& pattern,
                                             bool hintReduceCompound,
                                             const std::vector<std::size_t>& coveredVoices = {}) {
    std::vector<NoteSection> sections;
    // The voices the match spans, over the whole match.
    for (std::size_t voice : voicesSpannedByMatch(chorale, attributeMatch, feature)) {
        if (std::find(coveredVoices.begin(), coveredVoices.end(), voice) != coveredVoices.end()) continue;
        sections.push_back({feature, voice, humNumToString(attributeMatch.startPosition),
                            humNumToString(attributeMatch.endPosition), attributeMatch.startLineNumber,
                            attributeMatch.endLineNumber, findGaps(attributeMatch, pattern)});
    }
    // The voices the keys of a position name, at that position only: at each onset of a position that repeats.
    for (const auto& [onset, keys] : checkedOnsets(attributeMatch, pattern)) {
        const auto atPosition = [&](const std::string& key, std::size_t voice) {
            if (voice == attributeMatch.voice) return;
            sections.push_back({key, voice, humNumToString(onset.position), humNumToString(onset.position), onset.line,
                                onset.line});
        };
        for (const auto& [name, values] : keys) {
            const std::string key = name.substr(!name.empty() && name[0] == '!' ? 1 : 0);
            // A hint-<voice> key: the other voice it compares the voice searched with.
            const std::size_t other = otherVoiceOfHintKey(key);
            if (other != 0) atPosition(key, other);
            // A hint-<pair> key: both voices of the pair, unless the pair drives the match and spans it already.
            if (key != feature) {
                for (std::size_t voice : voicesOfHintPair(key)) atPosition(key, voice);
            }
            // A set of voice pairs, not negated.
            if (name == key && isHintPairWildcardKey(key)) {
                for (std::size_t voice : voicesOfHintPairsMatching(chorale, onset.line, key, values, hintReduceCompound)) {
                    atPosition(key, voice);
                }
            }
            // An fb key, not negated: the voices forming its figures above the bass, and the bass.
            if (name == "fb") {
                std::vector<std::size_t> voices = voicesOfFbFigures(chorale, onset.line, values);
                if (!voices.empty()) voices.push_back(1);
                for (std::size_t voice : voices) atPosition(name, voice);
            }
            // A key of another voice; of "@anyBelow" and the like it is not known which one matched.
            if (isOtherVoiceKey(name)) {
                const std::string reference = splitOtherVoiceKey(name).first;
                const auto resolved = resolveVoiceReference(reference, attributeMatch.voice);
                if (resolved && (resolved->voices.size() == 1 || resolved->quantifier == ReferenceQuantifier::All)) {
                    for (std::size_t voice : resolved->voices) atPosition(reference, voice);
                }
            }
        }
    }
    return sections;
}

// A chorale together with the results of searching it, one list for each query.
struct SearchedChorale {
    std::shared_ptr<const HumdrumChorale> chorale;
    std::vector<Results> results; // per query
};

} // namespace

CorpusSearch::CorpusSearch(fs::path corpusRoot) : m_corpusRoot(std::move(corpusRoot)) {}

std::vector<fs::path> CorpusSearch::findChoraleFiles() const {
    if (!fs::exists(m_corpusRoot)) {
        throw std::runtime_error("Corpus root does not exist: " + m_corpusRoot.string());
    }
    std::vector<fs::path> files;
    if (fs::is_regular_file(m_corpusRoot)) {
        files.push_back(m_corpusRoot);
    } else {
        for (const auto& entry : fs::recursive_directory_iterator(m_corpusRoot)) {
            if (entry.is_regular_file() && entry.path().extension() == ".krn") {
                files.push_back(entry.path());
            }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

void CorpusSearch::loadCorpus() {
    const std::vector<fs::path> files = findChoraleFiles();
    std::map<fs::path, LoadedChorale> choralesByFile;
    FileDispatcher<LoadedChorale>(
        files.size(),
        [&](std::size_t fileIndex) {
            const fs::path& file = files[fileIndex];
            const fs::file_time_type modifiedAt = fs::last_write_time(file);
            if (m_loadedChoralesByFile) {
                const auto known = m_loadedChoralesByFile->find(file);
                const bool unchanged = known != m_loadedChoralesByFile->end() && known->second.modifiedAt == modifiedAt;
                if (unchanged) return known->second;
            }
            return LoadedChorale{modifiedAt, std::make_shared<const HumdrumChorale>(file.string())};
        },
        [&](std::size_t fileIndex, LoadedChorale& chorale) {
            choralesByFile.emplace(files[fileIndex], std::move(chorale));
            return true;
        }).run();
    m_loadedChoralesByFile = std::move(choralesByFile);
}

std::vector<fs::path> CorpusSearch::choraleFiles() const {
    if (!m_loadedChoralesByFile) return findChoraleFiles();
    std::vector<fs::path> files;
    files.reserve(m_loadedChoralesByFile->size());
    for (const auto& [file, loaded] : *m_loadedChoralesByFile) files.push_back(file);
    return files;
}

std::shared_ptr<const HumdrumChorale> CorpusSearch::chorale(const fs::path& file) const {
    if (m_loadedChoralesByFile) return m_loadedChoralesByFile->at(file).chorale;
    return std::make_shared<const HumdrumChorale>(file.string());
}

void CorpusSearch::reportProgress(std::size_t choralesSearched, std::size_t choralesTotal,
                                  const std::string& choraleId, std::size_t matchesSoFar) const {
    if (m_onProgress) m_onProgress(SearchProgress{
        .choralesSearched = choralesSearched,
        .choralesTotal = choralesTotal,
        .choraleId = choraleId,
        .matchesSoFar = matchesSoFar,
    });
}

Results CorpusSearch::runOne(const HumdrumChorale& chorale, const Query& query) const {
    Results results;
    if (!hasDrivingFeature(chorale, query.feature)) return results;
    if (!query.choraleFilter.matchesId(chorale.id())) return results;
    if (query.choraleFilter.needsChoraleInfo() && !query.choraleFilter.matches(chorale.collectInfo())) return results;

    // A query over voice pairs is a query for each of the pairs, and its results say which pair they are of.
    if (isHintPairWildcardKey(query.feature)) {
        for (const std::string& pair : expandHintPairKey(query.feature)) {
            if (!chorale.hasFeature(pair)) continue;
            for (Result& result : runOne(chorale, queryOfPair(query, pair))) {
                results.push_back(std::move(result));
            }
        }
        // In the order of the score, the pairs in the order they were searched at the same place.
        std::stable_sort(results.begin(), results.end(),
                         [](const Result& a, const Result& b) { return a.startLineNumber < b.startLineNumber; });
        if (query.limit && results.size() > *query.limit) results.resize(*query.limit);
        return results;
    }

    AttributeMatcher matcher(query.feature, query.pattern, matcherOptions(query));
    const std::vector<std::optional<std::string>> names = positionNames(query.pattern);

    // Precompute each simultaneousWith group's own match positions (and resolved options)
    // once per chorale, rather than re-running its matcher for every one of the primary
    // pattern's own matches.
    std::vector<ResolvedSimultaneousGroup> resolvedGroups;
    for (const auto& group : query.simultaneousWith) {
        resolvedGroups.push_back(resolveSimultaneousGroup(chorale, query, group));
    }

    // A match of the query is one its groups line up with: refused, a repeat of the pattern goes on to the next end.
    MatchConditions conditions;
    if (!resolvedGroups.empty()) {
        conditions.accepts = [&](const MatchCandidate& candidate) {
            return groupMatchesLinedUpWith(chorale, resolvedGroups, candidate).has_value();
        };
    }

    for (std::size_t voice : voicesToSearch(chorale, query.feature, query.voices)) {
        for (auto& m : matcher.findAll(chorale, voice, conditions)) {
            const std::optional<LinedUpGroupMatches> linedUp = groupMatchesLinedUpWith(
                chorale, resolvedGroups, {.startPosition = m.startPosition, .endPosition = m.endPosition, .verses = m.verses});
            if (!linedUp) continue;
            const std::vector<std::vector<AttributeMatch>>& simultaneousMatches = linedUp->matchesPerGroup;
            const VerseSet verses = linedUp->verses;
            const bool readsLyrics = matcher.readsLyrics() || linedUp->readsLyrics;

            Result r;
            r.choraleId = chorale.id();
            r.feature = query.feature;
            r.voice = m.voice;
            r.startPosition = humNumToString(m.startPosition);
            r.endPosition = humNumToString(m.endPosition);
            r.startLineNumber = m.startLineNumber;
            r.endLineNumber = m.endLineNumber;
            r.gaps = findGaps(m, query.pattern);
            if (readsLyrics) r.verses = verses.list();

            // The sections of every aligned match of each group, by the feature and pattern of the group, noting the
            // voices a group covers over its whole match.
            std::vector<std::size_t> coveredBySimultaneous;
            for (std::size_t group = 0; group < simultaneousMatches.size(); ++group) {
                const SimultaneousGroup& simultaneousGroup = query.simultaneousWith[group];
                for (const AttributeMatch& simultaneousMatch : simultaneousMatches[group]) {
                    for (std::size_t voice : voicesSpannedByMatch(chorale, simultaneousMatch, simultaneousGroup.feature)) {
                        coveredBySimultaneous.push_back(voice);
                    }
                    for (NoteSection& section : buildLinkedSections(chorale, simultaneousMatch, simultaneousGroup.feature, simultaneousGroup.pattern,
                                                                     matcherOptions(query, simultaneousGroup).hintReduceCompound)) {
                        r.linkedSections.push_back(std::move(section));
                    }
                }
            }
            // The sections of this match, but none over the whole match in a voice a group covers: the group's section
            // starts where the voice attacks its note, this match may only hold it.
            for (NoteSection& section : buildLinkedSections(chorale, m, query.feature, query.pattern, query.hintReduceCompound, coveredBySimultaneous)) {
                r.linkedSections.push_back(std::move(section));
            }
            std::sort(r.linkedSections.begin(), r.linkedSections.end());
            r.linkedSections.erase(std::unique(r.linkedSections.begin(), r.linkedSections.end()), r.linkedSections.end());
            r.positionOnsets = std::move(m.positionOnsets);
            for (std::size_t position = 0; position < names.size() && position < r.positionOnsets.size(); ++position) {
                if (!names[position] || query.pattern[position].repeat) continue;
                r.namedPositionLines[*names[position]] = r.positionOnsets[position].line;
            }
            results.push_back(std::move(r));

            if (query.limit && results.size() >= *query.limit) return results;
        }
    }
    return results;
}

Results CorpusSearch::run(const Query& query) const {
    // The same search as for a list of one, which numbers its results; a lone query has no use for that.
    Results results = run(std::vector<Query>{query});
    for (Result& result : results) result.queryId.reset();
    return results;
}

Results CorpusSearch::run(const std::vector<Query>& queries) const {
    std::vector<std::string> queryIds;
    queryIds.reserve(queries.size());
    for (std::size_t i = 0; i < queries.size(); ++i) {
        queryIds.push_back(queries[i].id.value_or(std::to_string(i)));
    }

    // Each query gets its own result bucket (so its own `limit`, if any, caps only its own
    // matches) and its own `done` flag (so a query that already hit its limit is not added to
    // for the remaining files, without stopping the others still running).
    std::vector<Results> perQuery(queries.size());
    std::vector<std::atomic<bool>> done(queries.size()); // read while searching, set while collecting
    for (std::atomic<bool>& flag : done) flag = false;

    const auto files = filesWithMatchingId(choraleFiles(), queries);
    FileDispatcher<SearchedChorale>(
        files.size(),
        [&](std::size_t fileIndex) {
            // Parsed once per file, shared by every query.
            SearchedChorale searched{chorale(files[fileIndex]),
                                     std::vector<Results>(queries.size())};
            for (std::size_t i = 0; i < queries.size(); ++i) {
                const Query& query = queries[i];
                if (done[i] || !hasDrivingFeature(*searched.chorale, query.feature)) continue;
                searched.results[i] = runOne(*searched.chorale, query);
                for (auto& r : searched.results[i]) r.queryId = queryIds[i];
            }
            return searched;
        },
        [&](std::size_t fileIndex, SearchedChorale& searched) {
            for (std::size_t i = 0; i < queries.size(); ++i) {
                if (done[i]) continue;
                Results& bucket = perQuery[i];
                bucket.insert(bucket.end(), std::make_move_iterator(searched.results[i].begin()),
                              std::make_move_iterator(searched.results[i].end()));
                if (queries[i].limit && bucket.size() >= *queries[i].limit) {
                    bucket.resize(*queries[i].limit);
                    done[i] = true;
                }
            }
            std::size_t matchesSoFar = 0;
            for (const Results& bucket : perQuery) matchesSoFar += bucket.size();
            reportProgress(fileIndex + 1, files.size(), searched.chorale->id(), matchesSoFar);
            // Every query has its limit, what is left of the corpus is not needed.
            return !std::all_of(done.begin(), done.end(), [](const std::atomic<bool>& d) { return d.load(); });
        }).run();

    Results allResults;
    for (auto& bucket : perQuery) {
        allResults.insert(allResults.end(), std::make_move_iterator(bucket.begin()), std::make_move_iterator(bucket.end()));
    }
    return allResults;
}

void CorpusSearch::forEachMatch(const std::vector<Query>& queries, const MatchVisitor& visit) const {
    const auto files = filesWithMatchingId(choraleFiles(), queries);
    std::size_t matchesSoFar = 0;
    FileDispatcher<SearchedChorale>(
        files.size(),
        [&](std::size_t fileIndex) {
            SearchedChorale searched{chorale(files[fileIndex]),
                                     std::vector<Results>(queries.size())};
            for (std::size_t i = 0; i < queries.size(); ++i) {
                if (!hasDrivingFeature(*searched.chorale, queries[i].feature)) continue;
                searched.results[i] = runOne(*searched.chorale, queries[i]);
            }
            return searched;
        },
        [&](std::size_t fileIndex, SearchedChorale& searched) {
            for (std::size_t i = 0; i < queries.size(); ++i) {
                for (Result& result : searched.results[i]) {
                    result.queryId = queries[i].id.value_or(std::to_string(i));
                    ++matchesSoFar;
                    visit(*searched.chorale, result);
                }
            }
            reportProgress(fileIndex + 1, files.size(), searched.chorale->id(), matchesSoFar);
            return true;
        }).run();
}

} // namespace choralesearch
