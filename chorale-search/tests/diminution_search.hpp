#pragma once

#include "test_framework.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "CorpusSearch.hpp"
#include "HumdrumChorale.hpp"
#include "JsonIO.hpp"
#include "LinePositions.hpp"
#include "PatternKeys.hpp"
#include "Query.hpp"
#include "VoiceMap.hpp"
#include "humlib.h"

namespace fs = std::filesystem;

using choralesearch::CorpusSearch;
using choralesearch::HumdrumChorale;
using choralesearch::LinePosition;
using choralesearch::Query;
using choralesearch::Result;

// What the tests of the queries of queries/diminutions.json share: the queries and what they find in a chorale
// of the submodule bach-370-chorales. An annotation is a note where it is attacked, as "measure/beat" and voice:
// ["3/2+1/2", "alto"]. Or it is an occurrence, its voice and where each of its notes sounds, by role:
// {"voice": "tenor", "preparation": "3/4", "suspension": "4/1", "resolution": "4/1+1/2"}. A match is an occurrence of
// the notes of its named positions.

inline const fs::path kTestsDir = fs::path(__FILE__).parent_path();
inline const fs::path kProjectDir = kTestsDir.parent_path().parent_path();
inline const fs::path kScoresDir = kProjectDir / "bach-370-chorales" / "kern";
inline const std::vector<std::string> kVoiceNames = {"bass", "tenor", "alto", "soprano"};

inline nlohmann::json readJson(const fs::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

// The line on which the voice attacks the note it sounds on `lineNumber`, also one it holds or ties from before.
// 0 where it rests or has no note yet.
inline int attackLineAt(const HumdrumChorale& chorale, std::size_t voice, int lineNumber) {
    hum::HTp note = chorale.soundingTokenAtLine(choralesearch::kKernKey, voice, lineNumber);
    while (note && note->isSecondaryTiedNote()) {
        do note = note->getPreviousToken();
        while (note && (!note->getOwner()->isData() || note->isNull()));
    }
    return note && note->getOwner()->isData() && !note->isRest() ? note->getLineNumber() : 0;
}

// By the id of a diminution, its queries.
inline nlohmann::json readDiminutions() {
    return readJson(kTestsDir.parent_path() / "queries" / "diminutions.json");
}

// Every query of every diminution, its results told apart by the id of the diminution.
inline std::vector<Query> diminutionQueries() {
    std::vector<Query> queries;
    const nlohmann::json diminutions = readDiminutions();
    for (const auto& [diminution, queriesJson] : diminutions.items()) {
        for (Query& query : choralesearch::queryArrayFromJson(queriesJson)) {
            query.id = diminution;
            queries.push_back(std::move(query));
        }
    }
    return queries;
}

// The lines of the notes of an occurrence, in order, and its voice. A single note is an occurrence of one line.
using Occurrence = std::pair<std::vector<int>, std::size_t>;

inline std::string lineToPosition(int line, const std::vector<LinePosition>& positions) {
    auto position = std::find_if(positions.begin(), positions.end(), [&](const LinePosition& p) { return p.line == line; });
    return position == positions.end() ? "?" : position->position;
}

// The first line of a position, 0 if the chorale has none.
inline int positionToLine(const std::string& position, const std::vector<LinePosition>& positions) {
    auto linePosition = std::find_if(positions.begin(), positions.end(), [&](const LinePosition& p) { return p.position == position; });
    return linePosition == positions.end() ? 0 : linePosition->line;
}

// A chorale of the submodule bach-370-chorales (git submodule update --init) and what the queries find in it
// by diminution: the occurrences, and each of their notes on its own.
struct SearchedChorale {
    HumdrumChorale chorale;
    std::vector<LinePosition> positions;
    std::map<std::string, std::set<Occurrence>> foundOccurrences;
    std::map<std::string, std::set<Occurrence>> foundNotes;

    SearchedChorale(const std::string& path, const std::vector<Query>& queries) : chorale(path) {
        hum::HumdrumFile infile(path);
        positions = choralesearch::linePositions(infile);
        for (const Result& result : CorpusSearch(path).run(queries)) {
            std::set<int> lines;
            for (const auto& [name, line] : result.namedPositionLines) lines.insert(static_cast<int>(line));
            foundOccurrences[*result.queryId].insert({{lines.begin(), lines.end()}, result.voice});
            for (int line : lines) foundNotes[*result.queryId].insert({{line}, result.voice});
        }
    }

    const std::set<Occurrence>& found(const std::string& diminution, bool asOccurrences) {
        return asOccurrences ? foundOccurrences[diminution] : foundNotes[diminution];
    }

    // The occurrence or the note of an annotation, checked to name positions of the chorale and, as a note, an attack.
    Occurrence annotationOccurrence(const nlohmann::json& annotation) const {
        if (annotation.is_object()) {
            std::vector<int> lines;
            for (const auto& [role, position] : annotation.items()) {
                if (role == "voice" || role == "uncertain") continue;
                const int line = positionToLine(position.get<std::string>(), positions);
                CHECK_EQ(position.get<std::string>() + (line ? "" : " is no position of the chorale"), position.get<std::string>());
                lines.push_back(line);
            }
            std::sort(lines.begin(), lines.end());
            return {lines, choralesearch::resolveVoices(annotation.at("voice").get<std::string>()).front()};
        }
        const std::string position = annotation.at(0).get<std::string>();
        const std::string voiceName = annotation.at(1).get<std::string>();
        const std::size_t voice = choralesearch::resolveVoices(voiceName).front();
        const int line = positionToLine(position, positions);
        const std::string problem = !line ? " is no position of the chorale" : attackLineAt(chorale, voice, line) != line ? " is no attack" : "";
        CHECK_EQ(position + " " + voiceName + problem, position + " " + voiceName);
        return {{line}, voice};
    }
};

// By the id of its chorale, read before the test cases run so that none searches a chorale again.
inline std::map<std::string, std::unique_ptr<SearchedChorale>> searchedChorales;

// The chorale of the submodule bach-370-chorales, see git submodule update --init.
inline SearchedChorale& searchedChorale(const std::string& choraleId, const std::vector<Query>& queries) {
    std::unique_ptr<SearchedChorale>& searched = searchedChorales[choraleId];
    const std::string path = (kScoresDir / (choraleId + ".krn")).string();
    if (!searched && fs::exists(path)) searched = std::make_unique<SearchedChorale>(path, queries);
    REQUIRE(searched);
    return *searched;
}

// Searches the chorale before the test cases run so that none searches it again. One that is missing is
// reported by its test cases.
inline void searchChorale(const std::string& choraleId, const std::vector<Query>& queries) {
    try {
        searchedChorale(choraleId, queries);
    } catch (const minitest::RequireFailed&) {
    }
}
