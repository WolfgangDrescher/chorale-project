function getStaffIndexInMeasure(noteElem) {
    const staffElem = noteElem?.closest('.staff');
    const measureElem = staffElem?.closest('.measure');
    if (!staffElem || !measureElem) return null;
    const index = [...measureElem.querySelectorAll('.staff')].indexOf(staffElem);
    return index === -1 ? null : index;
}

// Finds any note/rest/whole-measure-rest belonging to `voice` inside `scopeElem` (a .measure
// or .system), purely to read off which staff that voice occupies there. Used as a fallback
// when the driving feature's own onset landed on a line where the target voice has no data
// record of its own -- e.g. a hint-<pair> spine changes because the OTHER voice in the pair
// moved while this one is still mid-note, so there's nothing at that exact line to anchor to
// directly, but the voice is still present (and occupies a fixed staff) throughout the piece.
function findVoiceStaffIndex(scopeElem, voice) {
    if (!scopeElem || voice == null) return null;
    const candidates = scopeElem.querySelectorAll('g[id^="note-L"], g[id^="rest-L"], g[id^="mrest-L"]');
    for (const elem of candidates) {
        const match = elem.id.match(/^(?:note|rest|mrest)-L\d+F(\d+)/);
        if (match && Number(match[1]) === voice) return getStaffIndexInMeasure(elem);
    }
    return null;
}

// Whether a note shares its staff with another voice, as in the piano setting of satb2gs.
function sharesStaff(noteElem) {
    return (noteElem?.closest('.staff')?.querySelectorAll('.layer:not(.bounding-box)').length ?? 0) > 1;
}

function getVoiceStaffRect(systemElem, voiceStaffIndex) {
    const staffsInFirstMeasure = systemElem?.querySelector('.measure')?.querySelectorAll('.staff');
    return getBBoxElem(staffsInFirstMeasure?.[voiceStaffIndex])?.getBoundingClientRect();
}

// Verovio keeps the accidental in its own <g class="accid"> next to the notehead, so the
// note's own bounding box starts at the notehead and cuts the accidental off. Return the
// accidental's box so the marker's left edge can include it.
function getAccidRect(elem) {
    const accidElem = elem?.querySelector?.('.accid:not(.bounding-box)');
    const rect = getBBoxElem(accidElem)?.getBoundingClientRect();
    return rect?.width > 0 ? rect : null;
}

// What a section is made of, in the order of the score: the stretches its pattern asks for and the gaps between
// them, each with its notes. `notes` are the notes of the section with their lines.
function splitIntoStretches(notes, gaps) {
    const inGap = (line) => gaps.some((gap) => gap.startLine <= line && line <= gap.endLine);
    // A note on several lines is in a gap only if all of them are.
    const byElem = new Map();
    for (const { line, elem, headElem } of notes) {
        byElem.set(elem, { elem, headElem, isGap: (byElem.get(elem)?.isGap ?? true) && inGap(line) });
    }
    const stretches = [];
    for (const { isGap, ...note } of byElem.values()) {
        if (stretches.at(-1)?.isGap === isGap) stretches.at(-1).notes.push(note);
        else stretches.push({ isGap, notes: [note] });
    }
    return stretches;
}

// The fill of a gap: the color of the section, far fainter, with stripes a little less faint.
function gapStyle(color) {
    const faint = (percent) => `color-mix(in srgb, ${color} ${percent}%, transparent)`;
    return {
        background: `repeating-linear-gradient(135deg, ${faint(22.5)} 0 3px, transparent 3px 8px), ${faint(32.5)}`,
        '--zig-zag-color': faint(41),
    };
}

