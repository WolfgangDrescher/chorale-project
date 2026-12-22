#include "test_framework.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Modulations.hpp"

using choralesearch::applyModulations;
using choralesearch::isCantusFirmusKey;
using choralesearch::Modulation;

namespace {

// The rows of a score as one text, a line feed after each.
std::string lines(const std::vector<std::string>& rows) {
    std::string text;
    for (const std::string& row : rows) text += row + "\n";
    return text;
}

std::string modulated(const std::vector<std::string>& rows, const std::vector<Modulation>& mods) {
    hum::HumdrumFile infile;
    REQUIRE(infile.readString(lines(rows)));
    applyModulations(infile, "test", mods);
    std::stringstream out;
    out << infile;
    return out.str();
}

Modulation startingKey(const std::string& key) {
    return Modulation{.pos = "0/1", .measure = 0, .beat = hum::HumNum(1), .key = key};
}

Modulation cantusFirmusKey(const std::string& key) {
    return Modulation{.pos = "cf", .key = key};
}

std::string startIn(const std::string& key, const std::vector<std::string>& rows) {
    return modulated(rows, {startingKey(key)});
}

const std::vector<std::string> kPhrygianSource = {
    "**kern\t**kern",
    "*k[]\t*k[]",
    "*e:phr\t*e:phr",
    "4e\t4g",
    "*-\t*-",
};

const std::vector<std::string> kAnnotatedInAThenC = {
    "**kern\t**kern",
    "*k[]\t*k[]",
    "*a:\t*a:",
    "*C:\t*C:",
    "4e\t4g",
    "*-\t*-",
};

} // namespace

TEST_CASE(starting_key_is_annotated_below_a_differing_key_of_the_source) {
    const std::string result = startIn("G", {
        "**kern\t**kern",
        "*k[f#]\t*k[f#]",
        "*e:\t*e:",
        "4e\t4g",
        "*-\t*-",
    });
    CHECK_EQ(result, lines({
        "**kern\t**kern",
        "*k[f#]\t*k[f#]",
        "*e:\t*e:",
        "*G:\t*G:",
        "4e\t4g",
        "*-\t*-",
    }));
}

TEST_CASE(starting_key_the_source_states_is_not_written_again) {
    const std::vector<std::string> score = {
        "**kern\t**kern",
        "*k[f#]\t*k[f#]",
        "*e:\t*e:",
        "4e\t4g",
        "*-\t*-",
    };
    CHECK_EQ(startIn("e", score), lines(score));
}

TEST_CASE(starting_key_is_annotated_below_a_church_mode_of_the_source) {
    const std::string result = startIn("e", {
        "**kern\t**kern",
        "*k[]\t*k[]",
        "*e:phr\t*e:phr",
        "4e\t4g",
        "*-\t*-",
    });
    CHECK_EQ(result, lines({
        "**kern\t**kern",
        "*k[]\t*k[]",
        "*e:phr\t*e:phr",
        "*e:\t*e:",
        "4e\t4g",
        "*-\t*-",
    }));
}

TEST_CASE(cantus_firmus_key_replaces_the_key_of_the_source) {
    CHECK_EQ(modulated(kPhrygianSource, {cantusFirmusKey("a"), startingKey("C")}), lines(kAnnotatedInAThenC));
}

TEST_CASE(cantus_firmus_key_is_found_after_the_starting_key) {
    CHECK_EQ(modulated(kPhrygianSource, {startingKey("C"), cantusFirmusKey("a")}), lines(kAnnotatedInAThenC));
}

TEST_CASE(starting_key_is_inserted_where_the_source_has_none) {
    const std::string result = startIn("C", {
        "**kern\t**kern",
        "*k[]\t*k[]",
        "4c\t4e",
        "*-\t*-",
    });
    CHECK_EQ(result, lines({
        "**kern\t**kern",
        "*k[]\t*k[]",
        "*C:\t*C:",
        "4c\t4e",
        "*-\t*-",
    }));
}

TEST_CASE(annotations_are_read_with_the_key_of_the_cantus_firmus_apart_from_the_positions) {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "chorale-search-modulations.json";
    std::ofstream(path) << R"({"chor001": [["cf", "e:phr"], ["0/4", "a"], ["3/2+1/2", "C"]]})";
    const std::vector<Modulation> mods = choralesearch::readModulations(path).at("chor001");
    std::filesystem::remove(path);

    REQUIRE(mods.size() == 3u);
    CHECK(isCantusFirmusKey(mods[0]));
    CHECK_EQ(mods[0].key, std::string("e:phr"));
    CHECK(!isCantusFirmusKey(mods[1]));
    CHECK_EQ(mods[1].measure, 0);
    CHECK_EQ(mods[2].measure, 3);
    CHECK(mods[2].beat == hum::HumNum(5, 2));
}

TEST_MAIN()

TEST_CASE(undefined_key_is_written_as_the_undefined_key_of_humdrum) {
    hum::HumdrumFile infile;
    REQUIRE(infile.readString(lines({"**kern", "*k[]", "*C:", "=1", "4c", "4d", "*-"})));
    applyModulations(infile, "test", {Modulation{.pos = "1/2", .measure = 1, .beat = hum::HumNum(2), .key = "?"}});
    std::stringstream out;
    out << infile;
    CHECK_EQ(out.str(), lines({"**kern", "*k[]", "*C:", "=1", "4c", "*?:", "4d", "*-"}));
}

TEST_CASE(key_the_score_is_already_in_is_not_written_again) {
    hum::HumdrumFile infile;
    REQUIRE(infile.readString(lines({"**kern", "*k[]", "=1", "4c", "4d", "4e", "*-"})));
    applyModulations(infile, "test",
                     {Modulation{"1/1", 1, hum::HumNum(1), "C"}, Modulation{"1/2", 1, hum::HumNum(2), "C"},
                      Modulation{"1/3", 1, hum::HumNum(3), "a"}});
    std::stringstream out;
    out << infile;
    CHECK_EQ(out.str(), lines({"**kern", "*k[]", "*C:", "=1", "4c", "4d", "*a:", "4e", "*-"}));
}
