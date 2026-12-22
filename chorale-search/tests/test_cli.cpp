#include "test_framework.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/wait.h>

#include <nlohmann/json.hpp>

// End-to-end smoke test: do the actual compiled `chorale-search` and `chorale-info`
// binaries work when invoked the way a real user would invoke them? This is
// deliberately a handful of cases, not exhaustive coverage -- the search
// engine's own correctness across many use cases belongs in
// test_attributematcher.cpp / test_corpussearch.cpp, which check results
// directly instead of round-tripping through a subprocess and JSON/table
// text output.

namespace {

struct ProcessResult {
    int exitCode = -1;
    std::string stdOut;
};

std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    out += "'";
    return out;
}

// `inputLines` go to stdin, one per line.
ProcessResult runBinary(const std::string& binary, const std::vector<std::string>& args, const std::vector<std::string>& inputLines = {}) {
    std::string cmd = shellQuote(binary);
    for (const auto& arg : args) cmd += " " + shellQuote(arg);
    cmd += " 2>/dev/null";
    if (!inputLines.empty()) {
        std::string input = "printf '%s\\n'";
        for (const auto& line : inputLines) input += " " + shellQuote(line);
        cmd = input + " | " + cmd;
    }

    ProcessResult result;
    FILE* pipe = popen(cmd.c_str(), "r");
    REQUIRE(pipe != nullptr);
    std::array<char, 4096> buffer{};
    while (fgets(buffer.data(), buffer.size(), pipe)) result.stdOut += buffer.data();
    int status = pclose(pipe);
    result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return result;
}

ProcessResult runCli(const std::vector<std::string>& args, const std::vector<std::string>& inputLines = {}) {
    return runBinary(CHORALE_SEARCH_BINARY, args, inputLines);
}

std::string writeTempQueryFile(const std::string& jsonText) {
    auto path = minitest::tempFile("query.json");
    std::ofstream f(path);
    f << jsonText;
    return path.string();
}

std::string fixturesDir() {
    return std::filesystem::path(FIXTURE_CHORALE("chor029")).parent_path().string();
}

} // namespace

TEST_CASE(cli_help_exits_zero) {
    CHECK_EQ(runCli({"--help"}).exitCode, 0);
}

TEST_CASE(cli_with_no_arguments_exits_nonzero) {
    CHECK(runCli({}).exitCode != 0);
}

TEST_CASE(cli_missing_query_exits_nonzero) {
    CHECK(runCli({fixturesDir()}).exitCode != 0);
}

TEST_CASE(cli_nonexistent_corpus_exits_nonzero) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","pattern":[{"kern":"*"}]})");
    CHECK(runCli({"/nonexistent/corpus", "--query-file", queryFile}).exitCode != 0);
}

TEST_CASE(cli_query_argument_finds_the_same_matches_as_query_file) {
    // Same query, fed in both ways: --query (inline JSON, exercising that
    // runCli's shell-quoting survives the embedded double quotes) and
    // --query-file. Both must produce byte-identical output.
    std::string queryJson = R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})";
    auto queryFile = writeTempQueryFile(queryJson);

    auto viaQuery = runCli({fixturesDir(), "--query", queryJson, "--format", "json"});
    auto viaQueryFile = runCli({fixturesDir(), "--query-file", queryFile, "--format", "json"});

    REQUIRE(viaQuery.exitCode == 0);
    REQUIRE(viaQueryFile.exitCode == 0);
    CHECK_EQ(viaQuery.stdOut, viaQueryFile.stdOut);
}

TEST_CASE(cli_query_and_query_file_together_is_rejected) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","pattern":[{"kern":"*"}]})");
    auto result = runCli({fixturesDir(), "--query", "{}", "--query-file", queryFile});
    CHECK(result.exitCode != 0);
}

TEST_CASE(cli_json_format_matches_what_corpussearch_finds_directly) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})");
    auto result = runCli({fixturesDir(), "--query-file", queryFile, "--format", "json"});
    REQUIRE(result.exitCode == 0);

    nlohmann::json parsed;
    CHECK_NOTHROW(parsed = nlohmann::json::parse(result.stdOut));
    REQUIRE(parsed.is_array());
    CHECK_EQ(parsed.size(), std::size_t{51}); // 6+8+4+9+6+6+6+6 soprano fermatas across the 8 fixture chorales, see test_corpussearch.cpp
    REQUIRE(!parsed.empty());
    CHECK(parsed[0].contains("chorale"));
    CHECK(parsed[0].contains("voice"));
}

