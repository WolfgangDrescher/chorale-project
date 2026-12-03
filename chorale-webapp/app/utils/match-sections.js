// The lines the voice a result was found in covers: those of the match, and of its own linked sections, which for a
// parallel reach back to the note it holds into the first sonority.
function lineRangeOf(item) {
    const own = (item.linkedSections ?? []).filter(({ voice }) => voice === item.voice);
    return {
        startLine: Math.min(item.startLine, ...own.map(({ startLine }) => startLine)),
        endLine: Math.max(item.endLine, ...own.map(({ endLine }) => endLine)),
    };
}

// The sections of notes a result links in other voices than the one it was found in (the other voice of a parallel,
// the voice of a hint-<voice> key, the voice of a group), each from its start line to its end line.
function otherSectionsOfResult(item) {
    return (item.linkedSections ?? []).filter(({ voice }) => voice !== item.voice);
}

// A section over a single line of a voice is a single note.
function isSingleNoteSection({ startLine, endLine }) {
    return startLine === endLine;
}

// The single notes a result links in other voices, as HighlightedScore circles them.
export function linkedNoteIdsOfResult(item) {
    return otherSectionsOfResult(item).filter(isSingleNoteSection).map(({ voice, startLine }) => `L${startLine}F${voice}`);
}

// The text of a verse over the lines of a result, where it reads the lyrics.
function textSectionsOf(item) {
    return (item.verses ?? []).map((verse) => ({ type: 'text', verse, ...lineRangeOf(item) }));
}

// A result is a section over the voice it was found in, with the sections it links in other voices, which
// HighlightedScore draws as frames in the same color. A voice that the pattern names only at some of
// its positions is marked at those and not in between. The gaps of a result and of its sections are what a
// repeat took that may be empty. A result driven by word or syl is the text itself,
// a section per verse; a lyrics value on another feature links the text of its verses.
export function sectionsOfResult(item) {
    const linkedSections = otherSectionsOfResult(item).filter((section) => !isSingleNoteSection(section)).map(({ voice, startLine, endLine, gaps }) => ({ voice, startLine, endLine, gaps }));
    if (item.feature === 'word' || item.feature === 'syl') {
        return textSectionsOf(item).map((section, index) => ({ ...section, linkedSections: index === 0 ? linkedSections : [] }));
    }
    return [{
        voice: item.voice,
        ...lineRangeOf(item),
        gaps: item.gaps,
        linkedSections: [...linkedSections, ...textSectionsOf(item)],
    }];
}

// The sections as the page of a chorale reads them from its link: "4:12-15~1:12-14,4:30-31" is a
// voice and its lines for each section, joined with "~" to the sections it links in other voices;
// "4:12-18_14-16" has a gap over the lines 14 to 16; "t1:27-38" is the text of verse 1 over those
// lines (see pages/chorale/bach/[id].vue).
export function matchesParameter(sections) {
    const gapsText = (gaps) => (gaps ?? []).map(({ startLine, endLine }) => `_${startLine}-${endLine}`).join('');
    const text = ({ type, voice, verse, startLine, endLine, gaps }) => `${type === 'text' ? 't' + verse : voice}:${startLine}-${endLine}${gapsText(gaps)}`;
    return sections.map((section) => [section, ...section.linkedSections].map(text).join('~')).join(',');
}
