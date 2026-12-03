<script>
// In the order of the page, the first is played until another one was used.
const mountedPlayers = new Set();
</script>

<script setup>
import { useMutationObserver } from '@vueuse/core';

const props = defineProps({
    // A chorale of the corpus, or a score of its own as **kern.
    choraleId: { type: String, default: '' },
    kern: { type: String, default: '' },
    measures: { type: String, default: '' },
    // A query of the page, marked where it matches in the chorale.
    highlightQuery: { type: String, default: null },
    // Follows the chorale and its measures in the caption.
    caption: { type: String, default: '' },
});

const measuresLabel = computed(() => props.measures && `T. ${props.measures.replace('-', '–')}`);
const captionParts = computed(() => [measuresLabel.value, props.caption].filter(Boolean));
const captionText = computed(() => (props.choraleId ? captionParts.value.map((part) => `, ${part}`).join('') : captionParts.value.join(', ')));

const { localScoreUrlGenerator } = useScoreUrlGenerator();
const scoreSource = computed(() => (props.kern ? { scoreData: props.kern } : { scoreUrl: localScoreUrlGenerator(props.choraleId) }));
const filters = computed(() => (props.measures ? [`myank -m ${props.measures}`] : []));
const { results, search: searchResults } = useHighlightQueryResults(props.choraleId, props.highlightQuery);
const player = useScorePlayer();
onMounted(searchResults);

// myank numbers the lines of the measures anew: they count on from the line of their first note.
const figure = useTemplateRef('figure');
const lineInChorale = ref(null);
const lineShown = ref(null);
const lastLineShown = ref(null);
watch(() => results.value?.length > 0 && props.measures, async (wanted) => {
    if (!wanted) return;
    const { positions } = await $fetch(`/positions/bach-370-chorales/${props.choraleId}.json`);
    const firstMeasure = props.measures.split('-')[0];
    lineInChorale.value = Number(Object.keys(positions).find((line) => positions[line].startsWith(`${firstMeasure}/`)));
}, { immediate: true });
useMutationObserver(figure, () => {
    const lines = [...figure.value.querySelectorAll('g.note, g.rest')].map((elem) => lineAndVoiceOf(elem.id)?.line).filter(Boolean);
    lineShown.value = lines.length ? Math.min(...lines) : null;
    lastLineShown.value = Math.max(0, ...lines);
}, { childList: true, subtree: true });
const lineShift = computed(() => {
    if (!props.measures) return 0;
    return lineInChorale.value && lineShown.value ? lineShown.value - lineInChorale.value : null;
});
const shifted = ({ startLine, endLine, gaps, linkedSections, ...section }) => ({
    ...section,
    startLine: startLine + lineShift.value,
    endLine: endLine + lineShift.value,
    gaps: gaps?.map(shifted),
    linkedSections: linkedSections?.map(shifted),
});
// A match in other measures would be marked at the last note the score has.
const isShown = ({ startLine, endLine }) => !props.measures || (startLine >= lineShown.value && endLine <= lastLineShown.value);
const resultsShown = computed(() => (lineShift.value === null ? [] : (results.value ?? []).map(shifted).filter(isShown)));
const sections = computed(() => [{ items: resultsShown.value.flatMap(sectionsOfResult) }]);
const notes = computed(() => [{ items: resultsShown.value.flatMap(linkedNoteIdsOfResult) }]);
onMounted(() => mountedPlayers.add(player));
onBeforeUnmount(() => mountedPlayers.delete(player));
useScorePlayerKeyboardShortcuts(() => mountedPlayers.values().next().value);
</script>

<template>
    <figure ref="figure" class="not-prose my-6">
        <div class="mx-auto flex w-fit max-w-full flex-col items-end">
            <ScorePlayerControls :player="player" compact class="transition-opacity duration-300" :class="!player.hasScore && 'opacity-0'" />
            <PlayableHighlightedScore :player="player" :horizontal="true" v-bind="scoreSource" :filters="filters" :sections="sections" :notes="notes" :verovio-options="{ scale: 40, pageMarginLeft: 42, pageMarginRight: 0 }" />
        </div>
        <figcaption v-if="choraleId || captionText" class="mt-2 w-0 min-w-full text-center text-sm text-dimmed text-pretty">
            <Chorale v-if="choraleId" :id="choraleId" :highlight-query="highlightQuery" />{{ captionText }}
        </figcaption>
    </figure>
</template>
