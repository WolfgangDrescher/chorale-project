#include "JsonIO.hpp"
#include "HintPairs.hpp"
#include "PatternRepeat.hpp"
#include "PositionReference.hpp"
#include "QueryValidation.hpp"
#include "RegolaChords.hpp"
#include "VoiceMap.hpp"
#include "VoiceReference.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace choralesearch {

// A typo'd field name (e.g. "hintReduceCompund") would otherwise be silently ignored, quietly
// falling back to that option's default and making a malformed query look identical to a
// correct one that simply matched nothing. Rejecting anything outside the known set up front
// turns that into an immediate, specific error instead.
void rejectUnknownKeys(const nlohmann::json& j, bool (*isKnown)(const std::string&), const std::string& context) {
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!isKnown(it.key())) {
            throw std::invalid_argument(context + " has an unknown field '" + it.key() + "'");
        }
    }
}

void rejectUnknownKeys(const nlohmann::json& j, std::initializer_list<const char*> knownKeys, const std::string& context) {
    if (!j.is_object()) throw std::invalid_argument(context + " must be an object");
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (std::none_of(knownKeys.begin(), knownKeys.end(), [&](const char* known) { return it.key() == known; })) {
            throw std::invalid_argument(context + " has an unknown field '" + it.key() + "'");
        }
    }
}

namespace {

// Every way a query may spell an order comparison: the name of the constraint, its abbreviation, or
// the symbol. "equalTo" is not among them, an equal value is the plain string.
const std::vector<std::pair<std::vector<std::string>, ComparisonOperator>> kComparisonOperatorSpellings = {
    {{"greaterThan", "gt", ">"}, ComparisonOperator::GreaterThan},
    {{"greaterThanOrEqual", "gte", ">="}, ComparisonOperator::GreaterThanOrEqual},
    {{"lessThan", "lt", "<"}, ComparisonOperator::LessThan},
    {{"lessThanOrEqual", "lte", "<="}, ComparisonOperator::LessThanOrEqual},
};

std::optional<ComparisonOperator> parseComparisonOperator(const std::string& spelling) {
    for (const auto& [spellings, comparisonOperator] : kComparisonOperatorSpellings) {
        if (std::find(spellings.begin(), spellings.end(), spelling) != spellings.end()) return comparisonOperator;
    }
    return std::nullopt;
}

// A value that names another voice ("@2", "@below") instead of stating one. Only the keys whose value
// can be read off the other voice's note take one, and the name has to be one of the known spellings.
void validateVoiceReference(const std::string& key, const std::string& text, const std::string& context) {
    if (!supportsVoiceReference(key)) {
        throw std::invalid_argument(context + ": '" + key + "' cannot be held against another voice with '" + text +
                                     "', only kern, kern.pitch and duration can");
    }
    if (!isValidVoiceReference(text)) {
        throw std::invalid_argument(context + ": '" + text + "' is not a voice reference (@1 to @4, @below, @above, "
                                              "@anyBelow, @allBelow, @anyAbove, @allAbove, @anyOther, @allOther)");
    }
}

// {"operator": "gt", "value": "4"}: one order comparison, which is one entry of the OR-list like
// any string. Anything else in the object, or a value that is not a plain string (a list of them
// would only ever mean its smallest or largest, write one entry per comparison instead), is an
// error rather than something to guess at.
PatternValue comparisonFromJson(const nlohmann::json& v, const std::string& key, const std::string& context) {
    for (auto it = v.begin(); it != v.end(); ++it) {
        if (it.key() != "operator" && it.key() != "value") {
            throw std::invalid_argument(context + ": a comparison has an unknown field '" + it.key() +
                                         "' (only 'operator' and 'value')");
        }
    }
    if (!v.contains("operator") || !v["operator"].is_string()) {
        throw std::invalid_argument(context + ": a comparison needs a string field 'operator'");
    }
    if (!v.contains("value")) throw std::invalid_argument(context + ": a comparison needs a field 'value'");
    if (v["value"].is_array()) {
        throw std::invalid_argument(context + ": the 'value' of a comparison must be a single string, not an array "
                                              "(list one comparison per entry instead)");
    }
    if (!v["value"].is_string()) throw std::invalid_argument(context + ": the 'value' of a comparison must be a string");

    const std::string spelling = v["operator"].get<std::string>();
    const std::string text = v["value"].get<std::string>();
    std::optional<ComparisonOperator> comparisonOperator = parseComparisonOperator(spelling);
    if (!comparisonOperator) {
        throw std::invalid_argument(context + ": 'operator' must be one of greaterThan (gt, >), greaterThanOrEqual "
                                              "(gte, >=), lessThan (lt, <), lessThanOrEqual (lte, <=), got '" + spelling + "'");
    }

    if (!supportsComparison(key)) {
        throw std::invalid_argument(context + ": '" + key + "' cannot be compared with '" + spelling +
                                     "', only kern, kern.pitch, duration, mint, mint.number, mint.interval, the hint keys "
                                     "hint-<pair>, hint-<voice>, hint-*4 and hint-@pair, and their .number can");
    }
    if (PatternValue(text).isVoiceReference()) {
        validateVoiceReference(key, text, context);
        return PatternValue(*comparisonOperator, text);
    }
    // Checked against the whole pattern, see patternFromJson.
    if (PatternValue(text).isPositionReference()) return PatternValue(*comparisonOperator, text);
    if (!isValidComparisonValue(key, text)) {
        throw std::invalid_argument(context + ": '" + text + "' is not a valid value to compare '" + key + "' with");
    }
    return PatternValue(*comparisonOperator, text);
}

std::vector<PatternValue> attributeValueFromJson(const nlohmann::json& v, const std::string& key, const std::string& context) {
    std::vector<PatternValue> values;
    if (v.is_string()) {
        values = {PatternValue(v.get<std::string>())};
    } else if (v.is_boolean()) {
        values = {PatternValue(v.get<bool>() ? "true" : "false")};
    } else if (v.is_object()) {
        values.push_back(comparisonFromJson(v, key, context));
    } else if (v.is_array()) {
        for (const auto& entry : v) {
            if (entry.is_string()) values.emplace_back(entry.get<std::string>());
            else if (entry.is_boolean()) values.emplace_back(entry.get<bool>() ? "true" : "false");
            else if (entry.is_object()) values.push_back(comparisonFromJson(entry, key, context));
            else throw std::invalid_argument(context + ": array entries must be strings, booleans or comparison objects");
        }
        if (values.empty()) throw std::invalid_argument(context + ": OR-list must not be empty");
    } else {
        throw std::invalid_argument(context + ": must be a string, boolean, comparison object, or an array of them");
    }

    for (const PatternValue& value : values) {
        if (value.isVoiceReference()) {
            validateVoiceReference(key, value.text, context);
            continue;
        }
        if (value.hasComparisonOperator()) continue; // already checked above
        if (value.isPositionReference()) continue; // checked against the whole pattern, see patternFromJson
        if (value.text == "*") continue; // universal wildcard, valid for any key
        if (value.text.empty() || !isValidPatternValue(key, value.text)) {
            throw std::invalid_argument(context + ": '" + value.text + "' is not a valid '" + key + "' value");
        }
    }
    return values;
}

// "@1": {"deg": "5", "attack": true}, each key kept as "@1:deg".
void addOtherVoiceKeys(AttributeMap& pos, const std::string& voiceReference, const nlohmann::json& keys, const std::string& name) {
    const std::string context = name + "[" + voiceReference + "]'";
    if (!isValidVoiceReference(voiceReference)) {
        throw std::invalid_argument(context + " is no voice reference (@1 to @4, @below, @above, @anyBelow, @allBelow, "
                                              "@anyAbove, @allAbove, @anyOther, @allOther)");
    }
    if (!keys.is_object() || keys.empty()) throw std::invalid_argument(context + " must be an object of the keys that voice is checked for");
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        const std::string& rawKey = it.key();
        if (!isOtherVoicePatternKey(findPatternKey(rawKey))) {
            throw std::invalid_argument(context + " has the key '" + rawKey + "', another voice is checked for kern, kern.pitch, deg, duration, fermata, metweight, attack and sustain");
        }
        const std::string where = context + "[" + rawKey + "]'";
        std::vector<PatternValue> values = attributeValueFromJson(it.value(), rawKey, where);
        for (const PatternValue& value : values) {
            if (value.isVoiceReference() || value.isPositionReference()) {
                throw std::invalid_argument(where + ": '" + value.text + "' refers to another voice or position, which another voice cannot");
            }
        }
        pos[otherVoiceKey(voiceReference, rawKey)] = std::move(values);
    }
}

