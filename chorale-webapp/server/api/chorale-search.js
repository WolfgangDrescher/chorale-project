const EXIT_CODE_ERRORS = {
    3: (message) => new ValidationError('The search query contains one or more validation errors', message),
    2: (message) => new InvalidArgumentError('The chorale-search tool received invalid command-line arguments', message),
};

// Answers with the JSON result, or as a stream ending in the result for a caller that accepts
// one (see respondWithStream). The search is too short for progress events.
export default defineEventHandler(async (event) => {
    setResponseHeader(event, 'Content-Type', 'application/json');

    try {
        const body = await parseRequestBody(event);
        const search = () => searchLoadedCorpus({
            query: body,
            exitCodeErrors: EXIT_CODE_ERRORS,
            overflowHint: 'Narrow the query, or cap it with "limit"',
        });

        if (acceptsStream(event)) return respondWithStream(event, search);
        return await search();
    } catch (e) {
        return toErrorResponse(event, e);
    }
});
