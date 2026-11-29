#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Query.hpp"
#include "Result.hpp"

namespace choralesearch {

class HumdrumChorale;

// Where a corpus run stands: `choralesSearched` of `choralesTotal` chorale files are finished,
// `choraleId` being the last of them, and `matchesSoFar` all the results collected from the
// files searched up to there.
struct SearchProgress {
    std::size_t choralesSearched = 0;
    std::size_t choralesTotal = 0;
    std::string choraleId;
    std::size_t matchesSoFar = 0;
};

using ProgressCallback = std::function<void(const SearchProgress&)>;

// One match together with the chorale it was found in, for a caller that needs to look at the
// score around the match and not only at where it is.
using MatchVisitor = std::function<void(const HumdrumChorale&, const Result&)>;

// The chorale files are loaded and searched side by side, on one thread per hardware thread. What
// a caller gets does not depend on that: the matches, their order, a query's `limit`, the progress
// events and the order `forEachMatch` visits in are those of a search file by file.
class CorpusSearch {
public:
    // A corpus with the computed spines (make corpus) searches far faster, see HumdrumChorale.
    explicit CorpusSearch(std::filesystem::path corpusRoot);

    // Loads every chorale and keeps it, so that the runs after it read no file. Called again, it reads the files
    // that changed since.
    void loadCorpus();

    // Called after every chorale file a run has gone through, for the progress of a long run.
    // The library reports and leaves it to the caller what to do with it.
    void setProgressCallback(ProgressCallback callback) { m_onProgress = std::move(callback); }

    // Runs `query` across every *.krn file found (recursively) under the corpus root.
    Results run(const Query& query) const;

    // Runs every query in `queries` across every *.krn file found (recursively) under the
    // corpus root, parsing/analyzing each chorale only once regardless of how many queries
    // there are. Every Result's queryId is set to that query's own id (or its index in
    // `queries`, stringified, if it didn't set one) -- see Query::id.
    Results run(const std::vector<Query>& queries) const;

    // The same search as run(queries), except that no results are collected: every match is
    // handed to `visit` along with its chorale, which is loaded once per file and gone again
    // after it. `visit` is never called from two threads at once, and files are visited in order. The Result's queryId is set the way run(queries) sets it. A query's `limit` is
    // not applied, since there is nothing collected to cap.
    void forEachMatch(const std::vector<Query>& queries, const MatchVisitor& visit) const;

    // Runs `query` against a single already-loaded chorale.
    Results runOne(const HumdrumChorale& chorale, const Query& query) const;

private:
    std::filesystem::path m_corpusRoot;
    ProgressCallback m_onProgress;
    struct LoadedChorale {
        std::filesystem::file_time_type modifiedAt;
        std::shared_ptr<const HumdrumChorale> chorale;
    };
    std::optional<std::map<std::filesystem::path, LoadedChorale>> m_loadedChoralesByFile;

    std::vector<std::filesystem::path> findChoraleFiles() const;
    // The files of a run: those of the loaded corpus, else those found.
    std::vector<std::filesystem::path> choraleFiles() const;
    std::shared_ptr<const HumdrumChorale> chorale(const std::filesystem::path& file) const;
    void reportProgress(std::size_t choralesSearched, std::size_t choralesTotal, const std::string& choraleId,
                        std::size_t matchesSoFar) const;
};

} // namespace choralesearch
