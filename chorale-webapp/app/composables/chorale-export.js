// What a worksheet for four or for two voices holds, by its content.
const VOICES_DESCRIPTIONS = {
    'cantus-firmus': { four: 'exportFourVoicesCantusFirmus', two: 'exportTwoVoicesCantusFirmus' },
    'outer-voices': { four: 'exportFourVoicesOuterVoices', two: 'exportTwoVoicesOuterVoices' },
};

// The downloads of a chorale, or of a worksheet with only the cantus firmus or the outer voices written out: as a PDF to print or as MEI for notation programs.
export function useChoraleExport(chorale) {
    const { t } = useI18n();

    const content = ref('cantus-firmus');
    const layout = ref('piano');
    const fourVoices = ref(true);
    const landscape = ref(false);
    const lyrics = ref(false);

    const contentItems = computed(() => [
        { label: t('allVoices'), value: 'complete' },
        { label: t('outerVoices'), value: 'outer-voices' },
        { label: t('cantusFirmus'), value: 'cantus-firmus' },
    ]);
    const layoutItems = computed(() => [
        { label: t('pianoSetting'), value: 'piano' },
        { label: t('scoreLayout'), value: 'score' },
    ]);
    const voicesChoosable = computed(() => hasVoicesChoice({ layout: layout.value, content: content.value }));
    const voicesDescription = computed(() => t(VOICES_DESCRIPTIONS[content.value]?.[fourVoices.value ? 'four' : 'two'] ?? ''));

    // The URL and the file name of a download. The page orientation is a matter of the PDF only.
    function exportLink({ format, content, layout, voices, orientation, lyrics = false }) {
        const query = new URLSearchParams({ format, content, layout, voices });
        if (format === 'pdf') query.set('orientation', orientation);
        if (lyrics) query.set('lyrics', 'true');
        return {
            to: `/api/chorales/${chorale.value.choraleId}/export?${query}`,
            download: choraleExportFileName({ id: chorale.value.choraleId, format, content, layout, voices, orientation }),
        };
    }

    // Every combination there is, for trying them all out.
    function allExportLinks() {
        const links = [];
        for (const content of ['cantus-firmus', 'outer-voices', 'complete']) {
            for (const layout of ['score', 'piano']) {
                for (const voices of hasVoicesChoice({ layout, content }) ? ['4', '2'] : ['4']) {
                    for (const orientation of ['portrait', 'landscape']) links.push(exportLink({ format: 'pdf', content, layout, voices, orientation }));
                    links.push(exportLink({ format: 'mei', content, layout, voices }));
                }
            }
        }
        return links;
    }

    // All of them in one ZIP file, which a browser takes without asking, as opposed to a dozen
    // downloads that start at once. What does not come out right is in it as a text file.
    async function downloadAll() {
        const { zipSync, strToU8 } = await import('fflate');
        const files = {};
        for (const { to, download } of allExportLinks()) {
            try {
                const response = await fetch(to);
                if (response.ok) {
                    files[download] = new Uint8Array(await response.arrayBuffer());
                } else {
                    files[`${download}.error.txt`] = strToU8(`${response.status} ${response.statusText}\n${await response.text()}`);
                }
            } catch (error) {
                files[`${download}.error.txt`] = strToU8(String(error));
            }
        }
        const url = URL.createObjectURL(new Blob([zipSync(files)], { type: 'application/zip' }));
        const link = document.createElement('a');
        link.href = url;
        link.download = `${chorale.value.choraleId}-all.zip`;
        link.click();
        URL.revokeObjectURL(url);
    }

    const downloadLinks = computed(() => Object.fromEntries(['pdf', 'mei'].map((format) => [format, exportLink({
        format,
        content: content.value,
        layout: layout.value,
        voices: fourVoices.value ? '4' : '2',
        orientation: landscape.value ? 'landscape' : 'portrait',
        lyrics: lyrics.value,
    })])));

    return {
        content,
        layout,
        fourVoices,
        landscape,
        lyrics,
        contentItems,
        layoutItems,
        voicesChoosable,
        voicesDescription,
        downloadLinks,
        downloadAll,
    };
}
