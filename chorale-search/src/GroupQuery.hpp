#pragma once

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Query.hpp"

namespace choralesearch {

// Named lists of values, and the category of every other value, if any.
struct Categories {
    std::map<std::string, std::vector<std::string>> valuesByName;
    std::optional<std::string> remainingName;

    bool empty() const { return valuesByName.empty() && !remainingName; }

    // The category of `value`, or the value itself.
    std::string categoryNameFor(const std::string& value) const {
        for (const auto& [name, values] : valuesByName) {
            if (std::find(values.begin(), values.end(), value) != values.end()) return name;
        }
        return remainingName.value_or(value);
    }
};

// One feature a level reads at every match, named as in the JSON of a group query.
struct FeatureRead {
    // deg, mint, metweight, duration, fb, key, keyDeg, mode or a hint pair such as hint-14.
    std::string feature;
    // A part of its value: direction, number or interval of mint, numbers of fb, number of a hint pair; empty for all.
    std::string part;

    // The positions of the pattern it is read at, from 0; empty for all.
    std::vector<std::size_t> positions;
    // Instead the intervals or scale degrees of this voice (1 = bass) across the match, in its own rhythm.
    std::optional<std::size_t> notesOfVoice;
    // The scale degree this voice sounds at each position, instead of the voice searched.
    std::optional<std::size_t> voice;

    bool ignoreQuality = false;                    // "-M2" counts as "-2"
    bool mintAllowIntervalComplementation = false; // "-P5" counts as "+P4", only with notesOfVoice

    Categories categories;

    // The key a query checks it with: "mint.direction".
    std::string key() const { return part.empty() ? feature : feature + "." + part; }

    // Whether its groups stand for several values, listed as members: the values of a category,
    // an interval and its complement, or the notes of a voice with and without a held note.
    bool groupsSeveralValues() const { return mintAllowIntervalComplementation || !categories.empty() || notesOfVoice.has_value(); }
};

// One level of a grouping: the matches are grouped by what its reads find.
struct GroupingLevel {
    std::vector<FeatureRead> reads;
    // "read" lists the values of each read in turn, "position" those of each position, "auto" as suits the reads.
    std::string labelGrouping = "auto";
    // Which groups are kept; the matches of the others are counted as omitted.
    std::optional<std::size_t> maxGroupCount;
    std::size_t minMatchCount = 1;

    // Whether a group is kept after `keptGroupCount` more frequent ones.
    bool keeps(std::size_t matchCount, std::size_t keptGroupCount) const {
        return matchCount >= minMatchCount && (!maxGroupCount || keptGroupCount < *maxGroupCount);
    }
};

// The group query read another way, or of fewer matches.
struct GroupQueryVariant {
    std::string name;
    bool ignoreQuality = false; // for every read
    // Keys added to the positions of the pattern: [{}, {"phrase": "end"}].
    nlohmann::json pattern = nlohmann::json::array();
    // Fields added to the chorale filter of the query: {"startMode": "major"}.
    nlohmann::json choraleFilter = nlohmann::json::object();
};

// How many examples each group shows. With maxCount up to that many, 0 for none; without it, one
// for each group or member below it, and for a group with neither the unornamented passage and one
// for each set of ornamented voices.
struct ExampleSettings {
    std::optional<std::size_t> maxCount;

    // How many examples a group shows of the `candidateCount` it could show.
    std::size_t maxCountFor(std::size_t candidateCount) const { return maxCount ? std::min(*maxCount, candidateCount) : candidateCount; }
};

// A query and how its matches are grouped.
struct GroupQuery {
    Query query;
    std::vector<GroupingLevel> levels;
    ExampleSettings examples;
    std::vector<GroupQueryVariant> variants;
};

} // namespace choralesearch