// "*", "+", "?" (at most once, if it can), a number of times, 0 for what must not come, or an object with
// its limits and "greedy".
PatternRepeat repeatFromJson(const nlohmann::json& j, const std::string& context) {
    const std::string must = context + "' must be '*', '+', '?', a number of times, or an object with 'min', 'max', "
                             "'minDuration', 'maxDuration', 'minQuarterNotes', 'maxQuarterNotes' and 'greedy'";
    if (j.is_string()) {
        if (j == "*") return PatternRepeat{.min = 0};
        if (j == "+") return PatternRepeat{.min = 1};
        if (j == "?") return PatternRepeat{.min = 0, .max = 1, .greedy = true};
        throw std::invalid_argument(must + " (got " + j.dump() + ")");
    }
    if (j.is_number_unsigned()) return PatternRepeat{.min = j.get<std::size_t>(), .max = j.get<std::size_t>()};
    if (!j.is_object()) throw std::invalid_argument(must + " (got " + j.dump() + ")");
    PatternRepeat repeat;
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string field = context + "[" + it.key() + "]'";
        if (it.key() == "greedy") {
            if (!it.value().is_boolean()) throw std::invalid_argument(field + " must be a boolean");
            repeat.greedy = it.value().get<bool>();
        } else if (it.key() == "min" || it.key() == "max") {
            if (!it.value().is_number_unsigned()) throw std::invalid_argument(field + " must be a non-negative integer");
            if (it.key() == "min") repeat.min = it.value().get<std::size_t>();
            else repeat.max = it.value().get<std::size_t>();
        } else if (it.key() == "minDuration" || it.key() == "maxDuration") {
            if (!it.value().is_string() || !isValidPatternValue("duration", it.value().get<std::string>())) {
                throw std::invalid_argument(field + " must be a duration like \"2\" or \"4.\" (got " + it.value().dump() + ")");
            }
            (it.key() == "minDuration" ? repeat.minDuration : repeat.maxDuration) = it.value().get<std::string>();
        } else if (it.key() == "minQuarterNotes" || it.key() == "maxQuarterNotes") {
            if (!it.value().is_number_unsigned()) throw std::invalid_argument(field + " must be a non-negative integer");
            (it.key() == "minQuarterNotes" ? repeat.minQuarterNotes : repeat.maxQuarterNotes) = it.value().get<std::size_t>();
        } else {
            throw std::invalid_argument(context + "' has an unknown key '" + it.key() + "': a repeat has 'min', 'max', 'minDuration', "
                                        "'maxDuration', 'minQuarterNotes', 'maxQuarterNotes' and 'greedy'");
        }
    }
    return repeat;
}

