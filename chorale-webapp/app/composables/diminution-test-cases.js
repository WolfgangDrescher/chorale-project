import { useDebounceFn } from '@vueuse/core';
import { REPOSITORY_URL } from './modulation-annotator';
import testCases from '~~/../annotations/bach-diminution-test-cases.json';

// Saving a test case writes the file, which would reload the page.
if (import.meta.hot) {
    import.meta.hot.accept('~~/../annotations/bach-diminution-test-cases.json', () => {});
}

const META = ['chorale', 'diminution', 'expected', 'voice', 'comment'];
const testCasePositions = (testCase) => Object.entries(testCase).filter(([key]) => !META.includes(key)).map(([, position]) => position);
// A test case is told by its diminution, its voice and its positions, however they are named.
const testCaseKey = (testCase) => [testCase.diminution, testCase.voice, ...testCasePositions(testCase).sort()].join(' ');

// The test cases of the queries of the diminutions in a chorale, see bach-diminution-test-cases.json: whether
// an annotation is one and what it expects, set, commented and removed. With saves, as in the development
// server, they go to the file.
export function useDiminutionTestCases(choraleId, { saves = import.meta.dev } = {}) {
    const cases = ref(testCases.filter(({ chorale }) => chorale === choraleId));
    // null, 'saving', 'saved' or 'failed'.
    const status = ref(null);
    const error = ref(null);

    const json = computed(() => formatDiminutionTestCases(cases.value));
    const issueUrl = computed(() => `${REPOSITORY_URL}/issues/new?${new URLSearchParams({ title: `Diminution test cases of ${choraleId}`, body: `\`\`\`json\n${json.value}\`\`\`` })}`);

    const save = useDebounceFn(async () => {
        if (!saves) return;
        status.value = 'saving';
        error.value = null;
        try {
            await $fetch(`/api/dev/diminution-test-cases/${choraleId}`, { method: 'PUT', body: { testCases: cases.value } });
            status.value = 'saved';
        } catch (failure) {
            status.value = 'failed';
            error.value = failure.data?.message ?? failure.message;
        }
    }, 400);

    function replace(key, replacement) {
        cases.value = cases.value.flatMap((testCase) => (testCaseKey(testCase) === key ? replacement(testCase) : [testCase]));
        save();
    }

    const find = (diminutionId, annotation) => {
        const key = testCaseKey(diminutionTestCase(choraleId, diminutionId, annotation, true));
        return cases.value.find((testCase) => testCaseKey(testCase) === key);
    };

    // Sets whether the diminution is expected at the passage, or takes the test case away where it says so already.
    function expect(diminutionId, annotation, expected) {
        const testCase = diminutionTestCase(choraleId, diminutionId, annotation, expected);
        const existing = find(diminutionId, annotation);
        if (!existing) {
            cases.value = [...cases.value, testCase];
            save();
            return;
        }
        replace(testCaseKey(testCase), (old) => (old.expected === expected ? [] : [{ ...old, expected }]));
    }

    function comment(testCase, text) {
        const { comment: old, ...rest } = testCase;
        replace(testCaseKey(testCase), () => [text ? { ...rest, comment: text } : rest]);
    }

    function remove(testCase) {
        replace(testCaseKey(testCase), () => []);
    }

    function download() {
        const url = URL.createObjectURL(new Blob([json.value], { type: 'application/json' }));
        const link = document.createElement('a');
        link.href = url;
        link.download = `${choraleId}-test-cases.json`;
        link.click();
        URL.revokeObjectURL(url);
    }

    return reactive({ cases, status, error, saves, issueUrl, find, expect, comment, remove, download, positions: testCasePositions });
}