// The markers of a section, one for each of its stretches on each system. A stretch the pattern asks for is a box
// around its notes over the staff of the voice, or over all staves: filled, or as an outline a frame. A gap fills
// what lies between: hatched, or in a frame as dashed lines. With `noteheads` all of them on a system span its
// noteheads only, from the highest to the lowest. What stands at the end of a system runs on to its edge and what
// stands at its start comes from it, with a zig-zag there, a frame left open.
function createMarkers(stretches, containerElem, color, voiceStaffIndex, outline, noteheads) {
    const containerRect = containerElem.getBoundingClientRect();
    // An outline sits a little further out than a fill, so its 5px border starts at the fill's edge
    // of another marker underneath instead of leaving a white gap to it.
    const extender = outline ? 20 : 15;
    const xOffset = 2;

    const systems = [];
    stretches.forEach((stretch, index) => {
        for (const { elem: noteElem, headElem } of stretch.notes) {
            const systemElem = noteElem.closest('g.system');
            if (systems.at(-1)?.systemElem !== systemElem) systems.push({ systemElem, parts: [], noteheadRects: [] });
            // A note held over from the system before has its head there.
            const head = headElem.closest('g.system') === systemElem ? headElem : noteElem;
            systems.at(-1).noteheadRects.push((head.querySelector('.notehead') ?? head).getBoundingClientRect());
            const rect = getBBoxElem(noteElem).getBoundingClientRect();
            const left = Math.min(rect.x, getAccidRect(noteElem)?.x ?? rect.x);
            const part = systems.at(-1).parts.at(-1);
            if (part?.index === index) {
                part.left = Math.min(part.left, left);
                part.right = Math.max(part.right, rect.right);
            } else {
                systems.at(-1).parts.push({ index, isGap: stretch.isGap, left, right: rect.right });
            }
        }
    });

    const markers = [];
    systems.forEach(({ systemElem, parts, noteheadRects }, systemIndex) => {
        let top;
        let height;
        if (noteheads) {
            const noteheadTop = Math.min(...noteheadRects.map((rect) => rect.top));
            const noteheadBottom = Math.max(...noteheadRects.map((rect) => rect.bottom));
            const padding = noteheadRects[0].height / 2;
            top = noteheadTop - padding - containerRect.y;
            height = noteheadBottom - noteheadTop + 2 * padding;
        } else {
            const voiceStaffRect = voiceStaffIndex != null ? getVoiceStaffRect(systemElem, voiceStaffIndex) : null;
            const staffs = systemElem.querySelectorAll('.measure .staff');
            const firstStaffRect = voiceStaffRect ?? getBBoxElem(staffs[0]).getBoundingClientRect();
            const lastStaffRect = voiceStaffRect ?? getBBoxElem(staffs[staffs.length - 1]).getBoundingClientRect();
            top = firstStaffRect.y - (extender / 2) - containerRect.y;
            height = lastStaffRect.y + lastStaffRect.height - firstStaffRect.y + extender;
        }

        const comesFromBefore = systemIndex > 0;
        const goesOn = systemIndex < systems.length - 1;
        if (comesFromBefore) parts[0].left = (selectBBoxElem(systemElem, '.measure .staff') ?? getBBoxElem(systemElem)).getBoundingClientRect().x;
        if (goesOn) {
            const lastMeasure = [...systemElem.querySelectorAll('.measure:not(.bounding-box)')].at(-1);
            parts.at(-1).right = getBBoxElem(lastMeasure.querySelector('.staff:not(.bounding-box)')).getBoundingClientRect().right;
        }

        parts.forEach((part, partIndex) => {
            const before = parts[partIndex - 1];
            const after = parts[partIndex + 1];
            const openLeft = !before && comesFromBefore;
            const openRight = !after && goesOn;
            // A gap reaches from the stretch before it to the one after it.
            const left = (part.isGap && before ? before.right + (extender / 2) : part.left - (extender / 2)) - containerRect.x + xOffset;
            const right = (part.isGap && after ? after.left - (extender / 2) : part.right + (extender / 2)) - containerRect.x + xOffset;
            const place = { left: `${left}px`, top: `${top}px`, width: `${right - left}px`, height: `${height}px` };
            const corners = { borderRadius: [openLeft || before, openRight || after, openRight || after, openLeft || before].map((flat) => flat ? '0' : '0.25rem').join(' ') };

            if (outline && part.isGap) {
                // The dashes keep a little off the frames beside them.
                const inset = (neighbour) => neighbour ? 3 : 0;
                markers.push(h('div', {
                    class: 'absolute z-30',
                    style: {
                        ...place,
                        left: `${left + inset(before)}px`,
                        width: `${right - left - inset(before) - inset(after)}px`,
                        borderTop: `5px dashed ${color}`,
                        borderBottom: `5px dashed ${color}`,
                    },
                }));
            } else if (outline) {
                markers.push(h('div', {
                    class: ['absolute z-30 border-[5px] border-solid', openLeft && 'border-l-0', openRight && 'border-r-0'],
                    style: { ...place, ...corners, borderColor: color },
                }));
            } else {
                markers.push(h('div', {
                    class: ['absolute', openLeft && 'bg-zig-zag-left', openRight && 'bg-zig-zag-right'],
                    style: { ...place, ...corners, ...(part.isGap ? gapStyle(color) : { backgroundColor: color, '--zig-zag-color': color }) },
                }));
            }
        });
    });
    return markers;
}

