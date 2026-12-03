#pragma once

#include <istream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "ChoraleInfo.hpp"
#include "ChoraleLyrics.hpp"
#include "KeyContext.hpp"
#include "RegolaAnalysis.hpp"
#include "humlib.h"

namespace choralesearch {

// A passage in one key, from the first data line the key takes effect on to the last one before the next.
struct KeyRegion {
    int firstLineNumber = 0; // data lines
    int lastLineNumber = 0;
    hum::HumNum startPosition;
    hum::HumNum endPosition; // where the next region starts, or the end of the score
    bool containsPhraseStart = false;
    bool containsPhraseEnd = false;
};

class HumdrumChorale {
public:
    // Adds the computed spines where the file lacks them; with `withComputedSpines` false reads it as is.
    explicit HumdrumChorale(const std::string& path, bool withComputedSpines = true);

    // The same, for a score that only exists as text -- an upload, or another tool's output.
    // `id` stands in for what would otherwise be derived from the file name.
    HumdrumChorale(std::istream& contents, const std::string& id, bool withComputedSpines = true);

    const std::string& id() const { return m_id; }
    const std::string& path() const { return m_path; }

    // The spines, and word and syl where the chorale has lyrics.
    std::vector<std::string> availableFeatures() const;
    bool hasFeature(const std::string& name) const;

    hum::HTp spine(const std::string& feature, std::size_t voice) const;

    // The number of voices: the **kern spines the score has.
    std::size_t voiceCount() const;

    // One per **text spine under the soprano, see LyricsVerse.
    const ChoraleLyrics& lyrics() const { return m_lyrics; }
    std::size_t verseCount() const { return m_lyrics.verseCount(); }

    // Where the phrases end, in order: a fermata closes one, and fermata notes sounding at the same time
    // close one phrase together, where the last of them stops.
    std::vector<hum::HumNum> phraseEndings() const;

    // What the score states about itself as a whole, which a ChoraleFilter is held against. It reads the
    // reference records and walks the voices every time it is called, so ask once per chorale.
    ChoraleInfo collectInfo() const;

    // The data token the spine of `feature` and `voice` has on `lineNumber`, or nullptr when the
    // spine is missing, the line is no data line, or the voice holds its note there (a null
    // token). It goes straight to the line, so asking it of every onset of a corpus stays cheap.
    hum::HTp tokenAtLine(const std::string& feature, std::size_t voice, int lineNumber) const;
    // The same, but where the voice holds its note, the token of that note.
    hum::HTp soundingTokenAtLine(const std::string& feature, std::size_t voice, int lineNumber) const;

    // The degree of the note `voice` sounds on `lineNumber`. **deg has it where the note was struck,
    // so a note held into another key is measured in the key of the line.
    std::optional<std::string> soundingDegreeAtLine(std::size_t voice, int lineNumber) const;

    // The field of the spine on `lineNumber`, a null token included.
    hum::HTp fieldAtLine(const std::string& feature, std::size_t voice, int lineNumber) const;

    // The key of the last key designation above `lineNumber` (1-indexed), nullptr before the first. keyDeg is
    // reckoned from the key of the first note.
    const KeyContext* keyContextAtLine(int lineNumber) const;

    // The regola with the chords of `tags`, worked out once for each list of tags.
    const RegolaAnalysis& regolaAnalysis(const std::vector<std::string>& tags) const;

    // The passages in one key, in order. Split at the phrases, every phrase starts a region of its own.
    const std::vector<KeyRegion>& keyRegions(bool splitAtPhrases = false) const;

private:
    // What both constructors do once the file is parsed: add the computed spines, then note
    // down which spine answers to which feature name.
    void prepare(bool withComputedSpines);

    std::vector<KeyRegion> buildKeyRegions(const std::vector<hum::HumNum>& phraseEndings, bool splitAtPhrases);

    std::string m_path;
    std::string m_id;
    hum::HumdrumFile m_infile;
    std::map<std::string, std::vector<hum::HTp>> m_spinesByFeature;
    std::vector<std::optional<KeyContext>> m_keyContextByLine;
    std::vector<KeyRegion> m_keyRegions;
    std::vector<KeyRegion> m_keyRegionsByPhrase;
    ChoraleLyrics m_lyrics;
    mutable std::map<std::vector<std::string>, RegolaAnalysis> m_regolaAnalysesByTags;
};

} // namespace choralesearch