std::vector<PatternPosition> patternPositionsFromJson(const nlohmann::json& j, const std::string& name, std::size_t nesting = 0);

// How many subPatterns may lie inside each other: far more than a pattern needs, few enough to read safely.
constexpr std::size_t kMaxSubPatternNesting = 16;

// `name` locates the errors: "'pattern[...]" or "'everyPosition". `nesting` counts the subPatterns around it.
PatternPosition positionFromJson(const nlohmann::json& posJson, const std::string& name, std::size_t nesting = 0) {
    PatternPosition pos;
    for (auto it = posJson.begin(); it != posJson.end(); ++it) {
        const std::string& rawKey = it.key();
        if (isOtherVoiceKey(rawKey)) {
            addOtherVoiceKeys(pos.keys, rawKey, it.value(), name);
            continue;
        }
        if (rawKey == kRepeatKey) {
            pos.repeat = repeatFromJson(it.value(), name + "[" + kRepeatKey + "]");
            continue;
        }
        if (rawKey == kSubPatternKey) {
            if (nesting == kMaxSubPatternNesting) {
                throw std::invalid_argument(name + "[" + kSubPatternKey + "]' lies inside more than " + std::to_string(kMaxSubPatternNesting) +
                                            " subPatterns");
            }
            pos.subPattern = patternPositionsFromJson(it.value(), name + "[" + kSubPatternKey + "]", nesting + 1);
            if (pos.subPattern.empty()) throw std::invalid_argument(name + "[" + kSubPatternKey + "]' must not be empty");
            continue;
        }
        // isKnownPatternKey/isValidPatternValue both accept a "!"-negated key directly (see
        // docs/patterns#negating-a-feature) -- negation doesn't change what's known or valid.
        if (!isKnownPatternKey(rawKey)) {
            throw std::invalid_argument(name + "' has an unknown key '" + rawKey + "'");
        }
        if (rawKey == kPositionNameKey) {
            if (!it.value().is_string() || !isValidPositionName(it.value().get<std::string>())) {
                throw std::invalid_argument(name + "[" + kPositionNameKey + "]' must be a name: '$', a letter, then letters, "
                                            "digits or underscores (got " + it.value().dump() + ")");
            }
            pos.keys[rawKey] = {PatternValue(it.value().get<std::string>())};
            continue;
        }
        pos.keys[rawKey] = attributeValueFromJson(it.value(), rawKey, name + "[" + rawKey + "]'");
    }
    if (!pos.subPattern.empty() && !pos.repeat) pos.repeat = PatternRepeat{.min = 1, .max = 1};
    if (pos.repeat && pos.keys.count(kPositionNameKey)) {
        throw std::invalid_argument(name + "[" + kPositionNameKey + "]' names a position that repeats, which has no single value to read");
    }
    return pos;
}

// `name` locates the errors: "'pattern" or "'pattern[...][subPattern]".
std::vector<PatternPosition> patternPositionsFromJson(const nlohmann::json& j, const std::string& name, std::size_t nesting) {
    if (!j.is_array()) throw std::invalid_argument(name + "' must be an array");
    std::vector<PatternPosition> result;
    for (const auto& posJson : j) {
        if (!posJson.is_object()) throw std::invalid_argument(name + "' entries must be objects");
        result.push_back(positionFromJson(posJson, name + "[...]", nesting));
    }
    return result;
}

std::vector<PatternPosition> patternFromJson(const nlohmann::json& j) {
    std::vector<PatternPosition> result = patternPositionsFromJson(j, "'pattern");
    if (result.empty()) throw std::invalid_argument("'pattern' must not be empty");
    // References are checked once every position and name is known.
    return resolvePositionReferences(result);
}

// A position keeps its own value of a key, negated or not. What must not come excludes only what it says itself.
void applyEveryPosition(std::vector<PatternPosition>& pattern, const AttributeMap& everyPosition) {
    for (PatternPosition& position : pattern) {
        if (!position.repeat || !position.repeat->never()) addMissingKeys(position.keys, everyPosition);
    }
}

// The tags of "regolaTags", each a tag of a chord. An empty list would leave it open whether it means all
// chords or the default.
std::vector<std::string> regolaTagsFromJson(const nlohmann::json& j, const std::string& context) {
    const std::string where = "'regolaTags' in " + context;
    if (!j.is_array() || j.empty()) throw std::invalid_argument(where + " must be a non-empty array of tags");
    std::vector<std::string> tags;
    for (const nlohmann::json& entry : j) {
        if (!entry.is_string() || !isValidRegolaTag(entry.get<std::string>())) {
            throw std::invalid_argument(where + " has '" + entry.dump() + "', which is no tag of a chord");
        }
        tags.push_back(entry.get<std::string>());
    }
    return tags;
}

// The diatonic numbers "mintAllowIntervalComplementation" opts in: a single value or an array
// of them, each either a string ("5") or a plain JSON number (5), since writing an interval
// size as a number is the obvious thing to reach for and stringifying it here costs nothing.
std::vector<std::string> mintComplementationFromJson(const nlohmann::json& j, const std::string& context) {
    auto entryToString = [&](const nlohmann::json& entry) {
        if (entry.is_string()) return entry.get<std::string>();
        if (entry.is_number_unsigned()) return std::to_string(entry.get<std::size_t>());
        throw std::invalid_argument("'mintAllowIntervalComplementation' in " + context +
                                     " must hold strings or numbers");
    };

    std::vector<std::string> values;
    if (j.is_array()) {
        for (const auto& entry : j) values.push_back(entryToString(entry));
        if (values.empty()) {
            throw std::invalid_argument("'mintAllowIntervalComplementation' in " + context +
                                         " must not be an empty array (omit it to switch complementation off)");
        }
    } else {
        values.push_back(entryToString(j));
    }

    for (const std::string& value : values) {
        if (!isValidMintComplementationValue(value)) {
            throw std::invalid_argument("'mintAllowIntervalComplementation' in " + context + ": '" + value +
                                         "' is not a diatonic number 1-8 (or '*')");
        }
    }
    return values;
}