// A frame around exactly the given notes of one system, from the outermost edge of any of them to
// the outermost on each of the four sides, instead of around whole staves. A note is all of its
// parts: notehead, stem, flag, dots and accidental, which the bounding box of the note alone
// doesn't always cover.
function createFittedMarker(noteElems, containerElem, color) {
    const containerRect = containerElem.getBoundingClientRect();
    const rects = noteElems
        .flatMap((elem) => [
            getBBoxElem(elem)?.getBoundingClientRect(),
            elem.getBoundingClientRect(),
            ...[...elem.querySelectorAll('.notehead, .stem, .flag, .dots, .accid')].map((part) => part.getBoundingClientRect()),
        ])
        .filter((rect) => rect && (rect.width > 0 || rect.height > 0));
    if (!rects.length) return null;

    const left = Math.min(...rects.map((rect) => rect.left));
    const top = Math.min(...rects.map((rect) => rect.top));
    const right = Math.max(...rects.map((rect) => rect.right));
    const bottom = Math.max(...rects.map((rect) => rect.bottom));

    // The frame lies a little outside the notes, so its border doesn't touch them.
    const padding = 8;
    return h('div', {
        class: 'absolute z-30 rounded border-[5px] border-solid',
        style: {
            borderColor: color,
            width: `${right - left + padding * 2}px`,
            height: `${bottom - top + padding * 2}px`,
            left: `${left - padding - containerRect.x}px`,
            top: `${top - padding - containerRect.y}px`,
        },
    });
}

// The fields of the **text spines, as the ids of the syllables name them (syl-L27F5): verse 1 is the first.
function textFieldsOf(containerElem) {
    const fields = new Set();
    for (const elem of containerElem.querySelectorAll('g[id^="syl-L"]')) {
        const match = elem.id.match(/^syl-L\d+F(\d+)/);
        if (match) fields.add(Number(match[1]));
    }
    return [...fields].sort((a, b) => a - b);
}

// The box of a section of text: behind the syllables of its verse on its lines, from the first to the last on
// a system, hyphens and extender lines included. Where the text goes on to the next system the box ends in a
// zig-zag a little past the last syllable, and starts in one before the first on the next. As an outline (a
// linked section) each syllable gets a frame of its own, like a note.
function createTextMarkers(props, containerElem) {
    const field = textFieldsOf(containerElem)[props.verse - 1];
    if (field == null) return [];
    const syllableElems = [];
    for (let line = props.startLine; line <= props.endLine; line++) {
        const elem = containerElem.querySelector(`g#syl-L${line}F${field}`);
        if (elem) syllableElems.push(elem);
    }
    if (props.outline) return syllableElems.map((elem) => createFittedMarker([elem], containerElem, props.color)).filter(Boolean);

    const containerRect = containerElem.getBoundingClientRect();
    const paddingX = 2;
    const paddingY = 1;
    const brokenEdge = 6;
    const rectsBySystem = new Map();
    for (const elem of syllableElems) {
        const rect = getBBoxElem(elem)?.getBoundingClientRect();
        if (!rect || rect.width === 0) continue;
        const system = elem.closest('g.system');
        rectsBySystem.set(system, [...(rectsBySystem.get(system) ?? []), rect]);
    }
    const systems = [...rectsBySystem.keys()];
    return systems.map((system, index) => {
        const rects = rectsBySystem.get(system);
        const continuesLeft = index > 0;
        const continuesRight = index + 1 < systems.length;
        const left = Math.min(...rects.map((rect) => rect.left)) - (continuesLeft ? brokenEdge : 0);
        const right = Math.max(...rects.map((rect) => rect.right)) + (continuesRight ? brokenEdge : 0);
        const top = Math.min(...rects.map((rect) => rect.top));
        const bottom = Math.max(...rects.map((rect) => rect.bottom));
        return h('div', {
            class: [
                'absolute z-20',
                (continuesLeft || continuesRight) && 'bg-zig-zag-sm',
                continuesLeft && 'bg-zig-zag-left',
                continuesRight && 'bg-zig-zag-right',
                !continuesLeft && 'rounded-tl rounded-bl',
                !continuesRight && 'rounded-tr rounded-br',
            ],
            style: {
                backgroundColor: props.color,
                '--zig-zag-color': props.color,
                width: `${right - left + paddingX * 2}px`,
                height: `${bottom - top + paddingY * 2}px`,
                left: `${left - paddingX - containerRect.x}px`,
                top: `${top - paddingY - containerRect.y}px`,
            },
        });
    });
}