TEST_CASE(cli_table_format_has_a_header_plus_one_row_per_match) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})");
    auto result = runCli({fixturesDir(), "--query-file", queryFile}); // default format is "table"
    REQUIRE(result.exitCode == 0);
    CHECK_EQ(result.stdOut.substr(0, 7), std::string("chorale"));
    auto lineCount = std::count(result.stdOut.begin(), result.stdOut.end(), '\n');
    CHECK_EQ(lineCount, std::ptrdiff_t{52}); // 1 header + 51 matches
}

TEST_CASE(cli_accepts_an_array_of_queries_and_tags_results_with_query_id) {
    std::string queryJson = R"([
        {"id":"soprano","feature":"kern","voices":"soprano","pattern":[{"fermata":true}]},
        {"feature":"kern","voices":"bass","pattern":[{"fermata":true}]}
    ])";
    auto result = runCli({fixturesDir(), "--query", queryJson, "--format", "json"});
    REQUIRE(result.exitCode == 0);

    nlohmann::json parsed;
    CHECK_NOTHROW(parsed = nlohmann::json::parse(result.stdOut));
    REQUIRE(parsed.is_array());
    REQUIRE(!parsed.empty());
    CHECK(parsed[0].contains("queryId"));

    bool sawCustomId = false;
    bool sawPositionalIndex = false;
    for (const auto& entry : parsed) {
        std::string queryId = entry.at("queryId").get<std::string>();
        if (queryId == "soprano") sawCustomId = true;
        if (queryId == "1") sawPositionalIndex = true;
    }
    CHECK(sawCustomId);
    CHECK(sawPositionalIndex);
}

TEST_CASE(cli_single_object_json_output_never_has_a_query_id_field) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})");
    auto result = runCli({fixturesDir(), "--query-file", queryFile, "--format", "json"});
    REQUIRE(result.exitCode == 0);

    nlohmann::json parsed;
    CHECK_NOTHROW(parsed = nlohmann::json::parse(result.stdOut));
    REQUIRE(!parsed.empty());
    for (const auto& entry : parsed) CHECK(!entry.contains("queryId"));
}

TEST_CASE(cli_table_format_adds_query_id_column_only_for_array_input) {
    std::string queryJson = R"([{"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]}])";
    auto result = runCli({fixturesDir(), "--query", queryJson}); // default format is "table"
    REQUIRE(result.exitCode == 0);
    auto headerEnd = result.stdOut.find('\n');
    std::string header = result.stdOut.substr(0, headerEnd);
    CHECK(header.find("query_id") != std::string::npos);
}

TEST_CASE(cli_rejects_an_empty_query_array) {
    auto result = runCli({fixturesDir(), "--query", "[]"});
    CHECK(result.exitCode != 0);
}

TEST_CASE(cli_accepts_comments_inside_query_json) {
    auto queryFile = writeTempQueryFile(
        "{\n"
        "    // the driving feature\n"
        "    \"feature\": \"kern\",\n"
        "    \"voices\": \"soprano\",\n"
        "    \"pattern\": [{\"fermata\": true}] /* every held note */\n"
        "}\n");
    auto viaQuery = runCli({fixturesDir(), "--query", "{\"feature\":\"kern\",\"voices\":\"soprano\",\n// held\n\"pattern\":[{\"fermata\":true}]}", "--format", "json"});
    auto viaQueryFile = runCli({fixturesDir(), "--query-file", queryFile, "--format", "json"});
    REQUIRE(viaQuery.exitCode == 0);
    REQUIRE(viaQueryFile.exitCode == 0);
    CHECK_EQ(viaQuery.stdOut, viaQueryFile.stdOut);
}

TEST_CASE(cli_stats_reports_aggregates_instead_of_matches) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})");
    auto result = runCli({fixturesDir(), "--query-file", queryFile, "--stats"});
    REQUIRE(result.exitCode == 0);

    nlohmann::json parsed;
    CHECK_NOTHROW(parsed = nlohmann::json::parse(result.stdOut));
    CHECK_EQ(parsed.at("matches").get<std::size_t>(), std::size_t{51}); // same matches the json format reports
    CHECK_EQ(parsed.at("choraleCount").get<std::size_t>(), std::size_t{8});
    CHECK(!parsed.contains("byQuery")); // a single query has no per-query breakdown
}

