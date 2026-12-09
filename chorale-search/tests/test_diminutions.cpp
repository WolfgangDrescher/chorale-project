#include "diminution_search.hpp"

// The queries of queries/diminutions.json, with which the webapp marks the diminutions of a chorale, must find
// exactly what annotations/bach-diminutions.json annotates by hand in each chorale it names. An uncertain
// annotation, ["3/2", "alto", "?"] or an occurrence with "uncertain": true, may be found or not. Each diminution of
// each chorale is a test case.

namespace {

const fs::path kAnnotations = kProjectDir / "annotations" / "bach-diminutions.json";

// "3/2 alto, 3/4 4/1 4/1+1/2 tenor"
std::string describe(const std::set<Occurrence>& occurrences, const std::vector<LinePosition>& positions) {
    std::string text;
    for (const auto& [lines, voice] : occurrences) {
        text += text.empty() ? "" : ", ";
        for (int line : lines) text += lineToPosition(line, positions) + " ";
        text += kVoiceNames[voice - 1];
    }
    return text;
}

bool isUncertain(const nlohmann::json& annotation) {
    if (annotation.is_object()) return annotation.value("uncertain", false);
    return annotation.size() > 2 && annotation.at(2) == "?";
}

// The queries find the annotations of a diminution in a chorale and no others.
void checkAnnotatedDiminution(const std::string& choraleId, const std::string& diminution, const nlohmann::json& annotations) {
    SearchedChorale& searched = searchedChorale(choraleId, {});
    bool asOccurrences = false;
    std::set<Occurrence> annotated;
    std::set<Occurrence> uncertain;
    for (const auto& annotation : annotations) {
        asOccurrences = asOccurrences || annotation.is_object();
        (isUncertain(annotation) ? uncertain : annotated).insert(searched.annotationOccurrence(annotation));
    }
    std::set<Occurrence> found;
    const std::set<Occurrence>& allFound = searched.found(diminution, asOccurrences);
    std::set_difference(allFound.begin(), allFound.end(), uncertain.begin(), uncertain.end(),
                        std::inserter(found, found.end()));
    std::set<Occurrence> notAnnotated, notFound;
    std::set_difference(found.begin(), found.end(), annotated.begin(), annotated.end(),
                        std::inserter(notAnnotated, notAnnotated.end()));
    std::set_difference(annotated.begin(), annotated.end(), found.begin(), found.end(),
                        std::inserter(notFound, notFound.end()));
    if (!notAnnotated.empty()) minitest::reportFailure(__FILE__, __LINE__, "found but not annotated: " + describe(notAnnotated, searched.positions));
    if (!notFound.empty()) minitest::reportFailure(__FILE__, __LINE__, "annotated but not found: " + describe(notFound, searched.positions));
}

} // namespace

TEST_CASE(every_annotated_diminution_has_queries) {
    const nlohmann::json diminutions = readDiminutions();
    const nlohmann::json annotations = readJson(kAnnotations);
    REQUIRE(!annotations.empty());
    for (const auto& [choraleId, annotatedDiminutions] : annotations.items()) {
        for (const auto& [diminution, annotatedNotes] : annotatedDiminutions.items()) CHECK(diminutions.contains(diminution));
    }
}

int main() {
    const std::vector<Query> queries = diminutionQueries();
    const nlohmann::json annotations = readJson(kAnnotations);

    // A diminution the annotations of a chorale leave out is not checked in it.
    for (const auto& [choraleId, annotatedDiminutions] : annotations.items()) {
        searchChorale(choraleId, queries);
        for (const auto& [diminution, diminutionAnnotations] : annotatedDiminutions.items()) {
            minitest::registry().push_back({choraleId + " " + diminution, [=] { checkAnnotatedDiminution(choraleId, diminution, diminutionAnnotations); }});
        }
    }
    return minitest::minitestMain(__FILE__);
}
