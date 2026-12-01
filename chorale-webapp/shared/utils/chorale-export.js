// Only a piano system with voices left empty is laid out for four or two voices, see choraleFilters.
export function hasVoicesChoice({ layout, content }) {
    return layout === 'piano' && content !== 'complete';
}

// The name of a downloaded chorale, the same in the link and in the response.
export function choraleExportFileName({ id, format, content, layout, voices, orientation }) {
    const twoVoices = hasVoicesChoice({ layout, content }) && voices === '2';
    const parts = [id, content, layout, twoVoices && 'two-voices', format === 'pdf' && orientation];
    return `${parts.filter(Boolean).join('-')}.${format}`;
}