TEST_CASE(cli_stats_breaks_a_query_array_down_by_query_id) {
    std::string queryJson = R"([
        {"id":"soprano","feature":"kern","voices":"soprano","pattern":[{"fermata":true}]},
        {"feature":"kern","voices":"bass","pattern":[{"fermata":true}]}
    ])";
    auto result = runCli({fixturesDir(), "--query", queryJson, "--stats"});
    REQUIRE(result.exitCode == 0);

    nlohmann::json parsed;
    CHECK_NOTHROW(parsed = nlohmann::json::parse(result.stdOut));
    REQUIRE(parsed.contains("byQuery"));
    REQUIRE(parsed.at("byQuery").is_array());
    CHECK_EQ(parsed.at("byQuery").size(), std::size_t{2});
    CHECK_EQ(parsed.at("byQuery")[0].at("queryId").get<std::string>(), std::string("soprano"));
    CHECK_EQ(parsed.at("byQuery")[1].at("queryId").get<std::string>(), std::string("1"));
}

TEST_CASE(cli_compact_output_writes_the_same_json_on_a_single_line) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})");
    auto indented = runCli({fixturesDir(), "--query-file", queryFile, "--format", "json", "--group-by-chorale"});
    auto compact = runCli({fixturesDir(), "--query-file", queryFile, "--format", "json", "--group-by-chorale", "--compact-output"});
    REQUIRE(indented.exitCode == 0);
    REQUIRE(compact.exitCode == 0);
    CHECK_EQ(std::count(compact.stdOut.begin(), compact.stdOut.end(), '\n'), std::ptrdiff_t{1});
    CHECK(compact.stdOut.size() < indented.stdOut.size());
    CHECK(nlohmann::json::parse(compact.stdOut) == nlohmann::json::parse(indented.stdOut));
}

TEST_CASE(cli_compact_output_applies_to_stats) {
    auto queryFile = writeTempQueryFile(R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})");
    auto result = runCli({fixturesDir(), "--query-file", queryFile, "--stats", "--compact-output"});
    REQUIRE(result.exitCode == 0);
    CHECK_EQ(std::count(result.stdOut.begin(), result.stdOut.end(), '\n'), std::ptrdiff_t{1});
    CHECK_EQ(nlohmann::json::parse(result.stdOut).at("matches").get<std::size_t>(), std::size_t{51});
}

TEST_CASE(cli_compact_output_without_json_output_is_rejected) {
    auto result = runCli({fixturesDir(), "--query", "{}", "--compact-output"}); // the default format is the table
    CHECK(result.exitCode != 0);
}

TEST_CASE(cli_stats_and_group_by_chorale_are_mutually_exclusive) {
    auto result = runCli({fixturesDir(), "--query", "{}", "--stats", "--group-by-chorale", "--format", "json"});
    CHECK(result.exitCode != 0);
}

TEST_CASE(cli_serve_answers_every_request_with_one_line) {
    const std::string fermatas = R"({"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})";
    auto result = runCli({fixturesDir(), "--serve"}, {
        R"({"query":)" + fermatas + "}",
        R"({"query":{"feature":"nope"}})",
        "no json",
        R"({"query":)" + fermatas + R"(,"groupByChorale":true})",
    });
    REQUIRE(result.exitCode == 0);

    std::vector<nlohmann::json> answers;
    std::istringstream lines(result.stdOut);
    for (std::string line; std::getline(lines, line);) answers.push_back(nlohmann::json::parse(line));
    REQUIRE(answers.size() == 4u);
    CHECK_EQ(answers[0]["results"].size(), std::size_t{51});
    CHECK_EQ(answers[1]["error"]["exitCode"].get<int>(), 3);
    CHECK_EQ(answers[2]["error"]["exitCode"].get<int>(), 2);
    CHECK_EQ(answers[3]["results"].size(), std::size_t{8}); // the fixture chorales
    CHECK_EQ(answers[3]["results"]["chor029"].size(), std::size_t{6});
}

