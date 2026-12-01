import { queryCollection } from '@nuxt/content/server';

// Downloads a chorale: /api/chorales/:id/export?format=pdf|mei&layout=score|piano&content=cantus-firmus|outer-voices|complete
// and &voices=4|2, for the PDF &orientation=portrait|landscape, &lyrics=true for the lyrics
// and &filters= for the active filters of the page, see parseExportFilters.
// See chorale-mei.js for what the options mean.
const FORMATS = ['pdf', 'mei'];
const ORIENTATIONS = ['portrait', 'landscape'];

const CONTENT_TYPES = {
    pdf: 'application/pdf',
    mei: 'application/xml',
};

function invalidQuery(name, allowed) {
    return createError({
        statusCode: 422,
        statusMessage: 'Unprocessable Content',
        message: `"${name}" must be one of: ${allowed.join(', ')}`,
    });
}

// The chorale of the content (see content.config.ts), where the title of a PDF comes from.
async function findChorale(event, id) {
    const chorale = await queryCollection(event, 'bachChorales').where('stem', '=', `bach-chorales/${id}`).first();
    if (!chorale) throw createError({ statusCode: 404, statusMessage: 'Page Not Found' });
    return chorale;
}

export default defineEventHandler(async (event) => {
    const { id } = getRouterParams(event);
    const {
        format = 'pdf',
        layout = 'piano',
        content = 'cantus-firmus',
        voices = '4',
        orientation = 'portrait',
        lyrics = 'false',
        filters: filtersParameter = '',
    } = getQuery(event);

    if (!FORMATS.includes(format)) throw invalidQuery('format', FORMATS);
    if (!CHORALE_EXPORT_LAYOUTS.includes(layout)) throw invalidQuery('layout', CHORALE_EXPORT_LAYOUTS);
    if (!CHORALE_EXPORT_CONTENTS.includes(content)) throw invalidQuery('content', CHORALE_EXPORT_CONTENTS);
    if (!CHORALE_EXPORT_VOICES.includes(voices)) throw invalidQuery('voices', CHORALE_EXPORT_VOICES);
    if (!ORIENTATIONS.includes(orientation)) throw invalidQuery('orientation', ORIENTATIONS);
    if (!['true', 'false'].includes(lyrics)) throw invalidQuery('lyrics', ['true', 'false']);
    const pageFilters = parseExportFilters(filtersParameter);
    if (!pageFilters) throw invalidQuery('filters', Object.keys(CHORALE_EXPORT_FILTERS));

    let kern;
    try {
        kern = await loadChoraleKern(id);
    } catch {
        throw createError({ statusCode: 404, statusMessage: 'Page Not Found' });
    }

    // The whole chorale goes out as it is. Of the cantus firmus or the outer voices alone, the
    // other voices are hidden in a PDF (see choraleFilters), and rests in a file for a notation program.
    const filters = choraleFilters({ format, layout, content, voices, lyrics: lyrics === 'true', pageFilters });
    const prepared = format === 'mei' && content !== 'complete' ? restOtherVoices(kern, { outerVoices: content === 'outer-voices' }) : kern;
    const chorale = format === 'pdf' ? await findChorale(event, id) : null;

    setResponseHeader(event, 'Content-Type', CONTENT_TYPES[format]);
    setResponseHeader(event, 'Content-Disposition', `attachment; filename="${choraleExportFileName({ id, format, content, layout, voices, orientation })}"`);

    if (format === 'mei') {
        const toolkit = await createChoraleToolkit(prepared, { filters });
        const mei = exportChoraleMei(toolkit);
        toolkit.destroy();
        return mei;
    }

    return renderChoralePdf(prepared, {
        filters,
        orientation,
        chorale,
        t: await useTranslation(event),
        siteUrl: getRequestURL(event).origin,
    });
});
