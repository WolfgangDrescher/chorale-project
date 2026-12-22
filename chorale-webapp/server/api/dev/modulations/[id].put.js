// Saves { modulations: [["cf", "e:phr"], ["0/4", "G"], ...] } of a chorale and generates it anew; answers with the
// warnings, the modulations and the key of the cantus firmus of the new score.
export default defineEventHandler(async (event) => {
    if (!import.meta.dev) throw createError({ statusCode: 404, statusMessage: 'Page Not Found' });

    const { id } = getRouterParams(event);
    if (!/^chor\d{3}$/.test(id)) throw createError({ statusCode: 404, statusMessage: 'Page Not Found' });

    const { modulations } = await readBody(event) ?? {};
    const isPosition = (position) => position === CANTUS_FIRMUS_POSITION || MODULATION_POSITION_PATTERN.test(position);
    const isEntry = (entry) => Array.isArray(entry) && entry.length === 2 && isPosition(entry[0]) && MODULATION_KEY_PATTERN.test(entry[1]);
    if (!Array.isArray(modulations) || !modulations.every(isEntry)) {
        throw createError({ statusCode: 422, statusMessage: 'Unprocessable Content', message: '"modulations" must be a list of ["measure/beat" or "cf", "key"] pairs' });
    }

    await writeChoraleModulations(id, modulations);
    try {
        const warnings = await regenerateChorale(id);
        const { modulations: generated, cantusFirmus } = await readPositions(id);
        return { warnings, modulations: generated, cantusFirmus };
    } catch (error) {
        throw createError({ statusCode: 500, statusMessage: 'Internal Server Error', message: error.message });
    }
});
