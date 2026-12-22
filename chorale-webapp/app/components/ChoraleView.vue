<script setup>
// The score of a Bach chorale with its palette, player, downloads and modulations, on its page and in a drawer.
const props = defineProps({
    // An item of the bachChorales collection.
    chorale: { type: Object, required: true },
    // The sections to highlight, see the matches of the chorale page.
    matches: { type: Array, default: () => [] },
    // The single notes the matches link in other voices, as the ids HighlightedScore circles.
    matchNotes: { type: Array, default: () => [] },
    // The pages of the neighbouring chorales for the arrow keys, or null.
    prevRoute: { type: [String, Object], default: null },
    nextRoute: { type: [String, Object], default: null },
});

const annotating = defineModel('annotating', { type: Boolean, default: false });

const { t } = useI18n();
const chorale = toRef(props, 'chorale');
const scoreOptions = useScoreOptions();
const keyNotation = useKeyNotation();
const { localScoreUrlGenerator, githubScoreUrlGenerator, vhvScoreUrlGenerator } = useScoreUrlGenerator();

const player = useScorePlayer();
useScorePlayerKeyboardShortcuts(() => player);

const modulations = computed(() => chorale.value.modulations ?? []);

const modulationLines = computed(() => [{
    color: 'rgb(34 197 94 / 0.4)',
    items: modulations.value.map(({ line, key, mode }) => ({
        lineNumber: line,
        label: { value: key === '?' ? key : keyNameInNotation(key, mode, keyNotation.value, t), position: 'bottom' },
    })),
}]);

// The modulations are annotated here, see useModulationAnnotator; the development server writes them to the file.
const annotator = useModulationAnnotator(chorale.value.choraleId, player, annotating, import.meta.dev);

useChoraleKeyboardShortcuts({ prevRoute: () => props.prevRoute, nextRoute: () => props.nextRoute, keysTaken: annotating });

// The diminutions as the queries find them or as annotated by hand, and annotated with clicks on the notes.
// What is shown and done carries over to the next chorale.
const diminutionSource = useState('diminution-source', () => 'found');
const annotatingDiminutions = useState('annotating-diminutions', () => false);
const diminutionTestCasesOpen = useState('diminution-test-cases-open', () => false);
const highlightedPassage = ref(null);
const {
    notes: diminutionNotes,
    sections: diminutionSections,
    legend: diminutionLegend,
    shownAnnotations: shownDiminutionAnnotations,
    annotator: diminutionAnnotator,
    annotateFound: annotateFoundDiminutions,
} = useDiminutionAnalysis(chorale.value.choraleId, () => (scoreOptions.showDiminutions ? scoreOptions.diminutions : []), { source: diminutionSource, annotating: annotatingDiminutions, testCasesOpen: diminutionTestCasesOpen, highlightedPassage });
// Only the development server can write the test cases of the queries.
const diminutionTestCases = useDiminutionTestCases(chorale.value.choraleId);
const hasAnnotatedDiminutions = computed(() => chorale.value.choraleId in DIMINUTION_ANNOTATIONS);

// Without a chosen, shown diminution a click only goes to its note.
const clicksAnnotate = computed(() => annotatingDiminutions.value && scoreOptions.showDiminutions && scoreOptions.diminutions.includes(diminutionAnnotator.current));

// A click to annotate goes to its note without showing it there, which would follow every click, until the music plays.
const playedWhileAnnotating = ref(false);
watch(annotatingDiminutions, () => {
    playedWhileAnnotating.value = false;
});
watch(() => player.isPlaying, (playing) => {
    if (playing) playedWhileAnnotating.value = true;
});

function annotateDiminution({ line, voice, held, altKey }) {
    if (!clicksAnnotate.value) return;
    highlightedPassage.value = null;
    diminutionAnnotator.click({ line: line - lineShiftOf(scoreOptions.humdrumFilters), voice, held, uncertain: altKey });
}

const verovioOptions = computed(() => ({ ...scoreOptions.verovioOptions, ...CHORALE_PAGE_VEROVIO_OPTIONS }));
</script>

<template>
    <div class="flex flex-col gap-8">
        <div class="flex flex-wrap items-center gap-x-6 gap-y-3">
            <ScoreOptionsPalette :chorale="chorale" />
            <ScorePlayerControls :player="player" :file-name="chorale.choraleId" />
            <div class="shrink-0 flex gap-2 ml-auto">
                <ChoraleScoreLinks :github-url="githubScoreUrlGenerator(chorale.choraleId)" :vhv-url="vhvScoreUrlGenerator(chorale.choraleId)">
                    <UTooltip v-if="chorale.urlScan" :text="$t('scan')">
                        <UButton :to="chorale.urlScan" target="_blank" icon="lucide:book-image" color="neutral" variant="outline" :aria-label="$t('scan')" />
                    </UTooltip>
                </ChoraleScoreLinks>
                <ChoraleDownload :chorale="chorale" />
            </div>
        </div>

        <DiminutionLegend
            v-if="scoreOptions.showDiminutions || annotatingDiminutions"
            v-model:source="diminutionSource"
            v-model:annotating="annotatingDiminutions"
            v-model:test-cases-open="diminutionTestCasesOpen"
            :legend="diminutionLegend"
            :annotator="diminutionAnnotator"
            :annotated="hasAnnotatedDiminutions"
            @toggle="scoreOptions.toggleDiminution"
            @annotate-found="annotateFoundDiminutions"
        />
        <DiminutionTestCases v-model:open="diminutionTestCasesOpen" v-model:highlighted-passage="highlightedPassage" :shown-annotations="shownDiminutionAnnotations" :test-cases="diminutionTestCases" />

        <PlayableHighlightedScore
            :player="player"
            :score-url="localScoreUrlGenerator(chorale.choraleId)"
            :horizontal="scoreOptions.showHorizontalViewMode"
            :verovio-options="verovioOptions"
            :base-filters="scoreOptions.baseFilters"
            :filters="scoreOptions.humdrumFilters"
            :sections="[{ items: matches }, ...diminutionSections]"
            :notes="[{ items: matchNotes }, ...diminutionNotes]"
            :lines="annotator.active ? annotator.markers : (scoreOptions.showModulations ? modulationLines : undefined)"
            :scroll-to-first-section="matches.length > 0"
            :shows-position="!clicksAnnotate || playedWhileAnnotating"
            :clickable-held-notes="annotatingDiminutions"
            @note-click="annotateDiminution"
        />

        <ModulationAnnotator v-if="annotator.active" :annotator="annotator" />

        <ModulationTimeline
            v-model:annotating="annotating"
            :player="player"
            :modulations="annotator.modulations ?? modulations"
            :cantus-firmus="annotator.cantusFirmus ?? chorale.cantusFirmus"
            :line-shift="lineShiftOf(scoreOptions.humdrumFilters)"
            :outdated="annotator.active && !annotator.saves && annotator.changed"
        />
    </div>
</template>