std::string simultaneousAlignmentFromJson(const nlohmann::json& j, const std::string& context) {
    if (!j.is_string()) throw std::invalid_argument("'" + context + "' must be a string");
    std::string alignment = j.get<std::string>();
    if (alignment != "start" && alignment != "end" && alignment != "start-end") {
        throw std::invalid_argument("'" + context + "' must be one of 'start', 'end', 'start-end' (got '" +
                                     alignment + "')");
    }
    return alignment;
}

// hint-@pair is the pair a query over voice pairs searches, so only such a query has it, and a position names that pair
// once only: hint-@pair and one of the pairs of `pairSet` would be the same key for that pair, and one of the two
// would not be checked. Once negated and once not is two keys.
void validatePairSearchedKeys(const std::vector<PatternPosition>& pattern, const std::string& pairSet,
                              const std::string& context, const std::string& path = "pattern") {
    const std::vector<std::string> pairs = pairSet.empty() ? std::vector<std::string>{} : expandHintPairKey(pairSet);
    for (std::size_t position = 0; position < pattern.size(); ++position) {
        const std::string at = path + "[" + std::to_string(position) + "]";
        validatePairSearchedKeys(pattern[position].subPattern, pairSet, context, at + "[" + kSubPatternKey + "]");
        const std::string where = "'" + at + "' in " + context;
        for (const auto& [key, values] : pattern[position].keys) {
            if (!isPairSearchedKey(key)) continue;
            if (pairSet.empty()) {
                throw std::invalid_argument(where + " has '" + key + "', the pair a query over voice pairs "
                                            "searches, but 'feature' of the query is no set of voice pairs like hint-**");
            }
            // The same key for one of the pairs, "!hint-14.number" for "!hint-@pair.number".
            const std::size_t at = key.find(kPairSearchedKey);
            for (const std::string& pair : pairs) {
                const std::string sameKey = key.substr(0, at) + pair + key.substr(at + kPairSearchedKey.size());
                if (!pattern[position].keys.count(sameKey)) continue;
                throw std::invalid_argument(where + " can't have both '" + key + "' and '" + sameKey +
                                            "': while that pair is searched, both are the key '" + sameKey + "'");
            }
        }
    }
}

// `endIsOpen`: no simultaneousWith group says where a match of the pattern ends.
void validateRequestRepeats(const std::vector<PatternPosition>& pattern, bool notesMaySplitOrMerge, bool endIsOpen, const std::string& context) {
    try {
        validateRepeats(pattern, notesMaySplitOrMerge);
        if (endIsOpen) validateLastRepeatGoesOn(pattern);
    } catch (const std::invalid_argument& e) {
        throw std::invalid_argument(std::string(e.what()) + " in " + context);
    }
}

// "key, duration, fermata": the keys a key region can be asked, for an error message.
std::string joinedKeyRegionPatternKeys() {
    std::string joined;
    for (const PatternKey& patternKey : patternKeys()) {
        if (patternKey.describesKeyRegion) joined += (joined.empty() ? "" : ", ") + patternKey.name;
    }
    return joined;
}

// Driven by key, a position asks only what a key region has.
void validateKeyRegionKeys(const std::vector<PatternPosition>& pattern, const std::string& feature, const std::string& context,
                           const std::string& path = "pattern") {
    if (feature != kKeyKey) return;
    for (std::size_t position = 0; position < pattern.size(); ++position) {
        const std::string at = path + "[" + std::to_string(position) + "]";
        validateKeyRegionKeys(pattern[position].subPattern, feature, context, at + "[" + kSubPatternKey + "]");
        const std::string where = "'" + at + "' in " + context;
        for (const auto& [rawKey, values] : pattern[position].keys) {
            if (rawKey == kPositionNameKey) continue;
            if (isOtherVoiceKey(rawKey)) {
                throw std::invalid_argument(where + " is driven by key and cannot ask another voice");
            }
            if (!isKeyRegionPatternKey(rawKey)) {
                throw std::invalid_argument(where + " is driven by key and cannot ask '" + rawKey + "' (only " +
                                            joinedKeyRegionPatternKeys() + ")");
            }
            const bool voiceReference = std::any_of(values.begin(), values.end(), [](const PatternValue& v) { return v.isVoiceReference(); });
            if (voiceReference) {
                throw std::invalid_argument(where + " is driven by key and cannot refer to a voice");
            }
        }
    }
}

