import { onKeyStroke, useDebounceFn, useTimeoutFn } from '@vueuse/core';

const VOICES = ['bass', 'tenor', 'alto', 'soprano'];

// A note of the file, ["3/2+1/2", "alto"], or an occurrence, {"voice": "tenor", "preparation": "3/4", ...}, as the
// occurrences of the queries are: a voice and the lines of the named positions. Uncertain as ["3/2+1/2", "alto", "?"]
// or with "uncertain": true.
function annotationToOccurrence(annotation, positionToLine) {
    if (Array.isArray(annotation)) {
        const [position, voiceName, uncertain] = annotation;
        return { voice: VOICES.indexOf(voiceName) + 1, positionLines: { $note: positionToLine(position) }, uncertain: uncertain === '?' };
    }
    const { voice, uncertain = false, ...positionsByRole } = annotation;
    const positionLines = Object.fromEntries(Object.entries(positionsByRole).map(([role, position]) => [`$${role}`, positionToLine(position)]));
    return { voice: VOICES.indexOf(voice) + 1, positionLines, uncertain };
}

function occurrenceToAnnotation({ voice, positionLines, uncertain }, lineToPosition) {
    const voiceName = VOICES[voice - 1];
    if (Object.keys(positionLines).length === 1) {
        return [lineToPosition(Object.values(positionLines)[0]), voiceName, ...(uncertain ? ['?'] : [])];
    }
    // In the order of the score, however the occurrence names its notes.
    const rolesInScoreOrder = Object.entries(positionLines).sort(([, a], [, b]) => a - b);
    const positionsByRole = Object.fromEntries(rolesInScoreOrder.map(([name, line]) => [name.slice(1), lineToPosition(line)]));
    return { voice: voiceName, ...positionsByRole, ...(uncertain && { uncertain: true }) };
}

const occurrenceLines = ({ positionLines }) => Object.values(positionLines);
const firstLine = (occurrence) => Math.min(...occurrenceLines(occurrence));
// The occurrence a click on a note takes away or makes (un)certain: one of its notes, or of a suspension its
// dissonance, as in a chain of suspensions a resolution is the preparation of the next.
const isClickedBy = (occurrence, voice, line) => occurrence.voice === voice
    && ('$suspension' in occurrence.positionLines ? occurrence.positionLines.$suspension === line : occurrenceLines(occurrence).includes(line));

