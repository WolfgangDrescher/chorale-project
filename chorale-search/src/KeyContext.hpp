#pragma once

#include <optional>
#include <string>

namespace choralesearch {

// The key of a passage whose key is undefined, *?:. It has neither a mode nor a degree.
inline const std::string kUndefinedKey = "?";

// The key a passage is in, as its key designation states it.
struct KeyContext {
    // "G", "e", "B-", or kUndefinedKey
    std::string key;
    // As normalizeModeName() spells it.
    std::string mode;
    // The degree of the tonic in the key of the first note, as **deg writes it: E minor in G major is "6".
    std::string keyDeg;

    bool operator==(const KeyContext&) const = default;
};

// The degree of `tonic` in `referenceKey` with `referenceMode`, as **deg writes it ("6", "3-").
std::string keyScaleDegree(const std::string& tonic, const std::string& referenceKey, const std::string& referenceMode);

// The key signature of a key in fifths from C: sharps positive, flats negative ("e" minor is 1).
int keySignature(const std::string& key, const std::string& mode);

// The key and the mode of a key designation ("*e:", "*f:dor"), nullopt for any other token. keyDeg stays empty.
std::optional<KeyContext> keyContextFromDesignation(const std::string& token);

} // namespace choralesearch
