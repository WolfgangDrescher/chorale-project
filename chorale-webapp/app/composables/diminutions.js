import { refAutoReset } from '@vueuse/core';
import annotations from '~~/../annotations/bach-diminutions.json';
import queries from '~~/../chorale-search/queries/diminutions.json';

// The diminutions of the analysis layer. Every position their queries name ("as": "$note") is a
// note marked in the color of the diminution; the tests of chorale-search check the queries. Of an occurrence
// only the note at `judgedPosition` is compared with the expectation.
export const DIMINUTIONS = [
    { id: 'consonantLeap', color: 'green' },
    { id: 'suspension', color: 'blue', judgedPosition: '$suspension' },
    { id: 'neighborNote', color: 'orange' },
    { id: 'passingNote', color: 'amber' },
    { id: 'accentedPassingNote', color: 'red' },
    { id: 'anticipation', color: 'yellow' },
    { id: 'leapingNeighborNote', color: 'purple' },
].map((diminution) => ({ ...diminution, queries: queries[diminution.id] }));

// By chorale and diminution, what is annotated by hand: notes as "measure/beat" and voice where they are attacked, or
// occurrences as their voice and where each of their notes sounds by its role. Uncertain with a "?" after the voice of a
// note, with "uncertain": true in an occurrence.
export const DIMINUTION_ANNOTATIONS = annotations;

// The question mark of a note annotated as uncertain, where no diminution gives it a color.
export const UNCERTAIN_COLOR = 'rgb(100 116 139)';

const opaque = (color) => color.replace(/ \/ [\d.]+\)$/, ')');

// Where the chip of the share `index` of a circle of `count` colors sits on its edge: above that share where it
// can, the upper right for a single color.
function chipAngle(index, count) {
    const start = (360 * index) / count;
    const end = (360 * (index + 1)) / count;
    return [45, 315, 135, 225].find((angle) => angle > start && angle < end) ?? (start + end) / 2;
}

// The annotator of the development server saves to the file while it annotates, which would reload the page.
if (import.meta.hot) {
    import.meta.hot.accept('~~/../annotations/bach-diminutions.json', (module) => {
        for (const choraleId of Object.keys(DIMINUTION_ANNOTATIONS)) delete DIMINUTION_ANNOTATIONS[choraleId];
        Object.assign(DIMINUTION_ANNOTATIONS, module.default);
    });
}

const VOICES = ['bass', 'tenor', 'alto', 'soprano'];

// The notes annotated for a diminution, by chorale, each as its voice, line, the lines of its occurrence and whether
// it is uncertain, which it is only where every annotation of it is. Empty until loaded.
export function useExpectedDiminutions(diminutionId) {
    const chorales = shallowRef(new Map());

    async function loadChorale(choraleId, diminutionAnnotations, judgedPosition) {
        const { positions } = await $fetch(`/positions/bach-370-chorales/${choraleId}.json`);
        // The first line of a position, as the tests of chorale-search read it.
        const lines = Object.fromEntries(Object.entries(positions).reverse().map(([line, position]) => [position, Number(line)]));
        const positionToLine = (position) => lines[position];
        const notes = diminutionAnnotations.flatMap((annotation) => {
            if (Array.isArray(annotation)) return [{ position: annotation[0], voiceName: annotation[1], uncertain: annotation[2] === '?' }];
            const { voice, uncertain = false, ...positionsByRole } = annotation;
            if (!judgedPosition) return Object.values(positionsByRole).map((position) => ({ position, voiceName: voice, uncertain }));
            const occurrenceLines = Object.values(positionsByRole).map(positionToLine).sort((x, y) => x - y);
            return [{ position: positionsByRole[judgedPosition.slice(1)], voiceName: voice, uncertain, lines: occurrenceLines }];
        });
        const byKey = new Map();
        for (const { position, voiceName, uncertain, lines: occurrenceLines = [positionToLine(position)] } of notes) {
            const note = { voice: VOICES.indexOf(voiceName) + 1, line: positionToLine(position), lines: occurrenceLines, uncertain };
            const key = `${note.voice}:${note.line}`;
            byKey.set(key, { ...note, uncertain: uncertain && (byKey.get(key)?.uncertain ?? true) });
        }
        return [choraleId, [...byKey.values()]];
    }

    watch(() => toValue(diminutionId), async (id) => {
        chorales.value = new Map();
        if (import.meta.server) return;
        const annotated = Object.entries(DIMINUTION_ANNOTATIONS).filter(([, diminutions]) => diminutions[id]);
        const { judgedPosition } = DIMINUTIONS.find((diminution) => diminution.id === id) ?? {};
        const loaded = await Promise.all(annotated.map(([choraleId, diminutions]) => loadChorale(choraleId, diminutions[id], judgedPosition)));
        if (toValue(diminutionId) === id) chorales.value = new Map(loaded);
    }, { immediate: true });

    return chorales;
}

