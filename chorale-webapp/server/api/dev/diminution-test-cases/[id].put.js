import { readFile, writeFile } from 'node:fs/promises';

// Single passages of chorales the tests of chorale-search check the queries of the diminutions with.
const TEST_CASES_FILE = '../annotations/bach-diminution-test-cases.json';

const POSITION = /^\d+\/\d+(\+\d+\/\d+)?$/;
const VOICES = ['bass', 'tenor', 'alto', 'soprano'];

function isChoraleTestCase(choraleId, testCase) {
    if (!testCase || typeof testCase !== 'object' || Array.isArray(testCase)) return false;
    const { chorale, diminution, expected, voice, comment, ...positions } = testCase;
    return chorale === choraleId && typeof diminution === 'string' && typeof expected === 'boolean' && VOICES.includes(voice)
        && ['undefined', 'string'].includes(typeof comment)
        && Object.values(positions).length > 0 && Object.values(positions).every((position) => POSITION.test(position));
}

// Saves { testCases: [...] }, all the test cases of a chorale, in place of those the file has for it.
export default defineEventHandler(async (event) => {
    if (!import.meta.dev) throw createError({ statusCode: 404, statusMessage: 'Page Not Found' });

    const { id } = getRouterParams(event);
    if (!/^chor\d{3}$/.test(id)) throw createError({ statusCode: 404, statusMessage: 'Page Not Found' });

    const { testCases } = await readBody(event) ?? {};
    if (!Array.isArray(testCases) || !testCases.every((testCase) => isChoraleTestCase(id, testCase))) {
        throw createError({ statusCode: 422, statusMessage: 'Unprocessable Content', message: '"testCases" must hold the test cases of the chorale' });
    }

    const ofOtherChorales = JSON.parse(await readFile(TEST_CASES_FILE, 'utf8')).filter(({ chorale }) => chorale !== id);
    await writeFile(TEST_CASES_FILE, formatDiminutionTestCases([...ofOtherChorales, ...testCases]));
    return { saved: true };
});