TEST_CASE(cli_serve_answers_with_the_id_of_the_request) {
    auto result = runCli({fixturesDir(), "--serve"}, {
        R"({"id":7,"query":{"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]}})",
        R"({"id":"second","query":{"feature":"nope"}})",
        R"({"query":{"feature":"nope"}})",
    });
    REQUIRE(result.exitCode == 0);

    std::vector<nlohmann::json> answers;
    std::istringstream lines(result.stdOut);
    for (std::string line; std::getline(lines, line);) answers.push_back(nlohmann::json::parse(line));
    REQUIRE(answers.size() == 3u);
    CHECK_EQ(answers[0]["id"].get<int>(), 7);
    CHECK(answers[0].contains("results"));
    CHECK_EQ(answers[1]["id"].get<std::string>(), std::string("second"));
    CHECK(answers[1].contains("error"));
    CHECK(!answers[2].contains("id"));
}

TEST_CASE(cli_serve_reports_progress_before_the_answer_where_asked) {
    const std::string fermatas = R"("query":{"feature":"kern","voices":"soprano","pattern":[{"fermata":true}]})";
    auto result = runCli({fixturesDir(), "--serve"}, {
        R"({"id":1,"progress":true,)" + fermatas + "}",
        R"({"id":2,)" + fermatas + "}",
    });
    REQUIRE(result.exitCode == 0);

    std::vector<nlohmann::json> lines;
    std::istringstream output(result.stdOut);
    for (std::string line; std::getline(output, line);) lines.push_back(nlohmann::json::parse(line));
    REQUIRE(lines.size() == 10u); // 8 fixture chorales, then the answer, then the answer of the second request
    for (std::size_t i = 0; i < 8; ++i) {
        CHECK_EQ(lines[i]["event"].get<std::string>(), std::string("search-progress"));
        CHECK_EQ(lines[i]["id"].get<int>(), 1);
        CHECK_EQ(lines[i]["choralesSearched"].get<std::size_t>(), i + 1);
    }
    CHECK(lines[8].contains("results"));
    CHECK_EQ(lines[8]["id"].get<int>(), 1);
    CHECK(lines[9].contains("results"));
    CHECK_EQ(lines[9]["id"].get<int>(), 2);
}

TEST_CASE(cli_serve_with_a_query_is_rejected) {
    auto result = runCli({fixturesDir(), "--serve", "--query", R"({"feature":"kern","pattern":[{"kern":"*"}]})"});
    CHECK_EQ(result.exitCode, 2);
}

TEST_CASE(info_positions_state_the_key_of_the_cantus_firmus_of_the_score_and_of_its_source) {
    const std::filesystem::path sourceDir = minitest::tempFile("source");
    const std::filesystem::path generatedDir = minitest::tempFile("generated");
    const std::filesystem::path positionsDir = minitest::tempFile("positions");
    std::filesystem::create_directories(sourceDir);
    std::filesystem::create_directories(generatedDir);
    std::ofstream(sourceDir / "chor001.krn") << "**kern\n*k[]\n*a:\n=1\n4a\n*-\n";
    std::ofstream(generatedDir / "chor001.krn") << "**kern\n*k[]\n*e:phr\n*a:\n=1\n4a\n*-\n";

    const ProcessResult result = runBinary(CHORALE_INFO_BINARY, {
        "--positions-dir", positionsDir.string(), "--source-kern-dir", sourceDir.string(), generatedDir.string(),
    });
    REQUIRE(result.exitCode == 0);

    std::ifstream file(positionsDir / "chor001.json");
    REQUIRE(file.is_open());
    const nlohmann::json positions = nlohmann::json::parse(file);
    CHECK_EQ(positions["positions"]["6"].get<std::string>(), std::string("1/1"));
    CHECK_EQ(positions["cantusFirmus"]["key"].get<std::string>(), std::string("e"));
    CHECK_EQ(positions["cantusFirmus"]["mode"].get<std::string>(), std::string("phrygian"));
    CHECK_EQ(positions["sourceCantusFirmus"]["key"].get<std::string>(), std::string("a"));
    CHECK_EQ(positions["sourceCantusFirmus"]["mode"].get<std::string>(), std::string("minor"));
}

TEST_MAIN()
