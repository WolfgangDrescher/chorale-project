// Two queries searched side by side, and what the draft finds differently from the base in each
// chorale: the units both find (unchanged), those only the base finds (lost) and those only the
// draft finds (added). The unit compared is a match, or the figure of the positions a match
// names ("as": "$note"), with its `lines`.
//
// With expected notes (see useExpectedDiminutions) only their chorales are compared, note by
// note: each note says whether it is expected and whether uncertain, and the expected notes
// neither query finds are `missing`. A figure is compared by its note at `judgedPosition`, its `line`.
export function useQueryComparison(baseQuery, draftQuery, expectedChorales, judgedPosition) {
    const pending = ref(false);
    const preferredUnit = ref('note');

    function createSearch(query) {
        const results = ref(null);
        const durationMs = ref(null);
        const error = ref(null);
        async function search() {
            error.value = null;
            try {
                const response = await $fetch('/api/chorale-search', {
                    method: 'POST',
                    body: toValue(query),
                    headers: { 'content-type': 'application/json' },
                });
                results.value = response.results;
                durationMs.value = response.durationMs;
            } catch (e) {
                results.value = null;
                error.value = e;
            }
        }
        return { results, durationMs, error, search };
    }

    const base = createSearch(baseQuery);
    const draft = createSearch(draftQuery);

    async function compare() {
        pending.value = true;
        await Promise.all([base.search(), draft.search()]);
        pending.value = false;
    }

    const compared = computed(() => !!base.results.value && !!draft.results.value);

    const hasNamedPositions = (results) => Object.values(results ?? {}).flat().some(({ positionLines }) => positionLines);
    const notesAvailable = computed(() => hasNamedPositions(base.results.value) && hasNamedPositions(draft.results.value));
    const hasExpectation = computed(() => toValue(expectedChorales).size > 0);
    // The expected notes are annotated note by note.
    const unit = computed(() => {
        if (hasExpectation.value) return 'note';
        return notesAvailable.value ? preferredUnit.value : 'match';
    });

    const noteKey = ({ voice, line }) => `${voice}:${line}`;
    const judgedPositionOfExpectation = computed(() => (hasExpectation.value ? toValue(judgedPosition) : undefined));

    // The units of a match, each under a key that tells it from the others. None where the match
    // does not name what is compared.
    function unitsOf({ voice, startLine, endLine, positionLines = {} }) {
        if (unit.value === 'match') return [[`${voice}:${startLine}-${endLine}`, { voice, startLine, endLine }]];
        const lines = Object.values(positionLines).sort((x, y) => x - y);
        if (judgedPositionOfExpectation.value) {
            const line = positionLines[judgedPositionOfExpectation.value];
            return line === undefined ? [] : [[noteKey({ voice, line }), { voice, line, lines }]];
        }
        if (hasExpectation.value) return lines.map((line) => [noteKey({ voice, line }), { voice, line, lines: [line] }]);
        return lines.length ? [[`${voice}:${lines.join(',')}`, { voice, lines }]] : [];
    }

    const collectUnits = (choraleResults) => new Map((choraleResults ?? []).flatMap(unitsOf));

    // The units the base and the draft find in each chorale compared, and those expected there.
    function foundUnits() {
        if (hasExpectation.value) {
            return [...toValue(expectedChorales)].map(([choraleId, notes]) => ({
                choraleId,
                baseUnits: collectUnits(base.results.value[choraleId]),
                draftUnits: collectUnits(draft.results.value[choraleId]),
                expectedUnits: new Map(notes.map((note) => [noteKey(note), note])),
            }));
        }
        const choraleIds = [...new Set([...Object.keys(base.results.value), ...Object.keys(draft.results.value)])];
        return choraleIds.map((choraleId) => ({
            choraleId,
            baseUnits: collectUnits(base.results.value[choraleId]),
            draftUnits: collectUnits(draft.results.value[choraleId]),
        }));
    }

    const chorales = computed(() => {
        if (!compared.value) return [];
        return foundUnits()
            .sort((x, y) => x.choraleId.localeCompare(y.choraleId, undefined, { numeric: true }))
            .map(({ choraleId, baseUnits, draftUnits, expectedUnits }) => {
                const select = (units, keep) => [...units]
                    .filter(([key]) => keep(key))
                    .map(([key, found]) => (expectedUnits ? { ...found, expected: expectedUnits.has(key), uncertain: !!expectedUnits.get(key)?.uncertain } : found));
                return {
                    choraleId,
                    unchanged: select(baseUnits, (key) => draftUnits.has(key)),
                    lost: select(baseUnits, (key) => !draftUnits.has(key)),
                    added: select(draftUnits, (key) => !baseUnits.has(key)),
                    missing: select(expectedUnits ?? [], (key) => !baseUnits.has(key) && !draftUnits.has(key)),
                };
            });
    });

    // The matches in the chorales compared that are not, for they name no position to compare them by.
    function uncomparedCount(results) {
        if (!compared.value) return 0;
        return chorales.value.reduce((sum, { choraleId }) => sum + (results[choraleId] ?? []).filter((match) => !unitsOf(match).length).length, 0);
    }
    const uncompared = computed(() => ({ base: uncomparedCount(base.results.value), draft: uncomparedCount(draft.results.value) }));

    const total = (change) => chorales.value.reduce((sum, chorale) => sum + chorale[change].length, 0);
    const totals = computed(() => ({ unchanged: total('unchanged'), lost: total('lost'), added: total('added') }));

    // How a query does against the expected notes, by the changes that hold what it finds and
    // what it does not: true positives, false positives and false negatives. An uncertain note is none of them.
    function accuracy(found, notFound) {
        const count = (changes, expected) => chorales.value.reduce(
            (sum, chorale) => sum + changes.flatMap((change) => chorale[change]).filter((note) => !note.uncertain && note.expected === expected).length,
            0,
        );
        return { truePositives: count(found, true), falsePositives: count(found, false), falseNegatives: count(notFound, true) };
    }
    const accuracies = computed(() => (hasExpectation.value ? {
        base: accuracy(['unchanged', 'lost'], ['added', 'missing']),
        draft: accuracy(['unchanged', 'added'], ['lost', 'missing']),
    } : null));

    return { base, draft, pending, compare, compared, preferredUnit, notesAvailable, unit, hasExpectation, chorales, totals, accuracies, uncompared };
}