// Fields shared by Query and SimultaneousGroup, parsed once for both. Assignment works
// whether target's members are plain values (Query) or std::optional (SimultaneousGroup,
// nullopt = inherit from the top-level query -- see Query.hpp).
// `primary` is the query itself, whose 'feature' can also name a set of voice pairs ("hint-**"); `pairSet` is the
// set of voice pairs the query is driven by, or empty. In such a query, 'voices' of the query and of its
// simultaneousWith groups may name the voices of the pair being searched, "@lower" and "@upper", and a pattern key
// may name that pair, "hint-@pair".
template <typename T>
void parseSearchRequestFields(const nlohmann::json& j, T& target, const std::string& context, bool primary,
                              const std::string& pairSet) {
    if (!j.contains("feature") || !j["feature"].is_string()) {
        throw std::invalid_argument(context + " must contain a string field 'feature'");
    }
    target.feature = j["feature"].get<std::string>();
    if (!isKnownDrivingFeature(target.feature) && !(primary && isPairWildcardFeature(target.feature))) {
        const auto& names = drivingFeatureNames();
        std::string joined;
        for (std::size_t i = 0; i < names.size(); ++i) joined += (i ? ", " : "") + names[i];
        throw std::invalid_argument("'feature' in " + context + " must be one of " + joined +
                                     (primary ? ", or a set of voice pairs like hint-** or hint-*4" : "") +
                                     " (got '" + target.feature + "')");
    }

    if (j.contains("voices")) {
        if (!j["voices"].is_string()) throw std::invalid_argument("'voices' in " + context + " must be a string");
        target.voices = j["voices"].get<std::string>();
        std::string checked = target.voices;
        for (const auto& [role, voice] : {std::pair<std::string, std::string>{"@lower", "1"}, {"@upper", "4"}}) {
            if (checked.find(role) == std::string::npos) continue;
            if (pairSet.empty()) {
                throw std::invalid_argument("'voices' in " + context + " can only name '" + role +
                                             "' when 'feature' of the query is a set of voice pairs like hint-**");
            }
            for (std::size_t at = checked.find(role); at != std::string::npos; at = checked.find(role, at)) {
                checked.replace(at, role.size(), voice);
            }
        }
        std::vector<std::size_t> resolved;
        try {
            resolved = resolveVoices(checked);
        } catch (const std::exception& e) {
            throw std::invalid_argument("'voices' in " + context + " is invalid: " + e.what());
        }
        // A query over voice pairs reads each pair once, or as the voices of the pair, never as a voice of its own.
        if (primary && !pairSet.empty() && checked == target.voices && resolved.size() != kVoiceCount) {
            throw std::invalid_argument("'voices' in " + context + " of a query over voice pairs must be all voices, "
                                        "'@lower' or '@upper' (got '" + target.voices + "')");
        }
        if (primary && !pairSet.empty() && checked != target.voices) {
            std::stringstream tokens(target.voices);
            for (std::string token; std::getline(tokens, token, ',');) {
                const std::size_t b = token.find_first_not_of(" \t");
                const std::size_t e = token.find_last_not_of(" \t");
                token = b == std::string::npos ? "" : token.substr(b, e - b + 1);
                if (token != "@lower" && token != "@upper") {
                    throw std::invalid_argument("'voices' in " + context + " of a query over voice pairs can name "
                                                "'@lower' and '@upper' but no other voice (got '" + target.voices + "')");
                }
            }
        }
    }

    if (!j.contains("pattern")) {
        throw std::invalid_argument(context + " must contain a 'pattern' array");
    }
    target.pattern = patternFromJson(j["pattern"]);
    if (j.contains("everyPosition")) {
        if (!j["everyPosition"].is_object()) {
            throw std::invalid_argument("'everyPosition' in " + context + " must be an object");
        }
        const PatternPosition everyPosition = positionFromJson(j["everyPosition"], "'everyPosition");
        if (everyPosition.keys.count(kPositionNameKey)) {
            throw std::invalid_argument("'everyPosition' in " + context + " cannot name the positions: a name belongs to one position");
        }
        if (everyPosition.repeat || !everyPosition.subPattern.empty()) {
            throw std::invalid_argument("'everyPosition' in " + context + " cannot repeat: a repeat belongs to one position");
        }
        applyEveryPosition(target.pattern, everyPosition.keys);
        // The pattern as written is resolved already, so what fails now is a reference of everyPosition.
        try {
            target.pattern = resolvePositionReferences(target.pattern);
        } catch (const std::invalid_argument& e) {
            throw std::invalid_argument("'everyPosition' in " + context + ", applied to " + e.what());
        }
    }
    validatePairSearchedKeys(target.pattern, pairSet, context);
    validateKeyRegionKeys(target.pattern, target.feature, context);

    if (j.contains("mintStartAtPreviousToken")) {
        if (!j["mintStartAtPreviousToken"].is_boolean()) {
            throw std::invalid_argument("'mintStartAtPreviousToken' in " + context + " must be a boolean");
        }
        target.mintStartAtPreviousToken = j["mintStartAtPreviousToken"].get<bool>();
    }

    if (j.contains("mintAllowIntervalComplementation")) {
        target.mintAllowIntervalComplementation =
            mintComplementationFromJson(j["mintAllowIntervalComplementation"], context);
    }

    if (j.contains("fbCompareExactChord")) {
        if (!j["fbCompareExactChord"].is_boolean()) {
            throw std::invalid_argument("'fbCompareExactChord' in " + context + " must be a boolean");
        }
        target.fbCompareExactChord = j["fbCompareExactChord"].get<bool>();
    }

    if (j.contains("kernIgnoreOctave")) {
        if (!j["kernIgnoreOctave"].is_boolean()) {
            throw std::invalid_argument("'kernIgnoreOctave' in " + context + " must be a boolean");
        }
        target.kernIgnoreOctave = j["kernIgnoreOctave"].get<bool>();
    }

    if (j.contains("hintReduceCompound")) {
        if (!j["hintReduceCompound"].is_boolean()) {
            throw std::invalid_argument("'hintReduceCompound' in " + context + " must be a boolean");
        }
        target.hintReduceCompound = j["hintReduceCompound"].get<bool>();
    }

    if (j.contains("durationAllowSplitNotes")) {
        if (!j["durationAllowSplitNotes"].is_boolean()) {
            throw std::invalid_argument("'durationAllowSplitNotes' in " + context + " must be a boolean");
        }
        target.durationAllowSplitNotes = j["durationAllowSplitNotes"].get<bool>();
    }

    if (j.contains("durationAllowMergedNotes")) {
        if (!j["durationAllowMergedNotes"].is_boolean()) {
            throw std::invalid_argument("'durationAllowMergedNotes' in " + context + " must be a boolean");
        }
        target.durationAllowMergedNotes = j["durationAllowMergedNotes"].get<bool>();
    }

    if (j.contains("metweightSkipUnclassified")) {
        if (!j["metweightSkipUnclassified"].is_boolean()) {
            throw std::invalid_argument("'metweightSkipUnclassified' in " + context + " must be a boolean");
        }
        target.metweightSkipUnclassified = j["metweightSkipUnclassified"].get<bool>();
    }

    if (j.contains("regolaTags")) target.regolaTags = regolaTagsFromJson(j["regolaTags"], context);

    if (j.contains("keySplitAtPhrases")) {
        if (!j["keySplitAtPhrases"].is_boolean()) {
            throw std::invalid_argument("'keySplitAtPhrases' in " + context + " must be a boolean");
        }
        if (j["keySplitAtPhrases"].get<bool>() && target.feature != kKeyKey) {
            throw std::invalid_argument("'keySplitAtPhrases' in " + context +
                                        " can only be true when 'feature' is 'key' (got '" + target.feature + "')");
        }
        target.keySplitAtPhrases = j["keySplitAtPhrases"].get<bool>();
    }

    // A word, a syllable or a key region is matched as a whole, so these options would do nothing.
    if (isLyricsDrivingFeature(target.feature) || target.feature == kKeyKey) {
        for (const char* option : {"mintStartAtPreviousToken", "durationAllowSplitNotes", "durationAllowMergedNotes",
                                   "metweightSkipUnclassified"}) {
            if (j.value(option, false)) {
                throw std::invalid_argument("'" + std::string(option) + "' in " + context + " cannot be true when 'feature' is '" +
                                            target.feature + "'");
            }
        }
    }

    if (j.contains("simultaneousAlignment")) {
        target.simultaneousAlignment = simultaneousAlignmentFromJson(j["simultaneousAlignment"], "simultaneousAlignment");
    }
}

