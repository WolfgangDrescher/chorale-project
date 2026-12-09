// Writes to diminution-progress.json how much of the diminutions annotated by hand the queries
// of chorale-search/queries/diminutions.json find and how many of the test cases of single
// passages they meet, counted as test_diminutions.cpp and test_diminution_test_cases.cpp do.
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import { dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = `${dirname(fileURLToPath(import.meta.url))}/../..`;
const readJson = (path) => JSON.parse(fs.readFileSync(`${root}/${path}`, 'utf8'));

const VOICES = ['bass', 'tenor', 'alto', 'soprano'];
const queriesByDiminution = readJson('chorale-search/queries/diminutions.json');
const annotationsByChorale = readJson('annotations/bach-diminutions.json');
const testCases = readJson('annotations/bach-diminution-test-cases.json');
const queries = Object.entries(queriesByDiminution).flatMap(([id, diminutionQueries]) => diminutionQueries.map((query) => ({ ...query, id })));

const occurrenceKey = (voice, lines) => `${voice}:${lines.toSorted((a, b) => a - b).join(',')}`;

// By chorale, what the queries find in it and the first line of each of its positions.
const searchedChorales = new Map();

function searchedChorale(choraleId) {
    if (!searchedChorales.has(choraleId)) {
        const { positions } = readJson(`positions/bach-370-chorales/${choraleId}.json`);
        const positionToLine = Object.fromEntries(Object.entries(positions).reverse().map(([line, position]) => [position, Number(line)]));
        searchedChorales.set(choraleId, { results: searchChorale(choraleId), positionToLine });
    }
    return searchedChorales.get(choraleId);
}

// The occurrences a diminution is found as, or with `asOccurrences` false each of their notes.
function diminutionHits(results, diminution, asOccurrences) {
    return new Set(results.filter(({ queryId }) => queryId === diminution).flatMap(({ voice, positionLines }) => {
        const lines = [...new Set(Object.values(positionLines))];
        return asOccurrences ? [occurrenceKey(voice, lines)] : lines.map((line) => occurrenceKey(voice, [line]));
    }));
}

function searchChorale(choraleId) {
    const score = `${root}/kern/bach-370-chorales/${choraleId}.krn`;
    const output = execFileSync(`${root}/chorale-search/build/chorale-search`, [score, '--format', 'json', '--compact-output', '--query', JSON.stringify(queries)], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] });
    return JSON.parse(output);
}

const progress = Object.fromEntries(Object.keys(queriesByDiminution).map((id) => [id, { annotated: 0, uncertain: 0, uncertainFound: 0, found: 0, surplus: 0, testCases: 0, testCasesMet: 0 }]));

for (const [choraleId, annotationsByDiminution] of Object.entries(annotationsByChorale)) {
    const { results, positionToLine } = searchedChorale(choraleId);

    for (const [diminution, annotations] of Object.entries(annotationsByDiminution)) {
        // A diminution is compared as whole occurrences where it is annotated as such, else note by note.
        const asOccurrences = annotations.some((annotation) => !Array.isArray(annotation));
        const annotated = new Set();
        const uncertain = new Set();
        for (const annotation of annotations) {
            if (Array.isArray(annotation)) {
                const [position, voice, mark] = annotation;
                (mark === '?' ? uncertain : annotated).add(occurrenceKey(VOICES.indexOf(voice) + 1, [positionToLine[position]]));
            } else {
                const { voice, uncertain: isUncertain, ...positionsByRole } = annotation;
                (isUncertain ? uncertain : annotated).add(occurrenceKey(VOICES.indexOf(voice) + 1, Object.values(positionsByRole).map((position) => positionToLine[position])));
            }
        }
        const hits = diminutionHits(results, diminution, asOccurrences);

        progress[diminution].annotated += annotated.size;
        progress[diminution].uncertain += uncertain.size;
        progress[diminution].uncertainFound += uncertain.intersection(hits).size;
        progress[diminution].found += annotated.intersection(hits).size;
        progress[diminution].surplus += hits.difference(annotated).difference(uncertain).size;
    }
}

for (const { chorale, diminution, expected, voice, comment, ...positionsByRole } of testCases) {
    const { results, positionToLine } = searchedChorale(chorale);
    const lines = Object.values(positionsByRole).map((position) => positionToLine[position]);
    const isFound = diminutionHits(results, diminution, !('position' in positionsByRole)).has(occurrenceKey(VOICES.indexOf(voice) + 1, lines));
    progress[diminution].testCases += 1;
    progress[diminution].testCasesMet += isFound === expected;
}

const content = { chorales: Object.keys(annotationsByChorale).sort(), diminutions: progress };
fs.writeFileSync(`${root}/chorale-webapp/diminution-progress.json`, `${JSON.stringify(content, null, 4)}\n`);
console.log(`✅ Measure the queries of ${Object.keys(progress).length} diminutions in ${content.chorales.length} annotated chorales and with ${testCases.length} test cases`);