// The box of each figure on the screen. Its <text> is as high as the font's line, far higher than
// the figure, and the bounding box Verovio writes into it is not rendered, so it is mapped by hand.
function figuredBassRects(systemElem) {
    return [...(systemElem?.querySelectorAll('g.fb:not(.bounding-box) text') ?? [])].flatMap((textElem) => {
        const ctm = textElem.getScreenCTM();
        return [...textElem.querySelectorAll('.bounding-box rect')].map((rect) => {
            const [x, y, width, height] = ['x', 'y', 'width', 'height'].map((name) => Number(rect.getAttribute(name)));
            const topLeft = new DOMPoint(x, y).matrixTransform(ctm);
            const bottomRight = new DOMPoint(x + width, y + height).matrixTransform(ctm);
            return { left: topLeft.x, right: bottomRight.x, bottom: bottomRight.y };
        });
    });
}

// The bottom edge of the figured bass a label at `labelRect` would cover, or null if it covers none.
function coveredFiguredBassBottom(systemElem, labelRect) {
    const bottoms = figuredBassRects(systemElem)
        .filter((rect) => rect.right > labelRect.left && rect.left < labelRect.right && rect.bottom > labelRect.top)
        .map((rect) => rect.bottom);
    return bottoms.length ? Math.max(...bottoms) : null;
}

function selectBBoxElem(elem, selectors) {
    const selectedElem = elem?.querySelector(selectors);
    return getBBoxElem(selectedElem);
}

function getBBoxElem(elem) {
    return elem?.closest('svg')?.querySelector(`#bbox-${elem?.id} rect`) ?? elem;
}

