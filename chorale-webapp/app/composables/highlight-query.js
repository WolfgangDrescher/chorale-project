// What a query of the page finds in one chorale, null until searched.
export function useHighlightQueryResults(choraleId, queryId) {
    const lesson = inject('lesson', null);
    const results = ref(queryId ? null : []);

    async function search() {
        if (results.value) return;
        const text = lesson?.queries?.find((query) => query.id === queryId)?.query;
        try {
            const onlyHere = (query) => ({ ...query, choraleFilter: { ids: choraleId } });
            const query = JSON.parse(text);
            const body = Array.isArray(query) ? query.map(onlyHere) : onlyHere(query);
            const response = await $fetch('/api/chorale-search', { method: 'POST', body });
            results.value = Object.values(response.results).flat();
        } catch {
            results.value = [];
        }
    }

    return { results, search };
}