// The notes of the diminutions of a chorale as the queries find them, searched once the first of them is
// shown, or, with `source` "annotated", as annotated by hand. While `annotating`, they are annotated as
// useDiminutionAnnotator does. While `testCasesOpen`, the shown ones are there as annotations by
// diminution and the notes of `highlightedPassage`, a voice and its positions, stand out.
export function useDiminutionAnalysis(choraleId, shownIds, { source = 'found', annotating = false, testCasesOpen = false, highlightedPassage = null } = {}) {
    const results = ref(null);

    async function fetchResults() {
        const body = DIMINUTIONS.flatMap(({ id, queries }) => queries.map((query) => ({ id, ...query, choraleFilter: { ids: choraleId } })));
        const response = await $fetch('/api/chorale-search', { method: 'POST', body });
        results.value = Object.values(response.results).flat();
    }

    watch(() => toValue(shownIds).length > 0, (shown) => {
        if (shown && !results.value) fetchResults();
    }, { immediate: true });

    // Each diminution as its occurrences, each the voice and the lines of its named positions, once however many
    // queries find it.
    const found = computed(() => {
        const byKey = Object.fromEntries(DIMINUTIONS.map(({ id }) => [id, new Map()]));
        for (const { queryId, voice, positionLines = {} } of results.value ?? []) {
            byKey[queryId].set(`${voice}:${JSON.stringify(positionLines)}`, { voice, positionLines });
        }
        return Object.fromEntries(Object.entries(byKey).map(([id, occurrencesByKey]) => [id, [...occurrencesByKey.values()]]));
    });

    const annotator = useDiminutionAnnotator(choraleId, {
        needed: () => toValue(source) === 'annotated' || toValue(annotating) || toValue(testCasesOpen),
        active: annotating,
        saves: computed(() => import.meta.dev && !toValue(testCasesOpen)),
    });

    // Beside the test cases a click only makes a candidate: it is not saved and gone once they close.
    let occurrencesBeforeTestCases = null;
    watch(() => toValue(testCasesOpen) && annotator.occurrences !== null, (shown) => {
        if (shown) occurrencesBeforeTestCases = annotator.occurrences;
        else if (occurrencesBeforeTestCases) annotator.occurrences = occurrencesBeforeTestCases;
    }, { immediate: true });

    const showsAnnotated = computed(() => toValue(source) === 'annotated' || toValue(annotating));
    const occurrences = computed(() => (showsAnnotated.value ? annotator.occurrences ?? {} : found.value));

    // The notes of the occurrences of each diminution, by id, e.g. "L52F3", and whether they are uncertain.
    const notesById = computed(() => Object.fromEntries(DIMINUTIONS.map(({ id }) => [
        id,
        (occurrences.value[id] ?? []).flatMap(({ voice, positionLines, uncertain = false }) => Object.values(positionLines).map((line) => ({ noteId: `L${line}F${voice}`, uncertain }))),
    ])));

    const legend = computed(() => DIMINUTIONS.map((diminution) => {
        const diminutionOccurrences = occurrences.value[diminution.id] ?? [];
        const uncertainCount = diminutionOccurrences.filter(({ uncertain }) => uncertain).length;
        return {
            ...diminution,
            shown: toValue(shownIds).includes(diminution.id),
            count: diminutionOccurrences.length - uncertainCount,
            uncertainCount,
        };
    }));

    const shown = computed(() => legend.value.filter((diminution) => diminution.shown));

    const shownAnnotations = computed(() => {
        if (!toValue(testCasesOpen)) return [];
        const annotations = annotator.occurrencesToAnnotations(occurrences.value);
        return shown.value.map(({ id }) => ({ id, annotations: annotations[id] ?? [] })).filter((diminution) => diminution.annotations.length);
    });

    // Highlighting a passage flashes it, a later redraw of the score does not.
    const flashing = refAutoReset(false, 600);
    watch(() => toValue(highlightedPassage), (passage) => {
        flashing.value = Boolean(passage);
    }, { flush: 'sync' });

    // A note of several diminutions is a circle divided between their colors, with a question mark on the edge of
    // each uncertain share. An uncertain suspension has its question mark at its dissonance.
    const notes = computed(() => {
        const sharesByNote = new Map();
        for (const { id, color } of shown.value) {
            if (id === 'suspension') continue;
            for (const { noteId, uncertain } of notesById.value[id]) {
                sharesByNote.set(noteId, [...(sharesByNote.get(noteId) ?? []), { color: highlightColorsByName[color], uncertain }]);
            }
        }
        const groups = new Map();
        for (const [noteId, shares] of sharesByNote) {
            const fill = shares.length === 1 ? shares[0].color : `conic-gradient(${shares.map(({ color }, index) => `${color} 0 ${(100 * (index + 1)) / shares.length}%`).join(', ')})`;
            const chips = shares.flatMap(({ color, uncertain }, index) => (uncertain ? [{ icon: 'lucide:question-mark', color: opaque(color), angle: chipAngle(index, shares.length) }] : []));
            const key = `${fill}:${JSON.stringify(chips)}`;
            const group = groups.get(key) ?? { color: fill, chips, items: [] };
            groups.set(key, { ...group, items: [...group.items, noteId] });
        }
        const suspensionShown = shown.value.some(({ id }) => id === 'suspension');
        const uncertainDissonances = (suspensionShown ? occurrences.value.suspension ?? [] : [])
            .filter(({ uncertain }) => uncertain)
            .map(({ voice, positionLines }) => `L${positionLines.$suspension}F${voice}`);
        // The notes clicked for a suspension that is not complete yet.
        const pending = annotator.pending.map(({ voice, line }) => `L${line}F${voice}`);
        const { voice: highlightedVoice, positions: highlightedPositions = [] } = (annotator.occurrences && toValue(highlightedPassage)) || {};
        const highlightedNotes = highlightedPositions.map((position) => `L${annotator.positionToLine(position)}F${VOICES.indexOf(highlightedVoice) + 1}`);
        return [
            ...groups.values(),
            { color: 'transparent', chips: [{ icon: 'lucide:question-mark', color: opaque(highlightColorsByName.blue), angle: 45 }], items: uncertainDissonances },
            { color: highlightColorsByName.blue, borderColor: 'rgb(59 130 246)', items: pending },
            { color: 'transparent', borderColor: 'rgb(23 23 23)', focus: flashing.value, items: highlightedNotes },
        ].filter(({ items }) => items.length);
    });

    // A suspension is a section over its notes, the preparation and the resolution hatched around the dissonance.
    // Held without a tie, the dissonance is the note of the preparation.
    const sections = computed(() => {
        if (!shown.value.some(({ id }) => id === 'suspension')) return [];
        const items = (occurrences.value.suspension ?? []).map(({ voice, positionLines: { $preparation, $suspension, $resolution } }) => ({
            voice,
            startLine: $preparation,
            endLine: $resolution,
            gaps: [{ startLine: $preparation, endLine: $suspension - 1 }, { startLine: $resolution, endLine: $resolution }],
        }));
        return [{ color: highlightColorsByName.blue, noteheads: true, items }];
    });

    // The occurrences the queries find in place of all annotations.
    async function annotateFound() {
        if (!results.value) await fetchResults();
        annotator.replace(found.value);
    }

    return { notes, sections, legend, shownAnnotations, annotator, annotateFound };
}
