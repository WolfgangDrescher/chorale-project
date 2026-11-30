#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

#include <nlohmann/json.hpp>

#include "CorpusSearch.hpp"
#include "ProgressReport.hpp"
#include "JsonIO.hpp"
#include "Query.hpp"

using choralesearch::CorpusSearch;
using choralesearch::Query;
using choralesearch::Result;
using choralesearch::Results;

namespace {

constexpr int kExitError = 1;
constexpr int kExitInvalidArgumentError = 2;
constexpr int kExitValidationError = 3;

void printUsage(const char* argv0) {
    std::cerr <<
        "Usage: " << argv0 << " CORPUS_DIR (--query JSON | --query-file FILE.json) [OPTIONS]\n"
        "\n"
        "Arguments:\n"
        "    CORPUS_DIR            directory containing the corpus's *.krn files (searched\n"
        "                          recursively), or a path to a single .krn file\n"
        "\n"
        "Options:\n"
        "    --format table|json   output format (default: table)\n"
        "    --group-by-chorale    with --format json, group results into an object keyed\n"
        "                          by choraleId instead of a flat array\n"
        "    --stats               output aggregated statistics about the matches as JSON\n"
        "                          (total matches, chorales hit, per-query breakdown)\n"
        "                          instead of the matches themselves\n"
        "    --compact-output      write JSON (--format json or --stats) on a single line,\n"
        "                          without indentation, to keep the output as small as\n"
        "                          possible for a program reading it\n"
        "    --progress            write the progress of the search to stderr, one JSON object\n"
        "                          per line, one for every chorale file searched\n"
        "    --serve               keep the corpus loaded and answer one request per line of\n"
        "                          stdin, {\"query\": ..., \"groupByChorale\": true}, with one line\n"
        "                          on stdout: {\"results\": ...} or {\"error\": {\"exitCode\": 3,\n"
        "                          \"message\": ...}}, with the \"id\" of the request if it has\n"
        "                          one. With \"progress\": true the lines of --progress come\n"
        "                          before it, on stdout. Takes no query and no other option\n"
        "    --help, -h            show this help\n"
        "\n"
        "Exit codes:\n"
        "    0  success\n"
        "    1  error\n"
        "    2  invalid argument\n"
        "    3  invalid query\n";
}

void printTable(const Results& results) {
    // Only a combined array-of-queries run tags results with queryId; a single-query run's
    // table output stays exactly as it always has, no extra column.
    bool hasQueryId = std::any_of(results.begin(), results.end(), [](const Result& r) { return r.queryId.has_value(); });

    std::cout << "chorale\tfeature\tvoice\tstart_line\tend_line\tstart_position\tend_position";
    if (hasQueryId) std::cout << "\tquery_id";
    std::cout << "\n";
    for (const auto& r : results) {
        std::cout << r.choraleId << '\t' << r.feature << '\t' << r.voice << '\t' << r.startLineNumber << '\t'
                   << r.endLineNumber << '\t' << r.startPosition << '\t' << r.endPosition;
        if (hasQueryId) std::cout << '\t' << r.queryId.value_or("");
        std::cout << '\n';
    }
    std::cerr << results.size() << " match(es)\n";
}

// Indented with tabs for a reader, or on a single line with --compact-output.
std::string dumpJson(const nlohmann::json& j, bool compact) {
    return compact ? j.dump() : j.dump(1, '\t');
}

nlohmann::json resultsAsJson(const Results& results, bool groupByChorale) {
    if (groupByChorale) return choralesearch::resultsGroupedByChoraleToJson(results);
    return choralesearch::resultsToJson(results);
}

void printJson(const Results& results, bool groupByChorale, bool compact) {
    std::cout << dumpJson(resultsAsJson(results, groupByChorale), compact) << '\n';
    std::cerr << results.size() << " match(es)\n";
}

// How the matches are spread, not where they are: what a caller wants when a query's results
// are only ever counted -- e.g. one segment query of many, judged by how common its passage is.
void printStats(const Results& results, bool compact) {
    std::set<std::string> chorales;
    std::map<std::string, std::size_t> matchesPerChorale;
    for (const Result& r : results) {
        chorales.insert(r.choraleId);
        ++matchesPerChorale[r.choraleId];
    }

    nlohmann::json j;
    j["matches"] = results.size();
    j["choraleCount"] = chorales.size();

    // Per-query breakdown, in first-seen order (the order the caller sent them in), so a
    // combined run of segment queries reads back as the segments do. Queries that matched
    // nothing can't appear here -- the caller knows its own query list and reads absence as 0.
    bool hasQueryId = std::any_of(results.begin(), results.end(), [](const Result& r) { return r.queryId.has_value(); });
    if (hasQueryId) {
        std::vector<std::string> order;
        std::map<std::string, std::pair<std::size_t, std::set<std::string>>> byQuery; // matches, chorales
        for (const Result& r : results) {
            const std::string id = r.queryId.value_or("");
            if (!byQuery.count(id)) order.push_back(id);
            auto& entry = byQuery[id];
            ++entry.first;
            entry.second.insert(r.choraleId);
        }
        nlohmann::json queries = nlohmann::json::array();
        for (const std::string& id : order) {
            queries.push_back({
                {"queryId", id},
                {"matches", byQuery[id].first},
                {"choraleCount", byQuery[id].second.size()},
            });
        }
        j["byQuery"] = std::move(queries);
    }

    std::cout << dumpJson(j, compact) << '\n';
    std::cerr << results.size() << " match(es)\n";
}

Results runQueries(const CorpusSearch& search, const nlohmann::json& j) {
    if (j.is_array()) return search.run(choralesearch::queryArrayFromJson(j));
    return search.run(choralesearch::queryFromJson(j));
}

struct Failure {
    int exitCode;
    std::string message;
};

// The exception being handled, as the exit code and the message the tool fails with.
Failure currentFailure() {
    try {
        throw;
    } catch (const nlohmann::json::exception& e) {
        return {kExitInvalidArgumentError, std::string("invalid JSON: ") + e.what()};
    } catch (const std::invalid_argument& e) {
        return {kExitValidationError, e.what()};
    } catch (const std::exception& e) {
        return {kExitError, e.what()};
    }
}

// The events of --progress on stdout, each with the id of the request like its answer.
choralesearch::ProgressCallback progressToStdout(const nlohmann::json& requestId) {
    return [requestId](const choralesearch::SearchProgress& progress) {
        nlohmann::ordered_json event = choralesearch::searchProgressEvent(progress);
        if (!requestId.is_null()) event["id"] = requestId;
        std::cout << event.dump() << std::endl;
    };
}

int serve(CorpusSearch& search) {
    for (std::string line; std::getline(std::cin, line);) {
        nlohmann::json answer;
        nlohmann::json requestId;
        try {
            const nlohmann::json request = nlohmann::json::parse(line);
            requestId = request.value("id", nlohmann::json());
            const bool reportsProgress = request.value("progress", false);
            search.setProgressCallback(reportsProgress ? progressToStdout(requestId) : choralesearch::ProgressCallback());
            // Reads the corpus for the first request, after that the files that changed.
            search.loadCorpus();
            const Results results = runQueries(search, request.at("query"));
            answer["results"] = resultsAsJson(results, request.value("groupByChorale", false));
        } catch (...) {
            const Failure failure = currentFailure();
            answer = {{"error", {{"exitCode", failure.exitCode}, {"message", failure.message}}}};
        }
        // Lets the caller check that the answer is to its request.
        if (!requestId.is_null()) answer["id"] = requestId;
        std::cout << answer.dump() << std::endl;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
        printUsage(argv[0]);
        return (argc < 2) ? kExitInvalidArgumentError : 0;
    }

    std::string corpusDir = argv[1];
    std::string queryFile;
    std::string queryString;
    bool haveQueryString = false;
    std::string format = "table";
    bool groupByChorale = false;
    bool stats = false;
    bool progress = false;
    bool compactOutput = false;
    bool serveRequests = false;

    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&](const char* flag) -> std::string {
            if (i + 1 >= argc) throw std::invalid_argument(std::string(flag) + " needs a value");
            return argv[++i];
        };
        try {
            if (arg == "--query-file") { queryFile = next("--query-file"); }
            else if (arg == "--query") { queryString = next("--query"); haveQueryString = true; }
            else if (arg == "--format") { format = next("--format"); }
            else if (arg == "--group-by-chorale") { groupByChorale = true; }
            else if (arg == "--stats") { stats = true; }
            else if (arg == "--compact-output") { compactOutput = true; }
            else if (arg == "--progress") { progress = true; }
            else if (arg == "--serve") { serveRequests = true; }
            else if (arg == "--help" || arg == "-h") { printUsage(argv[0]); return 0; }
            else {
                std::cerr << "Unknown option: " << arg << "\n";
                printUsage(argv[0]);
                return kExitInvalidArgumentError;
            }
        } catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << "\n";
            return kExitInvalidArgumentError;
        }
    }

    if (serveRequests) {
        if (argc != 3) {
            std::cerr << "Error: --serve takes no query and no other option\n\n";
            printUsage(argv[0]);
            return kExitInvalidArgumentError;
        }
        try {
            CorpusSearch search(corpusDir);
            return serve(search);
        } catch (...) {
            std::cerr << "Error: " << currentFailure().message << "\n";
            return kExitError;
        }
    }

    if (queryFile.empty() && !haveQueryString) {
        std::cerr << "Error: need --query or --query-file\n\n";
        printUsage(argv[0]);
        return kExitInvalidArgumentError;
    }
    if (!queryFile.empty() && haveQueryString) {
        std::cerr << "Error: --query and --query-file are mutually exclusive\n\n";
        printUsage(argv[0]);
        return kExitInvalidArgumentError;
    }
    if (format != "table" && format != "json") {
        std::cerr << "Error: --format must be 'table' or 'json'\n\n";
        printUsage(argv[0]);
        return kExitInvalidArgumentError;
    }
    if (groupByChorale && format != "json") {
        std::cerr << "Error: --group-by-chorale requires --format json\n\n";
        printUsage(argv[0]);
        return kExitInvalidArgumentError;
    }
    if (compactOutput && format != "json" && !stats) {
        std::cerr << "Error: --compact-output requires JSON output (--format json or --stats)\n\n";
        printUsage(argv[0]);
        return kExitInvalidArgumentError;
    }
    if (stats && groupByChorale) {
        std::cerr << "Error: --stats and --group-by-chorale are mutually exclusive\n\n";
        printUsage(argv[0]);
        return kExitInvalidArgumentError;
    }

    try {
        nlohmann::json j;
        if (haveQueryString) {
            j = nlohmann::json::parse(queryString, nullptr, true, /*ignore_comments=*/true);
        } else {
            std::ifstream f(queryFile);
            if (!f.is_open()) throw std::runtime_error("Could not open query file: " + queryFile);
            j = nlohmann::json::parse(f, nullptr, true, /*ignore_comments=*/true);
        }
        CorpusSearch search(corpusDir);
        if (progress) search.setProgressCallback(choralesearch::progressToStderr());
        const Results results = runQueries(search, j);

        if (stats) {
            printStats(results, compactOutput); // stats are always JSON
        } else if (format == "json") {
            printJson(results, groupByChorale, compactOutput);
        } else {
            printTable(results);
        }
    } catch (...) {
        const Failure failure = currentFailure();
        std::cerr << "Error: " << failure.message << "\n";
        return failure.exitCode;
    }

    return 0;
}
