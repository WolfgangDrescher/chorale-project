#pragma once

#include <optional>
#include <string>
#include <vector>

namespace choralesearch {

// True if `key` is one of the fields shared by both Query and SimultaneousGroup ("feature",
// "voices", "pattern", the matcher-option booleans, "simultaneousAlignment").
bool isKnownSimultaneousGroupKey(const std::string& key);

// True if `key` is any field a top-level Query can have -- everything
// isKnownSimultaneousGroupKey accepts, plus "id", "limit", "choraleFilter", "simultaneousWith", "skipOverlappingMatches" (only
// meaningful on the top-level query, not inside a nested simultaneousWith group).
bool isKnownQueryKey(const std::string& key);

// The only spines ever computed (see kExclusiveInterpretationsWithComputedSpines in
// ComputedSpines.hpp), and the lyrics features word and syl -- the only features that can drive a
// search. Always the same set, never discovered per file, so this can be checked up front against
// untrusted query JSON.
const std::vector<std::string>& drivingFeatureNames();

// True if `feature` is one of drivingFeatureNames().
bool isKnownDrivingFeature(const std::string& feature);

// True if `feature` is word or syl: among drivingFeatureNames(), but with no spine of their own (see ChoraleLyrics.hpp).
bool isLyricsDrivingFeature(const std::string& feature);

// True if `key` reads the lyrics at a note: word, syl, sylpos or melisma. `key` may carry a leading '!'
// negation, same as isKnownPatternKey.
bool isLyricsPatternKey(const std::string& key);

// True if a position of a query driven by key can ask `key` of a key region, see PatternKey::describesKeyRegion. `key`
// may carry a leading '!' negation.
bool isKeyRegionPatternKey(const std::string& key);

// True if `feature` names a set of voice pairs with at least one pair in it, "hint-**" (every pair), "hint-*4" (the
// pairs with the soprano above) or "hint-1*" (with the bass below), see expandHintPairKey: each digit is a voice or
// "*", with at least one "*". A query can be driven by it, it is then searched pair by pair (see Query::feature).
bool isPairWildcardFeature(const std::string& feature);

// The key that names a position of a pattern ("as": "$start"), see PositionReference.hpp. It checks nothing.
inline const std::string kPositionNameKey = "as";

// How often a position of a pattern repeats ("repeat": "+"), and the pattern it repeats instead of its own keys
// ("subPattern"), see PatternRepeat. They check nothing themselves.
inline const std::string kRepeatKey = "repeat";
inline const std::string kSubPatternKey = "subPattern";

// True if `text` is a position name: "$", a letter, then letters, digits or underscores ("$start").
bool isValidPositionName(const std::string& text);

// True if `key` is something a pattern position can check: any driving feature,
// "duration"/"fermata" (read off the underlying kern token rather than being spines of their
// own), or a hint-<voice>/hint-<pair> relative or wildcard form (e.g. "hint-2", "hint-*4",
// "hint-1*", "hint-**"), or "hint-@pair", the pair a query over voice pairs searches. `key` may carry a leading '!' negation (see AttributeMatcher.cpp /
// docs/patterns#negating-a-feature, e.g. "!deg") -- negation doesn't change which keys are
// known, only how a match is interpreted, so it's stripped internally before checking.
bool isKnownPatternKey(const std::string& key);

// True if `value` is syntactically valid for `key` (already known-good per isKnownPatternKey),
// per that feature's documented token format (see chorale-webapp's docs/features pages). `key`
// may carry a leading '!' negation, same as isKnownPatternKey. The universal wildcard "*" and
// the empty string are the caller's responsibility to handle first -- this only judges the
// feature-specific grammar.
bool isValidPatternValue(const std::string& key, const std::string& value);

// The size of an interval in semitones, from its quality ("P", "M", "m", "A", "d", doubled or
// tripled for "AA"/"dd") and its diatonic number, compound intervals included: "M" and 3 is 4,
// "P" and 8 is 12, "m" and 10 is 15. nullopt where there is no such interval, a perfect third or
// a major fifth, and for any other letters.
std::optional<int> intervalSizeInSemitones(const std::string& quality, int number);

// True if an interval of that diatonic number can have that quality: perfect for a unison,
// fourth, fifth and their octaves, major or minor for the rest, augmented or diminished for all.
bool isValidIntervalQuality(const std::string& quality, int number);

// True if a pattern key can be ordered (greater than, less than) instead of matched for
// equality: kern (the pitch), duration, mint and the hint keys (the interval size). `key` may
// carry a leading '!' negation, same as isKnownPatternKey.
bool supportsComparison(const std::string& key);

// True if a pattern value of `key` may be a voice reference (see VoiceReference.hpp), held against what
// another voice has at the same position: kern (the pitch) and duration. `key` may carry a leading '!'
// negation, same as isKnownPatternKey.
bool supportsVoiceReference(const std::string& key);

// True if `value` is a legal value to compare `key` against (already known-good per
// supportsComparison): a pitch ("g", "f#", "BB-") for kern, a recip duration ("4", "4.") for
// duration, an interval size for mint and the hint keys: a diatonic number ("3", mint also
// "+3"/"-3" to compare in a direction), or the number with the quality of the interval
// ("m3", "+P5", "A4") to compare the size in semitones.
bool isValidComparisonValue(const std::string& key, const std::string& value);

// True if `value` is a legal entry of the "mintAllowIntervalComplementation" option: a single
// diatonic number "1"-"8" (the simple intervals, the only ones with a complement inside the
// octave), or "*" for every number at once.
bool isValidMintComplementationValue(const std::string& value);

} // namespace choralesearch
