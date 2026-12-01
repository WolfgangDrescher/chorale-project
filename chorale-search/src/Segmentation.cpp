#include "Segmentation.hpp"

#include "AttributeMatcher.hpp"
#include "HumdrumUtils.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <string>

namespace choralesearch {

namespace {

using Onset = AttributeMatcher::Onset;

const std::string kKernFeature = "kern";
const std::string kMintFeature = "mint";
const std::string kFbFeature = "fb";
const std::string kMetweightFeature = "metweight";
const std::string kDurationKey = "duration";
const std::string kPhraseKey = "phrase";
const std::string kWildcard = "*";

// An fb chord ("m6 M3") with every one of its intervals reduced the way withoutQuality does it
// ("6 3"): the pattern value then matches the chord whatever the qualities are.
std::string chordWithoutQuality(const std::string& chord) {
    std::istringstream figures(chord);
    std::string reduced;
    for (std::string figure; figures >> figure;) {
        if (!reduced.empty()) reduced += ' ';
        reduced += withoutQuality(figure);
    }
    return reduced;
}

// Every note (or rest) a voice attacks between two positions, in order -- exactly what
// AttributeMatcher walks when it runs the query later. With `metweightSkipUnclassified` the
// ornaments are taken out the way the matcher does it for that option (buildOnsets), so the
// pattern is made of exactly what the search will see. The continuation of a tie isn't an
// attack of its own: it belongs to the note that started earlier, whose duration already covers
// it (getTiedDuration). A note the window opened in the middle of was attacked before it and is
// therefore not one of them either: the pattern describes what happens inside the window, not
// what was already sounding when it opened.
std::vector<Onset> onsetsBetween(const HumdrumChorale& chorale, const std::string& feature, std::size_t voice,
                                  hum::HumNum from, hum::HumNum until, bool metweightSkipUnclassified = false) {
    std::vector<Onset> onsets;
    if (metweightSkipUnclassified) {
        const AttributeMatcher matcher(feature, {}, MatcherOptions{.metweightSkipUnclassified = true});
        for (const Onset& onset : matcher.buildOnsets(chorale, voice)) {
            if (onset.token->isNull()) continue; // a note of an undefined key, which has no degree
            hum::HumNum position = onset.token->getDurationFromStart();
            if (position < from) continue;
            if (position >= until) break;
            onsets.push_back(onset);
        }
        return onsets;
    }
    hum::HTp start = chorale.spine(feature, voice);
    if (!start) return onsets;
    for (hum::HTp t = start->getNextToken(); t; t = t->getNextToken()) {
        if (!t->getOwner()->isData() || t->isNull() || t->isSecondaryTiedNote()) continue;
        hum::HumNum position = t->getDurationFromStart();
        if (position < from) continue;
        if (position >= until) break;
        onsets.push_back(Onset{.token = t, .duration = t->getTiedDuration(), .lastToken = t});
    }
    return onsets;
}

// The weight classes a note of this class may be found on (see SegmentQueryOptions::metricPositions).
std::vector<std::string> equivalentMetricWeights(const std::string& weight) {
    if (weight == "s" || weight == "hs") return {"s", "hs"};
    return {weight};
}

// One pattern position per onset, stating everything the options ask for about it. A key whose
// spine has nothing at that line is left out rather than written as a wildcard: a rest, for
// instance, has no interval to the soprano, and demanding one there would keep the segment from
// matching even its own source.
std::vector<PatternPosition> buildPattern(const HumdrumChorale& chorale, const std::vector<Onset>& onsets,
                                           std::size_t voice, hum::HumNum windowEnd,
                                           const SegmentQueryOptions& options, bool crossReferenceHintPairs) {
    std::vector<PatternPosition> pattern;

    for (std::size_t i = 0; i < onsets.size(); ++i) {
        hum::HTp token = onsets[i].token;
        int lineNumber = token->getLineNumber();
        PatternPosition position;

        // A **mint token is the interval *into* its note, so the first one of a segment
        // measures from the note before it -- something about the passage that came earlier,
        // not about this segment. Asking for it as a wildcard keeps the note itself as the
        // pattern's first position (see docs/options#mintstartatprevioustoken) without saying
        // anything about how the music got there.
        bool isMintLeadIn = options.feature == kMintFeature && i == 0;
        // Where ornaments were folded away the interval into this note is the one measured
        // across them, which is not what the spine's own token says.
        std::string value = onsets[i].mint ? *onsets[i].mint : std::string(*token);
        if (options.ignoreIntervalQuality && options.feature == kMintFeature) value = withoutQuality(value);
        position.keys[options.feature] = {isMintLeadIn ? kWildcard : value};

        // The last note of a segment routinely goes on sounding past the window -- a half note
        // it cuts in two. Only the part inside belongs to the segment, and a pattern can't ask
        // for part of a note, so the duration is left open there instead of pinning down a
        // length the segment doesn't actually cover.
        bool soundsPastTheEnd = token->getDurationFromStart() + onsets[i].duration > windowEnd;
        if (options.includeDuration && !soundsPastTheEnd) {
            position.keys[kDurationKey] = {hum::Convert::durationToRecip(onsets[i].duration)};
        }
        if (options.includePhrase) {
            if (hum::HTp kernToken = chorale.tokenAtLine(kKernFeature, voice, lineNumber)) {
                std::vector<std::string> roles;
                if (startsPhrase(kernToken)) roles.push_back("start");
                if (kernToken->hasFermata()) roles.push_back("end");
                // A note in the middle of a phrase is neither, which is how a pattern asks for it.
                if (roles.empty()) position.keys["!" + kPhraseKey] = {"start", "end"};
                else position.keys[kPhraseKey] = toPatternValues(roles);
            }
        }
        if (options.metricPositions) {
            if (hum::HTp metweightToken = chorale.tokenAtLine(kMetweightFeature, voice, lineNumber)) {
                position.keys[kMetweightFeature] = toPatternValues(equivalentMetricWeights(std::string(*metweightToken)));
            }
        }
        if (crossReferenceHintPairs) {
            for (const std::string& pair : options.hintPairs) {
                // A hint spine belongs to the pair, not to a voice: there is one per score, and
                // it's always found under the first voice (see docs/features/hint).
                if (hum::HTp hintToken = chorale.tokenAtLine(pair, 1, lineNumber)) {
                    std::string interval = std::string(*hintToken);
                    if (options.ignoreIntervalQuality) interval = withoutQuality(interval);
                    position.keys[pair] = {interval};
                }
            }
            if (options.innerVoices) {
                // Like a hint spine, fb is one per score, found under the first voice.
                if (hum::HTp fbToken = chorale.tokenAtLine(kFbFeature, 1, lineNumber)) {
                    std::string chord = std::string(*fbToken);
                    if (options.ignoreIntervalQuality) chord = chordWithoutQuality(chord);
                    position.keys[kFbFeature] = {chord};
                }
            }
        }
        pattern.push_back(std::move(position));
    }
    return pattern;
}

Query buildQuery(const HumdrumChorale& chorale, const std::vector<Onset>& onsets, hum::HumNum windowStart,
                  hum::HumNum windowEnd, const SegmentQueryOptions& options, const std::string& id) {
    Query query;
    query.id = id;
    query.feature = options.feature;
    query.voices = std::to_string(options.voice); // a voice selector takes the number as it is
    // The query's own pattern stays the plain cantus firmus -- melody, durations, fermatas,
    // nothing else -- so it can be lifted out and used alone. The vertical anchoring lives in
    // the groups instead (see below); for the match set that placement makes no difference,
    // since with both voices' lines and durations pinned down, the interval at any one common
    // onset already fixes all the others.
    query.pattern = buildPattern(chorale, onsets, options.voice, windowEnd, options, false);

    const hum::HumNum patternStart = onsets.front().token->getDurationFromStart();
    for (std::size_t voice : options.simultaneousVoices) {
        if (voice == options.voice) continue; // it's already the query's own pattern

        // A group only constrains a match that starts where the group's own match does (see
        // docs/options#simultaneousalignment). A voice whose first onset here isn't the query's
        // -- the window opened while it was holding a note -- would leave the two patterns
        // looking for different starting points and the query finding nothing, its own source
        // included, so it is left to its hint pair instead.
        const std::vector<Onset> groupOnsets =
            onsetsBetween(chorale, options.feature, voice, windowStart, windowEnd,
                          options.matcherOptions.metweightSkipUnclassified);
        if (groupOnsets.empty() || groupOnsets.front().token->getDurationFromStart() != patternStart) continue;

        SimultaneousGroup group{
            .feature = options.feature,
            .voices = std::to_string(voice),
            .pattern = buildPattern(chorale, groupOnsets, voice, windowEnd, options, true),
        };
        // Only the groups are complemented: the c.f. keeps its own intervals.
        if (!options.matcherOptions.mintAllowIntervalComplementation.empty()) {
            group.mintAllowIntervalComplementation = options.matcherOptions.mintAllowIntervalComplementation;
        }
        query.simultaneousWith.push_back(std::move(group));
    }

    // simultaneousAlignment is left at the default "start" on purpose: the two voices' last
    // onsets inside a segment rarely fall on the same position (whoever moves last ends the
    // match), while the durations spelled out in both patterns already pin the group to the
    // same stretch of music.
    query.mintStartAtPreviousToken = options.matcherOptions.mintStartAtPreviousToken;
    // Only a query that states an fb chord asks for it to be compared exactly (see innerVoices).
    query.fbCompareExactChord = options.innerVoices || options.matcherOptions.fbCompareExactChord;
    query.kernIgnoreOctave = options.matcherOptions.kernIgnoreOctave;
    query.hintReduceCompound = options.matcherOptions.hintReduceCompound;
    query.durationAllowSplitNotes = options.matcherOptions.durationAllowSplitNotes;
    query.durationAllowMergedNotes = options.matcherOptions.durationAllowMergedNotes;
    query.metweightSkipUnclassified = options.matcherOptions.metweightSkipUnclassified;
    return query;
}

} // namespace

// An interval token ("+M2", "-m3", "m10") reduced to direction and number ("+2", "-3", "10"). A
// pattern value without a quality matches every quality (see AttributeMatcher), so a minor piece
// finds the same melody in major and the other way round. A unison keeps its quality: "P1" is
// the repeated note, "+A1" a chromatic step. Anything that isn't a plain interval (mint's
// bracketed first note, a null token) is returned as it is.
std::string withoutQuality(const std::string& interval) {
    std::string sign;
    std::string number;
    for (char c : interval) {
        if (c == '+' || c == '-') sign += c;
        else if (c >= '0' && c <= '9') number += c;
        else if (!std::isalpha(static_cast<unsigned char>(c))) return interval;
    }
    if (number.empty() || number == "1") return interval;
    return sign + number;
}

std::vector<Segment> segmentScore(const HumdrumChorale& chorale, const SegmentationOptions& options,
                                   const SegmentQueryOptions& queryOptions) {
    if (options.length <= 0) throw std::invalid_argument("Segment length must be positive");
    if (options.step <= 0) throw std::invalid_argument("Segment step must be positive");

    std::vector<Segment> segments;
    const std::vector<hum::HumNum> endings = chorale.phraseEndings();
    if (endings.empty()) return segments;

    // A segment may end where a phrase does and it may start there, but it may not run from one
    // side of it to the other: that is what "no segment reaches across a fermata" means once
    // boundaries no longer have to be onsets.
    auto crossesPhraseEnding = [&](hum::HumNum windowStart, hum::HumNum windowEnd) {
        return std::any_of(endings.begin(), endings.end(), [&](const hum::HumNum& phraseEnd) {
            return windowStart < phraseEnd && windowEnd > phraseEnd;
        });
    };

    for (hum::HumNum start = 0; start + options.length <= endings.back(); start += options.step) {
        const hum::HumNum stop = start + options.length;
        if (crossesPhraseEnding(start, stop)) continue;

        const std::vector<Onset> onsets =
            onsetsBetween(chorale, queryOptions.feature, queryOptions.voice, start, stop,
                          queryOptions.matcherOptions.metweightSkipUnclassified);
        if (onsets.empty()) continue; // the voice holds one note across it -- nothing to ask about

        // What the segment covers is what the query as a whole asks about, so a voice that comes
        // in before the query's own or moves after it stretches the segment to itself -- even
        // where that voice lost its group (see buildQuery), since the window did hold its notes.
        hum::HTp earliest = onsets.front().token;
        hum::HTp latest = onsets.back().token;
        for (std::size_t voice : queryOptions.simultaneousVoices) {
            if (voice == queryOptions.voice) continue;
            const std::vector<Onset> other = onsetsBetween(chorale, queryOptions.feature, voice, start, stop);
            if (other.empty()) continue;
            if (other.front().token->getDurationFromStart() < earliest->getDurationFromStart()) {
                earliest = other.front().token;
            }
            if (other.back().token->getDurationFromStart() > latest->getDurationFromStart()) {
                latest = other.back().token;
            }
        }

        segments.push_back(Segment{
            .query = buildQuery(chorale, onsets, start, stop, queryOptions, "segment-" + std::to_string(segments.size() + 1)),
            .startPosition = earliest->getDurationFromStart(),
            .endPosition = latest->getDurationFromStart(),
            .startLineNumber = earliest->getLineNumber(),
            .endLineNumber = latest->getLineNumber(),
        });
    }
    return segments;
}

} // namespace choralesearch