export default {
    name: 'HighlightedSection',
    props: {
        startLine: Number,
        endLine: Number,
        voice: {
            type: Number,
            default: null,
        },
        color: String,
        // The lines of the section its pattern does not ask for, { startLine, endLine } each: drawn hatched, or in
        // a frame as dashed lines.
        gaps: {
            type: Array,
            default: () => [],
        },
        // Draws the section as a frame around the notes instead of filling it.
        outline: Boolean,
        // Fits the frame to the notes of the section (those of `voice`, or of every voice) instead of
        // spanning the staves they are on: one frame per system, around exactly those notes.
        fitBoundingBox: Boolean,
        // Spans only the noteheads of the section instead of the staff of its voice.
        noteheads: Boolean,
        // "notes": the notes of `voice` on the lines; "text": the text of `verse` there.
        type: {
            type: String,
            default: 'notes',
        },
        verse: {
            type: Number,
            default: null,
        },
        container: HTMLElement,
        label: {
            type: Object,
            default: null,
        },
    },
    setup(props) {

        const markers = [];
        const containerElem = props.container;
        const voice = props.voice != null ? fieldOfVoice(containerElem, props.voice) : null;

        if (props.type === 'text' && props.verse && containerElem) {
            const textMarkers = createTextMarkers(props, containerElem);
            return () => h('div', {}, textMarkers);
        }

        if (props.fitBoundingBox && containerElem) {
            const noteElemsBySystem = new Map();
            const add = (noteElem) => {
                const system = noteElem.closest('g.system');
                noteElemsBySystem.set(system, [...(noteElemsBySystem.get(system) ?? []), noteElem]);
            };
            for (let line = props.startLine; line <= props.endLine; line++) {
                const suffix = voice != null ? `L${line}F${voice}` : `L${line}F`;
                containerElem.querySelectorAll(`g[id^="note-${suffix}"]`).forEach(add);
            }
            // A voice that attacks nothing there is framed by the note it holds.
            if (!noteElemsBySystem.size && voice != null) {
                const held = soundingNoteElem(containerElem, props.startLine, voice);
                if (held) add(held);
            }
            const fittedMarkers = [...noteElemsBySystem.values()]
                .map((noteElems) => createFittedMarker(noteElems, containerElem, props.color))
                .filter(Boolean);
            return () => h('div', {}, fittedMarkers);
        }
        const noteSelector = (line, voice) => {
            const suffix = voice != null ? `L${line}F${voice}` : `L${line}F`;
            return `g[id^="note-${suffix}"], g[id^="rest-${suffix}"], g[id^="mrest-${suffix}"]`;
        };

        // The first note or rest of each line of the section, of `voice` or of any voice, and the note whose head
        // it marks. Where `voice` holds a note, its head is that note, in the place of what another voice attacks
        // on the line.
        const notesOnLines = (voice) => {
            const notes = [];
            for (let line = props.startLine; line <= props.endLine; line++) {
                const elem = containerElem?.querySelector(noteSelector(line, voice));
                if (elem) {
                    notes.push({ line, elem, headElem: elem });
                } else if (voice != null) {
                    const held = soundingNoteElem(containerElem, line, voice);
                    const attackedByOther = containerElem.querySelector(noteSelector(line, null));
                    if (held && attackedByOther) notes.push({ line, elem: attackedByOther, headElem: held });
                }
            }
            return notes;
        };

        // The target voice has no onset anywhere in [startLine, endLine] -- e.g. a driving
        // feature shared between two voices (hint-<pair>) changed because the OTHER voice in
        // the pair moved, while this one is still mid-note. Fall back to whichever voice DOES
        // have something there for horizontal/system positioning, but keep the highlight on
        // the correct voice's own staff (see findVoiceStaffIndex) rather than the fallback
        // voice's -- anchoring it to the wrong voice would misrepresent the match.
        let notes = notesOnLines(voice);
        const usedFallbackVoice = voice != null && !notes.length;
        if (usedFallbackVoice) notes = notesOnLines(null);
        const startElem = notes[0]?.headElem;
        const endElem = notes.at(-1)?.headElem;

        const voiceStaffIndex = voice == null
            ? null
            : usedFallbackVoice
                ? findVoiceStaffIndex(startElem?.closest('.measure') ?? startElem?.closest('.system'), voice)
                : getStaffIndexInMeasure(startElem) ?? getStaffIndexInMeasure(endElem);

        // A staff of two voices only tells them apart by their noteheads.
        const noteheads = props.noteheads || (voice != null && !usedFallbackVoice && sharesStaff(startElem));
        markers.push(...createMarkers(splitIntoStretches(notes, props.gaps), containerElem, props.color, voiceStaffIndex, props.outline, noteheads));

        let labelElem = null;
        const labelRef = ref(null);
        let labelTop = ref(null);
        if (props.label && props.label.value && markers.length > 0) {
            const firstMarker = markers[0];

            const position = props.label.position || 'top';

            const baseClasses = [
                'absolute',
                'text-sm',
                'bg-white/90',
                'rounded-md',
                'shadow',
                'p-2',
                'py-1',
                'z-1',
                'border',
                // 'pointer-events-none',
                'hover:z-2'
            ];

            // The label of a single line is centered on its marker, so the labels of neighbouring
            // lines stay apart; the label of a section starts where it starts.
            const isLine = props.startLine === props.endLine;
            const style = {
                left: isLine ? `calc(${firstMarker.props.style.left} + ${firstMarker.props.style.width} / 2)` : firstMarker.props.style.left,
                transform: isLine ? 'translateX(-50%)' : undefined,
                borderColor: props.color,
            };

            if (position === 'bottom') {
                style.top = `calc(${firstMarker.props.style.top} + ${firstMarker.props.style.height} + 0.4em)`;
                const systemElem = (startElem ?? endElem)?.closest('g.system');
                const markerBottom = parseFloat(firstMarker.props.style.top) + parseFloat(firstMarker.props.style.height);
                // The labels under the markers of a system, or of one voice in it, stand in one row.
                const rows = inject('bottomLabelRows', reactive(new Map()));
                const row = `${systemElem?.id}-${voiceStaffIndex}`;
                labelTop = computed(() => rows.has(row) ? `calc(${rows.get(row)}px + 0.4em)` : null);
                // Only the label's own width tells which figures it covers, so it moves below them once rendered.
                onMounted(() => {
                    const labelRect = labelRef.value?.getBoundingClientRect();
                    const fbBottom = labelRect && coveredFiguredBassBottom(systemElem, labelRect);
                    const top = fbBottom != null ? fbBottom - containerElem.getBoundingClientRect().y : markerBottom;
                    rows.set(row, Math.max(rows.get(row) ?? -Infinity, top));
                });
            } else {
                style.top = `calc(${firstMarker.props.style.top} - 2.3rem)`;
            }

            labelElem = () => h('div', { ref: labelRef, class: baseClasses.join(' '), style: { ...style, top: labelTop.value ?? style.top } }, props.label.value);
        }

        return () => h('div', {}, labelElem ? [labelElem(), ...markers] : markers);
    },
};