SimultaneousGroup simultaneousGroupFromJson(const nlohmann::json& j, std::size_t index, const std::string& pairSet) {
    std::string context = "'simultaneousWith[" + std::to_string(index) + "]'";
    if (!j.is_object()) throw std::invalid_argument(context + " must be an object");
    rejectUnknownKeys(j, isKnownSimultaneousGroupKey, context);

    SimultaneousGroup group;
    parseSearchRequestFields(j, group, context, false, pairSet);
    return group;
}

std::vector<SimultaneousGroup> simultaneousWithFromJson(const nlohmann::json& j, const std::string& pairSet) {
    if (!j.is_array()) throw std::invalid_argument("'simultaneousWith' must be an array");
    std::vector<SimultaneousGroup> groups;
    for (std::size_t i = 0; i < j.size(); ++i) groups.push_back(simultaneousGroupFromJson(j[i], i, pairSet));
    return groups;
}

// What a field is called in an error message: "'choraleFilter.title' in Query JSON".
std::string choraleFilterFieldLocation(const std::string& field, const std::string& context) {
    return "'choraleFilter." + field + "' in " + context;
}

// The number one end of an id range names: "29", "029" or "chor029". At most nine digits, so the number
// always fits in a size_t. Anything else, a space included, is no number.
std::optional<std::size_t> integerFromIdText(const std::string& text) {
    std::string digits = text;
    if (digits.size() >= 4) {
        std::string prefix = digits.substr(0, 4);
        std::transform(prefix.begin(), prefix.end(), prefix.begin(), [](unsigned char c) { return std::tolower(c); });
        if (prefix == "chor") digits = digits.substr(4);
    }
    if (digits.empty() || digits.size() > 9 || digits.find_first_not_of("0123456789") != std::string::npos) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::stoul(digits));
}

ChoraleIdRange idRangeFromJson(const nlohmann::json& entry, const std::string& field, const std::string& context) {
    const std::string where = choraleFilterFieldLocation(field, context);
    ChoraleIdRange range;

    if (entry.is_number_unsigned()) {
        range.first = range.last = entry.get<std::size_t>();
        range.text = std::to_string(range.first);
        if (range.text.size() > 9) throw std::invalid_argument(where + ": " + range.text + " is not a chorale number");
        return range;
    }
    if (!entry.is_string()) {
        throw std::invalid_argument(where + " must hold chorale numbers (29) or strings (\"029\", \"chor029\", \"5-20\"), "
                                            "got " + entry.dump());
    }

    range.text = entry.get<std::string>();
    const std::size_t dash = range.text.find('-');
    const std::optional<std::size_t> first = integerFromIdText(range.text.substr(0, dash));
    const std::optional<std::size_t> last = dash == std::string::npos ? first : integerFromIdText(range.text.substr(dash + 1));
    if (!first || !last || (dash != std::string::npos && range.text.find('-', dash + 1) != std::string::npos)) {
        throw std::invalid_argument(where + ": '" + range.text + "' is not a chorale id (29, \"029\", \"chor029\") or a range "
                                            "of them (\"5-20\", \"chor005-chor020\")");
    }
    if (*first > *last) {
        throw std::invalid_argument(where + ": the range '" + range.text + "' ends before it starts");
    }
    range.first = *first;
    range.last = *last;
    return range;
}

