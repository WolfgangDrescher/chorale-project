#include "PositionReference.hpp"

#include "PatternKeys.hpp"
#include "QueryValidation.hpp"

#include <algorithm>
#include <stdexcept>

namespace choralesearch {

namespace {

// Where an error is: "'pattern[1][kern]' (position 2)", the array counted from 0, the positions from 1. `path` leads
// into a subPattern: "[subPattern][0]".
std::string patternKeyLocation(std::size_t position, const std::string& rawKey, const std::string& path = "") {
    return "'pattern[" + std::to_string(position) + "]" + path + "[" + rawKey + "]' (position " + std::to_string(position + 1) + ")";
}

bool isHintKey(const PatternKey& patternKey) {
    return patternKey.id == PatternKeyId::HintPair || patternKey.id == PatternKeyId::HintVoice ||
           patternKey.id == PatternKeyId::HintPairWildcard || patternKey.id == PatternKeyId::HintPairCurrent;
}

// Whether the key `own` accepts a value read under `read`: the same key and part, a hint key under a hint key,
// an interval under a hint key or fb, its number under a hint number or fb.numbers.
bool acceptsValueOf(const PatternKeyLookup& own, const PatternKeyLookup& read) {
    const std::string ownPart = own.partName();
    const std::string readPart = read.partName();
    const bool ownHint = isHintKey(*own.patternKey);
    const bool readHint = isHintKey(*read.patternKey);
    if ((own.patternKey == read.patternKey || (ownHint && readHint)) && ownPart == readPart) return true;

    const bool readMint = read.patternKey->id == PatternKeyId::Mint;
    const bool readInterval = (readHint && readPart.empty()) || (readMint && readPart == "interval");
    const bool readNumber = (readHint && readPart == "number") || (readMint && readPart == "number");
    const bool ownFb = own.patternKey->id == PatternKeyId::Fb;
    if ((ownHint || ownFb) && ownPart.empty()) return readInterval;
    if ((ownHint && ownPart == "number") || (ownFb && ownPart == "numbers")) return readNumber;
    return false;
}

// The positions of a pattern a reference can name, and where the reference is.
struct ReferenceScope {
    const std::vector<std::optional<std::string>>& positionNames;
    const std::vector<PatternPosition>& pattern;
    std::size_t ownPosition;
    std::string path; // into the subPattern of the own position, empty at the position itself
};

// The position `target` names, "#1" or "$start".
std::size_t positionNamed(const std::string& target, const std::string& errorSubject, const ReferenceScope& scope) {
    const std::vector<std::optional<std::string>>& positionNames = scope.positionNames;
    if (target[0] == '#') {
        const std::string digits = target.substr(1);
        if (digits.empty() || digits.size() > 6 || digits.find_first_not_of("0123456789") != std::string::npos) {
            throw std::invalid_argument(errorSubject + " does not name a position: a position is '#' and its number, counted from 1");
        }
        const std::size_t number = std::stoul(digits);
        if (number == 0) throw std::invalid_argument(errorSubject + " does not name a position: positions are counted from 1");
        if (number > positionNames.size()) {
            throw std::invalid_argument(errorSubject + " names position " + digits + ", but the pattern has only " +
                                        std::to_string(positionNames.size()) + (positionNames.size() == 1 ? " position" : " positions"));
        }
        return number - 1;
    }
    auto named = std::find(positionNames.begin(), positionNames.end(), std::optional<std::string>(target));
    if (named == positionNames.end()) {
        throw std::invalid_argument(errorSubject + " names no position: no position has \"as\": \"" + target + "\"");
    }
    return static_cast<std::size_t>(named - positionNames.begin());
}

// "!mint-$start.number" as "!mint-#1.number", so that the key itself says where it measures from: a position
// before its own, which does not repeat.
std::string numberedMintKey(const PatternKeyLookup& key, const ReferenceScope& scope) {
    const std::string target = positionOfMintKey(key.baseKey);
    const std::string errorSubject = patternKeyLocation(scope.ownPosition, key.rawKey, scope.path) + ": '" + target + "'";
    const std::size_t position = positionNamed(target, errorSubject, scope);
    if (position >= scope.ownPosition) {
        throw std::invalid_argument(errorSubject + " names its own or a later position, an interval is measured from a position before it");
    }
    if (scope.pattern[position].repeat) {
        throw std::invalid_argument(errorSubject + " names a position that repeats and has no single note");
    }
    std::string numbered = key.rawKey;
    return numbered.replace(numbered.find(target), target.size(), "#" + std::to_string(position + 1));
}

PositionReference resolve(const PatternValue& value, const std::string& rawKey, const ReferenceScope& scope) {
    const std::size_t ownPosition = scope.ownPosition;
    const std::string errorSubject = patternKeyLocation(ownPosition, rawKey, scope.path) + ": '" + value.text + "'";
    const PatternKeyLookup own = findPatternKey(rawKey);
    const std::string ownKey = own.negated ? rawKey.substr(1) : rawKey; // "hint-14.number"
    // The position, then the key it reads, if another than the own: "#1", "$start.hint-14.number".
    const std::size_t dot = value.text.find('.');
    const std::string target = value.text.substr(0, dot);
    const std::string readKey = dot == std::string::npos ? ownKey : value.text.substr(dot + 1);

    PositionReference reference;
    reference.key = readKey;
    reference.position = positionNamed(target, errorSubject, scope);
    if (reference.position > ownPosition) {
        throw std::invalid_argument(errorSubject + " names a later position, a position can only read the positions before it and itself");
    }
    if (reference.position == ownPosition && !scope.pattern[ownPosition].subPattern.empty()) {
        throw std::invalid_argument(errorSubject + " names the position of its own subPattern, which repeats and has no single value");
    }
    if (reference.position != ownPosition && scope.pattern[reference.position].repeat) {
        throw std::invalid_argument(errorSubject + " names a position that repeats and has no single value");
    }

    if (!own.patternKey || !own.valueSpec().positionReference) {
        throw std::invalid_argument(errorSubject + ": '" + rawKey + "' cannot be held against a position of the pattern");
    }
    const PatternKeyLookup read = findPatternKey(readKey);
    if (!read.patternKey || read.negated || !read.valueSpec().positionReference) {
        throw std::invalid_argument(errorSubject + ": '" + readKey + "' is no key a reference can read");
    }
    if (!acceptsValueOf(own, read)) {
        throw std::invalid_argument(errorSubject + ": a '" + readKey + "' value is no '" + ownKey + "' value");
    }
    return reference;
}

void resolveReferencesInPosition(PatternPosition& position, const ReferenceScope& scope) {
    std::vector<std::pair<std::string, std::string>> numberedMintKeys;
    for (auto& [rawKey, values] : position.keys) {
        if (rawKey == kPositionNameKey) {
            if (!scope.path.empty()) {
                throw std::invalid_argument(patternKeyLocation(scope.ownPosition, kPositionNameKey, scope.path) +
                                            ": a position of a subPattern has no name");
            }
            continue;
        }
        const PatternKeyLookup key = findPatternKey(rawKey);
        if (key.is(PatternKeyId::MintPosition)) numberedMintKeys.emplace_back(rawKey, numberedMintKey(key, scope));
        for (PatternValue& value : values) {
            if (value.isPositionReference()) value.positionReference = resolve(value, rawKey, scope);
        }
    }
    for (const auto& [rawKey, numbered] : numberedMintKeys) {
        if (rawKey == numbered) continue;
        if (position.keys.count(numbered)) {
            throw std::invalid_argument(patternKeyLocation(scope.ownPosition, rawKey, scope.path) + " and '" + numbered +
                                        "' are the same key: both measure from position " + numbered.substr(numbered.find('#') + 1));
        }
        auto key = position.keys.extract(rawKey);
        key.key() = numbered;
        position.keys.insert(std::move(key));
    }
    for (std::size_t inner = 0; inner < position.subPattern.size(); ++inner) {
        ReferenceScope innerScope = scope;
        innerScope.path += "[subPattern][" + std::to_string(inner) + "]";
        resolveReferencesInPosition(position.subPattern[inner], innerScope);
    }
}

} // namespace

std::vector<std::optional<std::string>> positionNames(const std::vector<PatternPosition>& pattern) {
    std::vector<std::optional<std::string>> names(pattern.size());
    for (std::size_t position = 0; position < pattern.size(); ++position) {
        auto it = pattern[position].keys.find(kPositionNameKey);
        if (it == pattern[position].keys.end()) continue;
        if (it->second.size() != 1 || it->second.front().hasComparisonOperator() || !isValidPositionName(it->second.front().text)) {
            throw std::invalid_argument(patternKeyLocation(position, kPositionNameKey) +
                                        " must be one name: '$', a letter, then letters, digits or underscores");
        }
        const std::string& name = it->second.front().text;
        if (std::find(names.begin(), names.end(), std::optional<std::string>(name)) != names.end()) {
            throw std::invalid_argument(patternKeyLocation(position, kPositionNameKey) + ": the name '" + name + "' is given to two positions");
        }
        names[position] = name;
    }
    return names;
}

std::vector<PatternPosition> resolvePositionReferences(const std::vector<PatternPosition>& pattern) {
    const std::vector<std::optional<std::string>> names = positionNames(pattern);
    std::vector<PatternPosition> resolved = pattern;
    for (std::size_t position = 0; position < resolved.size(); ++position) {
        resolveReferencesInPosition(resolved[position], ReferenceScope{names, pattern, position, ""});
    }
    return resolved;
}

} // namespace choralesearch