// The diminutions annotated by hand in a chorale, as occurrences by diminution, loaded once `needed`, and, while
// `active`, annotated with clicks on its notes: a click adds a note to `current` or takes it away, an
// `uncertain` one (Alt) adds it as uncertain or switches between certain and uncertain. A suspension is made of
// three clicks in one voice, its preparation, dissonance and resolution, and clicked on its dissonance after
// that. Escape drops an unfinished suspension, or else the chosen diminution. With saves, as in the development
// server, the annotations go to bach-diminutions.json.
export function useDiminutionAnnotator(choraleId, { needed, active, saves = false }) {
    const annotator = reactive({
        active,
        // Null until loaded.
        occurrences: null,
        // Null while a click only goes to its note. Carries over to the next chorale.
        current: useState('annotated-diminution', () => 'consonantLeap'),
        // The notes clicked so far for a suspension, each its voice and line.
        pending: [],
        // null, 'saving', 'saved' or 'failed'.
        status: null,
        error: null,
        saves,
        json: computed(() => formatDiminutionAnnotations({ [choraleId]: annotations.value })),
        occurrencesToAnnotations,
        positionToLine: (position) => lines?.get(position),
        issueUrl: computed(() => `${REPOSITORY_URL}/issues/new?${new URLSearchParams({ title: `Diminutions of ${choraleId}`, body: `\`\`\`json\n${annotator.json}\`\`\`` })}`),
        click,
        replace,
        clear,
        download,
    });

    let positions = null;
    let lines = null;

    async function load() {
        const score = await $fetch(`/positions/bach-370-chorales/${choraleId}.json`, { cache: 'no-store' });
        positions = new Map(Object.entries(score.positions).map(([line, position]) => [Number(line), position]));
        lines = new Map();
        for (const [line, position] of positions) {
            if (!lines.has(position)) lines.set(position, line);
        }
        const annotated = DIMINUTION_ANNOTATIONS[choraleId] ?? {};
        annotator.occurrences = Object.fromEntries(DIMINUTIONS.map(({ id }) => [
            id,
            (annotated[id] ?? []).map((annotation) => annotationToOccurrence(annotation, (position) => lines.get(position))),
        ]));
        saved.value = JSON.stringify(annotations.value);
    }

    watch(() => toValue(needed) && !annotator.occurrences, (shouldLoad) => {
        if (shouldLoad && import.meta.client) load();
    }, { immediate: true });

    watch(() => annotator.current, () => {
        annotator.pending = [];
    });

    // Not when Escape already closed a menu, a dialog or an input.
    onKeyStroke('Escape', (event) => {
        if (!annotator.active || event.defaultPrevented) return;
        if (annotator.pending.length) annotator.pending = [];
        else annotator.current = null;
    });

    // Occurrences by diminution as the file holds annotations, in the order of the score. Empty until loaded.
    function occurrencesToAnnotations(occurrencesById) {
        if (!annotator.occurrences) return {};
        return Object.fromEntries(Object.entries(occurrencesById).map(([id, occurrences]) => [
            id,
            [...occurrences].sort((a, b) => firstLine(a) - firstLine(b) || a.voice - b.voice).map((occurrence) => occurrenceToAnnotation(occurrence, (line) => positions.get(line))),
        ]));
    }

    const annotations = computed(() => occurrencesToAnnotations(annotator.occurrences ?? {}));

    function setOccurrences(id, occurrences) {
        annotator.occurrences = { ...annotator.occurrences, [id]: occurrences };
    }

    // In place of all annotations, the occurrences by diminution, e.g. as the queries find them. A suspension
    // stays an occurrence, of any other diminution every note is one of its own, as the file has them.
    function replace(occurrencesById) {
        annotator.pending = [];
        annotator.occurrences = Object.fromEntries(DIMINUTIONS.map(({ id }) => {
            const occurrences = occurrencesById[id] ?? [];
            if (id === 'suspension') return [id, occurrences];
            const notes = new Map(occurrences.flatMap(({ voice, positionLines }) => Object.values(positionLines).map((line) => [`${voice}:${line}`, { voice, positionLines: { $note: line } }])));
            return [id, [...notes.values()]];
        }));
    }

    function clear() {
        replace({});
    }

    // A click on the note `voice` attacks on `line`, or, `held`, holds there: only the dissonance of a
    // suspension can be a held note.
    function click({ voice, line, held = false, uncertain = false }) {
        if (!annotator.active || !annotator.occurrences || !positions.has(line)) return;
        const id = annotator.current;
        if (!id || (held && id !== 'suspension')) return;
        const occurrences = annotator.occurrences[id];
        const clicked = occurrences.find((occurrence) => isClickedBy(occurrence, voice, line));
        if (clicked) {
            const next = uncertain ? [{ ...clicked, uncertain: !clicked.uncertain }] : [];
            setOccurrences(id, occurrences.flatMap((occurrence) => (occurrence === clicked ? next : [occurrence])));
            return;
        }
        if (id !== 'suspension') {
            setOccurrences(id, [...occurrences, { voice, positionLines: { $note: line }, uncertain }]);
            return;
        }
        const pending = annotator.pending.filter((note) => note.voice === voice);
        if (pending.some((note) => note.line === line)) {
            annotator.pending = pending.filter((note) => note.line !== line);
            return;
        }
        annotator.pending = [...pending, { voice, line }].sort((a, b) => a.line - b.line);
        if (annotator.pending.length < 3) return;
        const [preparation, suspension, resolution] = annotator.pending.map((note) => note.line);
        setOccurrences(id, [...occurrences, { voice, positionLines: { $preparation: preparation, $suspension: suspension, $resolution: resolution }, uncertain }]);
        annotator.pending = [];
    }

    // Saves the block as chorNNN.json.
    function download() {
        const url = URL.createObjectURL(new Blob([annotator.json], { type: 'application/json' }));
        const link = document.createElement('a');
        link.href = url;
        link.download = `${choraleId}.json`;
        link.click();
        URL.revokeObjectURL(url);
    }

    // "Saved" shows for a moment only.
    const { start: clearSavedSoon } = useTimeoutFn(() => {
        if (annotator.status === 'saved') annotator.status = null;
    }, 3000, { immediate: false });

    async function save() {
        annotator.status = 'saving';
        annotator.error = null;
        const now = JSON.stringify(annotations.value);
        try {
            await $fetch(`/api/dev/diminutions/${choraleId}`, { method: 'PUT', body: { diminutions: annotations.value } });
            saved.value = now;
            annotator.status = 'saved';
            clearSavedSoon();
        } catch (error) {
            annotator.status = 'failed';
            annotator.error = error.data?.message ?? error.message;
        }
    }

    // What the file holds, as far as the annotator knows: loaded or saved last.
    const saved = ref(null);

    const saveSoon = useDebounceFn(save, 800);
    // Also once a save is through, for what changed while it ran.
    watch(() => [JSON.stringify(annotations.value), saved.value], ([now, lastSaved]) => {
        if (annotator.saves && lastSaved !== null && now !== lastSaved) saveSoon();
    });

    return annotator;
}
