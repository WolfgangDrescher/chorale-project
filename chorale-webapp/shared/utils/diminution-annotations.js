const formatAnnotation = (annotation) => (Array.isArray(annotation)
    ? `[${annotation.map((value) => JSON.stringify(value)).join(', ')}]`
    : `{${Object.entries(annotation).map(([key, value]) => `${JSON.stringify(key)}: ${JSON.stringify(value)}`).join(', ')}}`);

function formatDiminution(id, annotations) {
    if (!annotations.length) return `        "${id}": []`;
    return `        "${id}": [\n${annotations.map((annotation) => `            ${formatAnnotation(annotation)}`).join(',\n')}\n        ]`;
}

// An annotation as an entry of bach-diminution-test-cases.json: a passage where the diminution is expected, or not.
export function diminutionTestCase(choraleId, diminutionId, annotation, expected) {
    const [position, voiceName] = Array.isArray(annotation) ? annotation : [];
    const { voice = voiceName, uncertain, ...positionsByRole } = Array.isArray(annotation) ? { position } : annotation;
    return { chorale: choraleId, diminution: diminutionId, expected, voice, ...positionsByRole };
}

// bach-diminution-test-cases.json as it is written by hand: an entry on each line.
const TEST_CASE_META = ['chorale', 'diminution', 'expected', 'voice', 'comment'];

// The measure and the beat of the first position of a test case, e.g. [14, 3.5] of "14/3+1/2".
function testCaseStart(testCase) {
    const [, position] = Object.entries(testCase).find(([key]) => !TEST_CASE_META.includes(key));
    const [measure, beat, numerator = 0, denominator = 1] = position.split(/[/+]/).map(Number);
    return [measure, beat + numerator / denominator];
}

function compareDiminutionTestCases(a, b) {
    const [measureA, beatA] = testCaseStart(a);
    const [measureB, beatB] = testCaseStart(b);
    return a.chorale.localeCompare(b.chorale) || measureA - measureB || beatA - beatB;
}

// Sorted by chorale and by where in it the passage starts.
export function formatDiminutionTestCases(testCases) {
    if (!testCases.length) return '[]\n';
    return `[\n${testCases.toSorted(compareDiminutionTestCases).map((testCase) => `    ${formatAnnotation(testCase)}`).join(',\n')}\n]\n`;
}

// bach-diminutions.json as it is written by hand: the chorales sorted, an annotation on each line.
export function formatDiminutionAnnotations(annotationsByChorale) {
    const chorales = Object.keys(annotationsByChorale).sort().map((choraleId) => {
        const diminutions = Object.entries(annotationsByChorale[choraleId]).map(([id, annotations]) => formatDiminution(id, annotations));
        return `    "${choraleId}": {\n${diminutions.join(',\n')}\n    }`;
    });
    return `{\n${chorales.join(',\n')}\n}\n`;
}