// A field that takes a single entry or an array of them, read into a vector either way. `readEntry` reads and
// checks one entry. An empty array is an error, so a field that is set always holds at least one entry.
template <typename T, typename ReadEntry>
std::vector<T> listFromJson(const nlohmann::json& j, const std::string& field, const std::string& context,
                            ReadEntry readEntry) {
    std::vector<T> entries;
    if (j.is_array()) {
        for (const auto& entry : j) entries.push_back(readEntry(entry, field, context));
        if (entries.empty()) {
            throw std::invalid_argument(choraleFilterFieldLocation(field, context) +
                                        " must not be an empty array (omit it to leave the chorales unrestricted)");
        }
    } else {
        entries.push_back(readEntry(j, field, context));
    }
    return entries;
}

std::string nonEmptyStringFromJson(const nlohmann::json& entry, const std::string& field, const std::string& context) {
    if (!entry.is_string() || entry.get<std::string>().empty()) {
        throw std::invalid_argument(choraleFilterFieldLocation(field, context) + ": " + entry.dump() + " is not a non-empty string");
    }
    return entry.get<std::string>();
}

std::string meterFromJson(const nlohmann::json& entry, const std::string& field, const std::string& context) {
    static const std::regex meterRe(R"(^\d+/\d+$)");
    const std::string meter = nonEmptyStringFromJson(entry, field, context);
    if (!std::regex_match(meter, meterRe)) {
        throw std::invalid_argument(choraleFilterFieldLocation(field, context) + ": '" + meter + "' is not a meter like \"4/4\"");
    }
    return meter;
}

std::string keyFromJson(const nlohmann::json& entry, const std::string& field, const std::string& context) {
    static const std::regex keyRe(R"(^[a-gA-G][#-]*$)");
    const std::string key = nonEmptyStringFromJson(entry, field, context);
    if (!std::regex_match(key, keyRe)) {
        throw std::invalid_argument(choraleFilterFieldLocation(field, context) + ": '" + key + "' is not a key like \"G\", \"e\" "
                                    "or \"B-\" (a capital letter is a major key, a small one a minor key)");
    }
    return key;
}

std::string modeFromJson(const nlohmann::json& entry, const std::string& field, const std::string& context) {
    const std::string name = nonEmptyStringFromJson(entry, field, context);
    const std::optional<std::string> mode = normalizeModeName(name);
    if (!mode) {
        std::string joined;
        for (const std::string& known : modeNames()) joined += (joined.empty() ? "" : ", ") + known;
        throw std::invalid_argument(choraleFilterFieldLocation(field, context) + ": '" + name + "' is not a mode (" + joined + ")");
    }
    return *mode;
}

CountRange countRangeFromJson(const nlohmann::json& j, const std::string& field, const std::string& context) {
    const std::string where = choraleFilterFieldLocation(field, context);
    CountRange range;
    if (j.is_number_unsigned()) {
        range.min = range.max = j.get<std::size_t>();
        return range;
    }
    if (!j.is_object()) {
        throw std::invalid_argument(where + " must be a number or an object with 'min' and/or 'max'");
    }
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (it.key() != "min" && it.key() != "max") {
            throw std::invalid_argument(where + " has an unknown field '" + it.key() + "' (only 'min' and 'max')");
        }
        if (!it.value().is_number_unsigned()) {
            throw std::invalid_argument(where + ": '" + it.key() + "' must be a non-negative integer");
        }
    }
    if (j.contains("min")) range.min = j["min"].get<std::size_t>();
    if (j.contains("max")) range.max = j["max"].get<std::size_t>();
    if (!range.min && !range.max) throw std::invalid_argument(where + " needs 'min' and/or 'max'");
    if (range.min && range.max && *range.min > *range.max) {
        throw std::invalid_argument(where + ": 'min' is greater than 'max'");
    }
    return range;
}

bool isKnownChoraleFilterField(const std::string& key) {
    static const std::vector<std::string> known = {
        "ids", "excludeIds", "title", "meter", "measureCount", "phraseCount", "startKey", "startMode",
        "cantusFirmusMode",
    };
    return std::find(known.begin(), known.end(), key) != known.end();
}

// Internal overload (not declared in the header) shared by the single-query and
// array-of-queries entrypoints below, so the error message can name which array element
// failed ("'queries[2]'") instead of always saying "Query JSON".
Query queryFromJson(const nlohmann::json& j, const std::string& context) {
    if (!j.is_object()) throw std::invalid_argument(context + " must be an object");
    rejectUnknownKeys(j, isKnownQueryKey, context);

    Query q;
    // The voices of a query over voice pairs may be named relative to the pair, and so may those of its groups.
    const bool overPairs = j.contains("feature") && j["feature"].is_string() && isPairWildcardFeature(j["feature"].get<std::string>());
    const std::string pairSet = overPairs ? j["feature"].get<std::string>() : "";
    parseSearchRequestFields(j, q, context, true, pairSet);

    if (j.contains("id")) {
        if (!j["id"].is_string()) throw std::invalid_argument("'id' in " + context + " must be a string");
        q.id = j["id"].get<std::string>();
    }

    if (j.contains("limit")) {
        if (!j["limit"].is_number_unsigned()) {
            throw std::invalid_argument("'limit' in " + context + " must be a non-negative integer");
        }
        q.limit = j["limit"].get<std::size_t>();
    }

    if (j.contains("choraleFilter")) q.choraleFilter = choraleFilterFromJson(j["choraleFilter"], context);

    if (j.contains("skipOverlappingMatches")) {
        if (!j["skipOverlappingMatches"].is_boolean()) {
            throw std::invalid_argument("'skipOverlappingMatches' in " + context + " must be a boolean");
        }
        q.skipOverlappingMatches = j["skipOverlappingMatches"].get<bool>();
    }

    if (j.contains("simultaneousWith")) {
        q.simultaneousWith = simultaneousWithFromJson(j["simultaneousWith"], pairSet);
    }

    // With the options of a group known, which it may take over from the query. A group that ends with the match
    // says where both end, unless it ends on a repeat that stops itself.
    const auto endsWithMatch = [&](const SimultaneousGroup& group) {
        return group.simultaneousAlignment.value_or(q.simultaneousAlignment) != "start";
    };
    const bool endIsOpen = std::none_of(q.simultaneousWith.begin(), q.simultaneousWith.end(), [&](const SimultaneousGroup& group) {
        return endsWithMatch(group) && !lastRepeatThatStops(group.pattern);
    });
    validateRequestRepeats(q.pattern, q.durationAllowSplitNotes || q.durationAllowMergedNotes, endIsOpen, context);
    for (std::size_t i = 0; i < q.simultaneousWith.size(); ++i) {
        const SimultaneousGroup& group = q.simultaneousWith[i];
        const bool notesMaySplitOrMerge = group.durationAllowSplitNotes.value_or(q.durationAllowSplitNotes) ||
                                          group.durationAllowMergedNotes.value_or(q.durationAllowMergedNotes);
        validateRequestRepeats(group.pattern, notesMaySplitOrMerge, !endsWithMatch(group), "'simultaneousWith[" + std::to_string(i) + "]'");
    }
    return q;
}

} // namespace

