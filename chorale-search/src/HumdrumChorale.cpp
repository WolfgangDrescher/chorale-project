#include "HumdrumChorale.hpp"

#include <algorithm>
#include <filesystem>
#include <stdexcept>

#include "ComputedSpines.hpp"
#include "QueryValidation.hpp"

namespace fs = std::filesystem;

namespace choralesearch {

namespace {

// How many regola analyses a chorale keeps, one for each list of tags. A query and each of its groups may
// ask for a list of its own, so a few are kept side by side.
constexpr std::size_t kMaxRegolaAnalyses = 4;

} // namespace

HumdrumChorale::HumdrumChorale(const std::string& path, bool withComputedSpines) : m_path(path) {
    m_id = fs::path(path).stem().string();

    if (!m_infile.read(path)) {
        throw std::runtime_error("Could not parse Humdrum file: " + path);
    }

    prepare(withComputedSpines);
}

HumdrumChorale::HumdrumChorale(std::istream& contents, const std::string& id, bool withComputedSpines) : m_id(id) {
    if (!m_infile.read(contents)) {
        throw std::runtime_error("Could not parse Humdrum data: " + id);
    }

    prepare(withComputedSpines);
}

void HumdrumChorale::prepare(bool withComputedSpines) {
    if (withComputedSpines) {
        try {
            addComputedSpinesWhereMissing(m_infile);
        } catch (const std::runtime_error& e) {
            throw std::runtime_error(m_id + ": " + e.what());
        }
    }

    int maxTrack = m_infile.getMaxTrack();
    for (int track = 1; track <= maxTrack; ++track) {
        hum::HTp start = m_infile.getTrackStart(track);
        if (!start || !start->isExclusiveInterpretation()) continue;
        std::string type = start->getDataType();
        if (type.rfind("**", 0) == 0) type = type.substr(2);
        m_spinesByFeature[type].push_back(start);
    }

    // The lyrics sit under the soprano, the last **kern spine, one **text spine per verse.
    const auto textSpines = m_spinesByFeature.find("text");
    if (textSpines != m_spinesByFeature.end() && voiceCount() > 0) {
        m_lyrics = ChoraleLyrics(spine("kern", voiceCount()), textSpines->second);
    }

    // All voices share the key designations, so the first one is read.
    // keyDeg is reckoned from the key of the first note, below a church mode of the source.
    std::optional<KeyContext> current;
    std::optional<KeyContext> starting;
    bool beforeFirstNote = true;
    const int kernTrack = spine("kern", 1) ? spine("kern", 1)->getTrack() : -1;
    m_keyContextByLine.assign(m_infile.getLineCount(), std::nullopt);
    for (int i = 0; i < m_infile.getLineCount(); ++i) {
        if (m_infile[i].isInterpretation()) {
            for (int field = 0; field < m_infile[i].getFieldCount(); ++field) {
                hum::HTp token = m_infile[i].token(field);
                if (token->getTrack() != kernTrack) continue;
                if (std::optional<KeyContext> designated = keyContextFromDesignation(*token)) {
                    if (beforeFirstNote) starting = designated;
                    // A score that starts with an undefined key has no degrees.
                    if (starting) designated->keyDeg = keyScaleDegree(designated->key, starting->key, starting->mode);
                    current = designated;
                } else if (token->isUndefinedKey()) {
                    current = KeyContext{.key = kUndefinedKey};
                }
                break;
            }
        }
        if (m_infile[i].isData()) beforeFirstNote = false;
        m_keyContextByLine[i] = current;
    }

    const std::vector<hum::HumNum> endings = phraseEndings();
    m_keyRegions = buildKeyRegions(endings, false);
    m_keyRegionsByPhrase = buildKeyRegions(endings, true);
}

namespace {

void markPhraseBoundaries(KeyRegion& region, const std::vector<hum::HumNum>& phraseEndings) {
    hum::HumNum phraseStart(0);
    for (const hum::HumNum& phraseEnd : phraseEndings) {
        if (region.startPosition <= phraseStart && phraseStart < region.endPosition) region.containsPhraseStart = true;
        if (region.startPosition < phraseEnd && phraseEnd <= region.endPosition) region.containsPhraseEnd = true;
        phraseStart = phraseEnd;
    }
}

} // namespace

std::vector<KeyRegion> HumdrumChorale::buildKeyRegions(const std::vector<hum::HumNum>& phraseEndings, bool splitAtPhrases) {
    std::vector<KeyRegion> regions;
    std::size_t nextPhraseEnding = 0;
    for (int i = 0; i < m_infile.getLineCount(); ++i) {
        if (!m_infile[i].isData()) continue;
        const hum::HumNum position = m_infile[i].getDurationFromStart();
        bool phraseStarts = false;
        for (; nextPhraseEnding < phraseEndings.size() && phraseEndings[nextPhraseEnding] <= position; ++nextPhraseEnding) {
            phraseStarts = true;
        }
        const bool keyChanges = !regions.empty() && m_keyContextByLine[regions.back().lastLineNumber - 1] != m_keyContextByLine[i];
        if (regions.empty() || keyChanges || (splitAtPhrases && phraseStarts)) {
            if (!regions.empty()) regions.back().endPosition = position;
            regions.push_back({.firstLineNumber = i + 1, .startPosition = position});
        }
        regions.back().lastLineNumber = i + 1;
    }
    if (regions.empty()) return regions;
    regions.back().endPosition = m_infile.getScoreDuration();
    for (KeyRegion& region : regions) markPhraseBoundaries(region, phraseEndings);
    return regions;
}

const std::vector<KeyRegion>& HumdrumChorale::keyRegions(bool splitAtPhrases) const {
    return splitAtPhrases ? m_keyRegionsByPhrase : m_keyRegions;
}

std::vector<std::string> HumdrumChorale::availableFeatures() const {
    std::vector<std::string> names;
    names.reserve(m_spinesByFeature.size());
    for (const auto& [name, spines] : m_spinesByFeature) names.push_back(name);
    if (verseCount() > 0) {
        names.push_back("syl");
        names.push_back("word");
        std::sort(names.begin(), names.end());
    }
    return names;
}

bool HumdrumChorale::hasFeature(const std::string& name) const {
    if (isLyricsDrivingFeature(name)) return verseCount() > 0;
    if (name == "key") return !m_keyRegions.empty();
    return m_spinesByFeature.count(name) > 0;
}

hum::HTp HumdrumChorale::spine(const std::string& feature, std::size_t voice) const {
    auto it = m_spinesByFeature.find(feature);
    if (it == m_spinesByFeature.end()) return nullptr;
    if (voice < 1 || voice > it->second.size()) return nullptr;
    return it->second[voice - 1];
}

std::size_t HumdrumChorale::voiceCount() const {
    std::size_t count = 0;
    while (spine("kern", count + 1)) ++count;
    return count;
}

std::vector<hum::HumNum> HumdrumChorale::phraseEndings() const {
    std::vector<std::pair<hum::HumNum, hum::HumNum>> fermataNotes; // attacked at .first, over at .second
    for (std::size_t voice = 1; voice <= voiceCount(); ++voice) {
        hum::HTp start = spine("kern", voice);
        if (!start) continue;
        for (hum::HTp t = start->getNextToken(); t; t = t->getNextToken()) {
            if (!t->getOwner()->isData() || t->isNull() || t->isSecondaryTiedNote() || !t->hasFermata()) continue;
            fermataNotes.emplace_back(t->getDurationFromStart(), t->getDurationFromStart() + t->getTiedDuration());
        }
    }
    std::sort(fermataNotes.begin(), fermataNotes.end());

    std::vector<hum::HumNum> endings;
    for (const auto& [attacked, over] : fermataNotes) {
        bool sameChordAsPrevious = !endings.empty() && attacked < endings.back();
        if (sameChordAsPrevious) endings.back() = std::max(endings.back(), over);
        else endings.push_back(over);
    }
    return endings;
}

ChoraleInfo HumdrumChorale::collectInfo() const {
    // humlib's accessors are not const, though reading a score changes nothing.
    hum::HumdrumFile& file = const_cast<hum::HumdrumFile&>(m_infile);

    ChoraleInfo info;
    info.id = m_id;

    for (hum::HLp record : file.getReferenceRecords()) {
        if (record->getReferenceKey().rfind("OTL", 0) != 0) continue;
        const std::string title = decodeHtmlEntities(record->getReferenceValue());
        if (!title.empty()) info.titles.push_back(title);
    }

    // Every voice states the meters and the keys, so the first one speaks for the score.
    bool beforeFirstNote = true;
    std::optional<KeyChange> pendingKeyChange;
    for (hum::HTp token = spine("kern", 1); token; token = token->getNextToken()) {
        if (token->isData()) {
            beforeFirstNote = false;
            if (pendingKeyChange) {
                pendingKeyChange->line = token->getLineNumber();
                pendingKeyChange->durationFromStart = token->getDurationFromStart().getFloat();
                if (info.keyChanges.empty() || info.keyChanges.back().keyContext != pendingKeyChange->keyContext) {
                    info.keyChanges.push_back(*pendingKeyChange);
                }
                pendingKeyChange.reset();
            }
        }
        if (const std::optional<KeyContext> key = keyContextFromDesignation(*token)) {
            pendingKeyChange = KeyChange{.keyContext = *key, .signature = keySignature(key->key, key->mode)};
        } else if (token->isUndefinedKey()) {
            pendingKeyChange = KeyChange{.keyContext = {.key = kUndefinedKey}};
        }
        if (token->isTimeSignature()) {
            const std::string meter = token->substr(2);
            if (std::find(info.meters.begin(), info.meters.end(), meter) == info.meters.end()) {
                info.meters.push_back(meter);
            }
        } else if (beforeFirstNote && token->isKeyDesignation()) {
            const std::size_t colon = token->find(':');
            info.key = token->substr(1, colon - 1);
            info.mode = modeFromKeyDesignation(*info.key, token->substr(colon + 1));
            if (!info.cantusFirmus) info.cantusFirmus = KeyContext{.key = *info.key, .mode = *info.mode};
        } else if (beforeFirstNote && token->isUndefinedKey()) {
            // The key of the cantus firmus above it is not the key of the first note.
            info.key.reset();
            info.mode.reset();
        }
    }

    // The highest number a barline carries, so a pickup measure, which has none, is not counted.
    const std::vector<int> measureNumbers = file.getMeasureNumbers();
    if (!measureNumbers.empty()) info.measureCount = std::max(0, *std::max_element(measureNumbers.begin(), measureNumbers.end()));

    info.duration = file.getScoreDuration().getFloat();

    const bool startsInKey = !info.keyChanges.empty() && info.keyChanges.front().keyContext.key != kUndefinedKey;
    for (KeyChange& change : info.keyChanges) {
        const KeyContext& first = info.keyChanges.front().keyContext;
        if (startsInKey && change.keyContext.key != kUndefinedKey) {
            change.keyContext.keyDeg = keyScaleDegree(change.keyContext.key, first.key, first.mode);
        }
    }
    if (info.cantusFirmus && startsInKey) {
        const KeyContext& first = info.keyChanges.front().keyContext;
        info.cantusFirmus->keyDeg = keyScaleDegree(info.cantusFirmus->key, first.key, first.mode);
    }

    info.phraseCount = phraseEndings().size();
    return info;
}

const KeyContext* HumdrumChorale::keyContextAtLine(int lineNumber) const {
    if (lineNumber < 1 || lineNumber > static_cast<int>(m_keyContextByLine.size())) return nullptr;
    const std::optional<KeyContext>& context = m_keyContextByLine[lineNumber - 1];
    return context ? &*context : nullptr;
}

const RegolaAnalysis& HumdrumChorale::regolaAnalysis(const std::vector<std::string>& tags) const {
    const auto known = m_regolaAnalysesByTags.find(tags);
    if (known != m_regolaAnalysesByTags.end()) return known->second;
    // A loaded chorale outlives the search: without the limit it would keep an analysis for every list of tags
    // ever asked for. Dropped ones are worked out again when they are needed.
    if (m_regolaAnalysesByTags.size() >= kMaxRegolaAnalyses) m_regolaAnalysesByTags.clear();
    return m_regolaAnalysesByTags.emplace(tags, RegolaAnalysis(*this, tags)).first->second;
}

hum::HTp HumdrumChorale::tokenAtLine(const std::string& feature, std::size_t voice, int lineNumber) const {
    hum::HTp token = fieldAtLine(feature, voice, lineNumber);
    return token && !token->isNull() ? token : nullptr;
}

hum::HTp HumdrumChorale::soundingTokenAtLine(const std::string& feature, std::size_t voice, int lineNumber) const {
    hum::HTp token = fieldAtLine(feature, voice, lineNumber);
    return token && token->isNull() ? token->resolveNull() : token;
}

std::optional<std::string> HumdrumChorale::soundingDegreeAtLine(std::size_t voice, int lineNumber) const {
    hum::HTp degree = soundingTokenAtLine("deg", voice, lineNumber);
    if (!degree || !degree->isData()) return std::nullopt;
    hum::HTp note = soundingTokenAtLine("kern", voice, lineNumber);
    const KeyContext* keyAtNoteAttack = keyContextAtLine(degree->getLineNumber());
    const KeyContext* keyAtSustain = keyContextAtLine(lineNumber);
    const bool keyChanged = keyAtNoteAttack && keyAtSustain && *keyAtNoteAttack != *keyAtSustain;
    if (!keyChanged || !note || !note->isData() || note->isRest()) return std::string(*degree);
    if (keyAtSustain->key == kUndefinedKey) return std::nullopt;
    return keyScaleDegree(*note, keyAtSustain->key, keyAtSustain->mode);
}

hum::HTp HumdrumChorale::fieldAtLine(const std::string& feature, std::size_t voice, int lineNumber) const {
    hum::HTp start = spine(feature, voice);
    if (!start) return nullptr;
    hum::HumdrumFile* file = start->getOwner()->getOwner();
    if (lineNumber < 1 || lineNumber > file->getLineCount()) return nullptr;
    hum::HLp line = file->getLine(lineNumber - 1);
    if (!line->isData()) return nullptr;

    int track = start->getTrack();
    for (int field = 0; field < line->getFieldCount(); ++field) {
        hum::HTp candidate = line->token(field);
        // The leftmost field of the track, which for a split spine is the branch
        // getNextToken() follows.
        if (candidate->getTrack() == track) return candidate;
    }
    return nullptr;
}

} // namespace choralesearch
