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

// The filters of the page that a download takes over. Some run before the voices that are not
// written out are emptied, so that the figures and the degrees of the bass are Bach's; the others
// run after and see only the voices written out. A MEI takes only what changes notes or clefs.
export const CHORALE_EXPORT_FILTERS = {
    oldClefs: { beforeEmptyingVoices: true, inMei: true, scoreOnly: true },
    transposeKey: { beforeEmptyingVoices: true, inMei: true },
    extendedFiguredbass: { beforeEmptyingVoices: true, spineAfterBass: true },
    bassScaleDegree: { beforeEmptyingVoices: true, spineAfterBass: true },
    showMeter: {},
    intervallsatz: {},
    scaleDegree: {},
    dissonant: { allVoicesOnly: true },
};

// Why a filter of the page stays out of a download, or null where it goes in.
export function exportFilterRestriction(option, { format, layout, content }) {
    const filter = CHORALE_EXPORT_FILTERS[option];
    if (filter.scoreOnly && layout !== 'score') return 'scoreOnly';
    if (filter.allVoicesOnly && content !== 'complete') return 'allVoicesOnly';
    if (format === 'mei' && !filter.inMei) return 'pdfOnly';
    return null;
}

const TRANSPOSE_KEY = /^[a-g][#-]?$/;

// The filters of the page as a query parameter: "oldClefs,transposeKey:e-".
export function exportFiltersParameter(options) {
    return Object.entries(options).map(([option, value]) => (value === true ? option : `${option}:${value}`)).join(',');
}

// The options of the query parameter, or null where it names a filter that is not taken over.
export function parseExportFilters(parameter) {
    const options = {};
    for (const entry of parameter.split(',').filter(Boolean)) {
        const [option, value = true] = entry.split(':');
        if (!(option in CHORALE_EXPORT_FILTERS)) return null;
        if (option === 'transposeKey' && !TRANSPOSE_KEY.test(value)) return null;
        options[option] = value;
    }
    return options;
}