ChoraleFilter choraleFilterFromJson(const nlohmann::json& j, const std::string& context) {
    if (!j.is_object()) throw std::invalid_argument("'choraleFilter' in " + context + " must be an object");
    rejectUnknownKeys(j, isKnownChoraleFilterField, "'choraleFilter' in " + context);

    ChoraleFilter filter;
    if (j.contains("ids")) filter.ids = listFromJson<ChoraleIdRange>(j["ids"], "ids", context, idRangeFromJson);
    if (j.contains("excludeIds")) {
        filter.excludeIds = listFromJson<ChoraleIdRange>(j["excludeIds"], "excludeIds", context, idRangeFromJson);
    }
    if (j.contains("title")) filter.title = listFromJson<std::string>(j["title"], "title", context, nonEmptyStringFromJson);
    if (j.contains("meter")) filter.meter = listFromJson<std::string>(j["meter"], "meter", context, meterFromJson);
    if (j.contains("measureCount")) filter.measureCount = countRangeFromJson(j["measureCount"], "measureCount", context);
    if (j.contains("phraseCount")) filter.phraseCount = countRangeFromJson(j["phraseCount"], "phraseCount", context);
    if (j.contains("startKey")) filter.startKey = listFromJson<std::string>(j["startKey"], "startKey", context, keyFromJson);
    if (j.contains("startMode")) filter.startMode = listFromJson<std::string>(j["startMode"], "startMode", context, modeFromJson);
    if (j.contains("cantusFirmusMode")) {
        filter.cantusFirmusMode = listFromJson<std::string>(j["cantusFirmusMode"], "cantusFirmusMode", context, modeFromJson);
    }
    return filter;
}

Query queryFromJson(const nlohmann::json& j) {
    return queryFromJson(j, "Query JSON");
}

std::vector<Query> queryArrayFromJson(const nlohmann::json& j) {
    if (!j.is_array()) throw std::invalid_argument("Query JSON array must be an array");
    if (j.empty()) throw std::invalid_argument("Query JSON array must not be empty");

    std::vector<Query> queries;
    for (std::size_t i = 0; i < j.size(); ++i) {
        queries.push_back(queryFromJson(j[i], "'queries[" + std::to_string(i) + "]'"));
    }
    return queries;
}

namespace {

nlohmann::json gapsToJson(const std::vector<LineRange>& gaps) {
    nlohmann::json j = nlohmann::json::array();
    for (const LineRange& gap : gaps) j.push_back({{"startLine", gap.startLineNumber}, {"endLine", gap.endLineNumber}});
    return j;
}

} // namespace

nlohmann::json resultToJson(const Result& r) {
    nlohmann::json j;
    j["chorale"] = r.choraleId;
    j["feature"] = r.feature;
    j["voice"] = r.voice;
    j["startPosition"] = r.startPosition;
    j["endPosition"] = r.endPosition;
    j["startLine"] = r.startLineNumber;
    j["endLine"] = r.endLineNumber;
    if (!r.gaps.empty()) j["gaps"] = gapsToJson(r.gaps);
    if (!r.linkedSections.empty()) {
        j["linkedSections"] = nlohmann::json::array();
        for (const NoteSection& section : r.linkedSections) {
            j["linkedSections"].push_back({
                {"feature", section.feature},
                {"voice", section.voice},
                {"startLine", section.startLineNumber},
                {"endLine", section.endLineNumber},
                {"startPosition", section.startPosition},
                {"endPosition", section.endPosition},
            });
            if (!section.gaps.empty()) j["linkedSections"].back()["gaps"] = gapsToJson(section.gaps);
        }
    }
    if (r.queryId) j["queryId"] = *r.queryId;
    if (!r.verses.empty()) j["verses"] = r.verses;
    if (!r.namedPositionLines.empty()) j["positionLines"] = r.namedPositionLines;
    return j;
}

nlohmann::json resultsToJson(const Results& results) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& r : results) arr.push_back(resultToJson(r));
    return arr;
}

nlohmann::json resultsGroupedByChoraleToJson(const Results& results) {
    nlohmann::json obj = nlohmann::json::object();
    for (const auto& r : results) obj[r.choraleId].push_back(resultToJson(r));
    return obj;
}

} // namespace choralesearch
