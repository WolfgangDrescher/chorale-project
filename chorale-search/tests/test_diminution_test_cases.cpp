#include "diminution_search.hpp"

// annotations/bach-diminution-test-cases.json holds single passages of chorales that are not annotated as a
// whole, each a test case of the queries of queries/diminutions.json: its "chorale", its "diminution", whether
// it is "expected", its "voice" and the "position" of a note or the positions of an occurrence by role, with a
// "comment" if it needs one.

namespace {

const fs::path kTestCases = kProjectDir / "annotations" / "bach-diminution-test-cases.json";

// A test case as the annotation of its note or occurrence.
nlohmann::json testCaseAnnotation(const nlohmann::json& testCase) {
    if (testCase.contains("position")) return nlohmann::json::array({testCase.at("position"), testCase.at("voice")});
    nlohmann::json annotation = testCase;
    for (const char* key : {"chorale", "diminution", "expected", "comment"}) annotation.erase(key);
    return annotation;
}

// "chor301 suspension alto 2/1 2/2 2/3", the positions in the order of the file.
std::string testCaseName(const nlohmann::ordered_json& testCase) {
    std::string name = testCase.value("chorale", "?") + " " + testCase.value("diminution", "?") + " " + testCase.value("voice", "?");
    for (const auto& [key, value] : testCase.items()) {
        const bool isPosition = key != "chorale" && key != "diminution" && key != "voice" && key != "comment";
        if (isPosition && value.is_string()) name += " " + value.get<std::string>();
    }
    return name;
}

void checkTestCase(const nlohmann::json& testCase, const nlohmann::json& diminutions) {
    const std::string diminution = testCase.at("diminution").get<std::string>();
    REQUIRE(diminutions.contains(diminution));
    SearchedChorale& searched = searchedChorale(testCase.at("chorale").get<std::string>(), {});
    const nlohmann::json annotation = testCaseAnnotation(testCase);
    const bool isFound = searched.found(diminution, annotation.is_object()).count(searched.annotationOccurrence(annotation));
    if (isFound == testCase.at("expected").get<bool>()) return;
    const std::string comment = testCase.contains("comment") ? ": " + testCase.at("comment").get<std::string>() : "";
    minitest::reportFailure(__FILE__, __LINE__, (isFound ? "is found" : "is not found") + comment);
}

} // namespace

int main() {
    const std::vector<Query> queries = diminutionQueries();
    const nlohmann::json diminutions = readDiminutions();
    std::ifstream testCasesFile(kTestCases);
    const nlohmann::ordered_json testCases = nlohmann::ordered_json::parse(testCasesFile);

    for (const nlohmann::ordered_json& testCase : testCases) {
        searchChorale(testCase.value("chorale", ""), queries);
        minitest::registry().push_back({testCaseName(testCase), [=] { checkTestCase(nlohmann::json(testCase), diminutions); }});
    }
    return minitest::minitestMain(__FILE__);
}
