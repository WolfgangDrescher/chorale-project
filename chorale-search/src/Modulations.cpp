#include "Modulations.hpp"

#include "LinePositions.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace choralesearch {

namespace {

// A beat as the annotations write it: "3", or "3+1/2" with the part of a beat as a fraction.
hum::HumNum parseBeat(const std::string& text) {
    const std::size_t plus = text.find('+');
    return hum::HumNum(text) + (plus == std::string::npos ? hum::HumNum(0) : hum::HumNum(text.substr(plus + 1)));
}

const std::string kCantusFirmusPosition = "cf";

Modulation parseModulation(const std::string& pos, const std::string& key) {
    if (pos == kCantusFirmusPosition) return Modulation{.pos = pos, .key = key};
    auto slash = pos.find('/');
    if (slash == std::string::npos) {
        throw std::runtime_error("Invalid modulation position (expected measure/beat or cf): " + pos);
    }
    return Modulation{
        .pos = pos,
        .measure = std::stoi(pos.substr(0, slash)),
        .beat = parseBeat(pos.substr(slash + 1)),
        .key = key,
    };
}

bool isInitialModulation(const Modulation& mod) {
    return mod.measure == 0 || (mod.measure == 1 && mod.beat == hum::HumNum(1));
}

std::set<int> kernTracks(hum::HumdrumFile& infile) {
    std::vector<hum::HTp> starts;
    infile.getKernSpineStartList(starts);
    std::set<int> tracks;
    for (hum::HTp start : starts) tracks.insert(start->getTrack());
    return tracks;
}

// "*G:", "*g:dor": a key with a mode already has its colon.
std::string keyDesignation(const std::string& key) {
    return key.find(':') == std::string::npos ? "*" + key + ":" : "*" + key;
}

void setKeyOnLine(hum::HLp line, const std::set<int>& tracks, const std::string& key) {
    for (int i = 0; i < line->getFieldCount(); ++i) {
        hum::HTp token = line->token(i);
        if (tracks.count(token->getTrack())) token->setText(keyDesignation(key));
    }
    // HumdrumLine caches its full text (it is itself a std::string, rebuilt
    // from tokens on creation); regenerate it now that tokens changed.
    line->createLineFromTokens();
}

bool designatesKey(hum::HumdrumLine& line, const std::string& key) {
    for (int i = 0; i < line.getFieldCount(); ++i) {
        if (line.token(i)->isKeyDesignation()) return *line.token(i) == keyDesignation(key);
    }
    return false;
}

// The time of the first data line at the position, see LinePositions.hpp for how it is counted.
hum::HumNum findTimestamp(hum::HumdrumFile& infile, int measure, hum::HumNum beat) {
    for (const LinePosition& position : linePositions(infile)) {
        if (position.measure == measure && position.beat == beat) {
            return infile[position.line - 1].getDurationFromStart();
        }
    }
    return hum::HumNum(-1);
}

// Applies the first modulation below the key signature (*k[...]). The key the source states there is that of the
// cantus firmus: its annotation replaces it, a starting key that differs follows it.
void applyInitialModulation(hum::HumdrumFile& infile, const std::set<int>& tracks, const std::string& choraleId, const Modulation& mod) {
    int keySigIndex = -1;
    for (int i = 0; i < infile.getLineCount(); ++i) {
        if (infile[i].isKeySignature()) {
            keySigIndex = i;
            break;
        }
    }
    if (keySigIndex < 0) {
        std::cerr << choraleId << ": no key signature (*k[...]) found, skipping initial modulation\n";
        return;
    }

    int nextIndex = keySigIndex + 1;
    const bool sourceHasKey = nextIndex < infile.getLineCount() && infile[nextIndex].isKeyDesignation();
    if (sourceHasKey && isCantusFirmusKey(mod)) {
        setKeyOnLine(&infile[nextIndex], tracks, mod.key);
    } else if (!sourceHasKey || !designatesKey(infile[nextIndex], mod.key)) {
        hum::HLp newLine = infile.insertNullInterpretationLineAboveIndex(sourceHasKey ? nextIndex + 1 : nextIndex);
        setKeyOnLine(newLine, tracks, mod.key);
    }
}

// Whether the modulation could be placed.
bool applyModulation(hum::HumdrumFile& infile, const std::set<int>& tracks, const std::string& choraleId, const Modulation& mod) {
    hum::HumNum timestamp = findTimestamp(infile, mod.measure, mod.beat);
    if (timestamp.isNegative()) {
        std::cerr << choraleId << ": no note found at " << mod.pos << ", skipping modulation to " << mod.key
                  << "\n";
        return false;
    }
    // insertNullInterpretationLineAbove() would walk back past a barline that
    // shares the same timestamp (e.g. a modulation on beat 1), landing the new
    // key *before* the barline instead of at the start of the new measure.
    // insertNullInterpretationLine() only walks back past local comments, so
    // it lands right above the data line but below any preceding barline.
    hum::HLp newLine = infile.insertNullInterpretationLine(timestamp);
    setKeyOnLine(newLine, tracks, mod.key);
    return true;
}

} // namespace

bool isCantusFirmusKey(const Modulation& mod) {
    return mod.pos == kCantusFirmusPosition;
}

std::map<std::string, std::vector<Modulation>> readModulations(const std::filesystem::path& path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        throw std::runtime_error("Could not open modulations file: " + path.string());
    }
    nlohmann::json root = nlohmann::json::parse(f, nullptr, true, /*ignore_comments=*/true);

    std::map<std::string, std::vector<Modulation>> byChorale;
    for (const auto& [choraleId, modsJson] : root.items()) {
        std::vector<Modulation>& mods = byChorale[choraleId];
        for (const auto& entry : modsJson) {
            mods.push_back(parseModulation(entry.at(0).get<std::string>(), entry.at(1).get<std::string>()));
        }
    }
    return byChorale;
}

void applyModulations(hum::HumdrumFile& infile, const std::string& choraleId, const std::vector<Modulation>& mods) {
    if (mods.empty()) return;

    std::set<int> tracks = kernTracks(infile);

    // The key of the cantus firmus goes first wherever the annotations have it.
    auto initial = std::find_if(mods.begin(), mods.end(), isCantusFirmusKey);
    if (initial == mods.end()) initial = std::find_if(mods.begin(), mods.end(), isInitialModulation);
    if (initial != mods.end()) applyInitialModulation(infile, tracks, choraleId, *initial);

    std::string currentKey = initial != mods.end() ? initial->key : "";
    for (const auto& mod : mods) {
        if (initial != mods.end() && mod.pos == initial->pos) continue;
        if (mod.key == currentKey) continue;
        if (applyModulation(infile, tracks, choraleId, mod)) currentKey = mod.key;
    }

    // See the header: the inserted lines are text-only until this round trip, which is what
    // lets the caller run the analysis tools over the result.
    std::stringstream modulated;
    modulated << infile;
    infile.readString(modulated.str());
}

} // namespace choralesearch
