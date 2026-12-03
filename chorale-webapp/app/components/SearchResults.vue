<script setup>
import { breakpointsTailwind, useBreakpoints } from '@vueuse/core';

// The outcome of a search made with useChoraleSearch: the error or progress while it runs, and
// afterwards the matches per chorale. The empty slot replaces what is shown before the first
// search, after an error and when there are no matches.
const props = defineProps({
    search: { type: Object, required: true },
});

const localePath = useLocalePath();
const { localScoreUrlGenerator } = useScoreUrlGenerator();

const scoreOptions = useSearchScoreOptions();
useChoraleKeyboardShortcuts({ scoreOptions });

const {
    results,
    searchFetchCompleted,
    chorales,
    choraleEntries,
    totalMatches,
    pagedChoraleEntries,
    page,
    sortBy,
    sortDescending,
    pending,
    progress,
    durationMs,
    error,
} = props.search;

// Few page buttons and no jump to the first and last page on a narrow screen, where the
// pagination would otherwise be wider than the screen.
const isWideScreen = useBreakpoints(breakpointsTailwind).greaterOrEqual('sm');
const paginationProps = computed(() => ({
    siblingCount: isWideScreen.value ? 2 : 1,
    ui: { first: 'hidden sm:inline-flex', last: 'hidden sm:inline-flex' },
}));

// Splits a chorale's results into one HighlightedScore section group per
// queryId, so results from different combined queries get visually distinct
// colors. Results without a queryId (a single, non-array query) all fall into
// one group with no explicit color, picking up HighlightedScore's own default.
function colorForQueryId(queryId) {
    if (queryId === '') return undefined;
    if (queryId in highlightColorsByName) return highlightColorsByName[queryId]; // e.g. a query id of "green" forces that exact color
    const colorIndex = Number(queryId);
    return Number.isInteger(colorIndex) ? defaultHighlightColors[colorIndex % defaultHighlightColors.length] : undefined;
}

// A search that reads the lyrics shows them once its results are in; the other options stay as they are.
watch(results, (resultsByChorale) => {
    if (Object.values(resultsByChorale).flat().some((item) => item.verses?.length)) scoreOptions.showLyrics = true;
}, { immediate: true });

function sectionsForItems(items) {
    const itemsByQueryId = new Map();
    for (const item of items) {
        const queryId = item.queryId ?? '';
        if (!itemsByQueryId.has(queryId)) itemsByQueryId.set(queryId, []);
        itemsByQueryId.get(queryId).push(...sectionsOfResult(item));
    }

    return Array.from(itemsByQueryId.entries()).map(([queryId, sectionItems]) => ({
        items: sectionItems,
        color: colorForQueryId(queryId),
    }));
}

// The single notes the results link in other voices, circled in the color of their query.
function notesForItems(items) {
    const noteIdsByQueryId = new Map();
    for (const item of items) {
        const queryId = item.queryId ?? '';
        if (!noteIdsByQueryId.has(queryId)) noteIdsByQueryId.set(queryId, []);
        noteIdsByQueryId.get(queryId).push(...linkedNoteIdsOfResult(item));
    }
    return Array.from(noteIdsByQueryId, ([queryId, noteIds]) => ({ items: noteIds, color: colorForQueryId(queryId) }));
}

const players = useScorePlayers(() => pagedChoraleEntries.value.map(([choraleId]) => choraleId));

// Falls back to the first chorale of the page.
useScorePlayerKeyboardShortcuts(() => players.value.values().next().value);

function choraleLink(choraleId, items) {
    const sections = sectionsForItems(items).flatMap(({ items: sectionItems }) => sectionItems);
    return { path: localePath(`/chorale/bach/${choraleId}`), query: { matches: matchesParameter(sections) } };
}
</script>

<template>
    <UAlert v-if="error" color="error" variant="subtle" :title="error.data?.message ?? $t('searchError')" class="mb-8">
        <template v-if="error.data?.errors?.length" #description>
            <ul>
                <li v-for="(msg, i) in error.data.errors" :key="i">{{ msg }}</li>
            </ul>
        </template>
    </UAlert>
    <SearchProgress v-if="pending" :progress="progress" class="mt-8" />
    <slot v-else-if="!searchFetchCompleted || choraleEntries.length === 0" name="empty" :completed="searchFetchCompleted">
        <UEmpty
            :title="searchFetchCompleted ? $t('noResults') : undefined"
            :description="searchFetchCompleted ? undefined : $t('noResultsDescription')"
            icon="lucide:file-search"
        />
    </slot>
    <template v-else>
        <div class="flex flex-wrap items-center justify-between gap-4 my-4">
            <i18n-t keypath="matchesFound" :plural="choraleEntries.length" tag="p" class="text-sm" scope="global">
                <template #matches>{{ totalMatches }}</template>
                <template #duration>
                    <span v-if="durationMs !== null" class="text-dimmed tabular-nums">({{ $t('searchDuration', { duration: formatDuration(durationMs) }) }})</span>
                </template>
            </i18n-t>
            <div class="flex flex-wrap items-center gap-2">
                <ScoreOptionsPalette :score-options="scoreOptions" size="xs" />
                <ScorePlayerSettings variant="outline" size="xs" />
                <UFieldGroup>
                    <USelect
                        v-model="sortBy"
                        :items="[
                            { label: $t('sortById'), value: 'id' },
                            { label: $t('sortByMatches'), value: 'matches' },
                            { label: $t('sortByDensity'), value: 'density' },
                        ]"
                        size="xs"
                        class="w-28"
                        :aria-label="$t('sortBy')"
                    />
                    <UButton
                        color="neutral"
                        variant="outline"
                        size="xs"
                        :icon="sortDescending ? 'lucide:arrow-down-wide-narrow' : 'lucide:arrow-up-narrow-wide'"
                        :aria-label="sortDescending ? $t('sortDescending') : $t('sortAscending')"
                        @click="sortDescending = !sortDescending"
                    />
                </UFieldGroup>
                <UPagination v-model:page="page" :total="choraleEntries.length" :items-per-page="CHORALES_PER_PAGE" size="xs" v-bind="paginationProps" />
            </div>
        </div>
        <div class="flex flex-col gap-4">
            <ChoraleCard
                v-for="([choraleId, items]) in pagedChoraleEntries"
                :key="choraleId"
                :chorale-id="choraleId"
                :chorale="chorales?.[choraleId]"
                :match-count="items.length"
                :player="players.get(choraleId)"
                :to="choraleLink(choraleId, items)"
            >
                <PlayableHighlightedScore
                    :player="players.get(choraleId)"
                    :horizontal="scoreOptions.showHorizontalViewMode"
                    :score-url="localScoreUrlGenerator(choraleId)"
                    :verovio-options="{
                        ...scoreOptions.verovioOptions,
                        pageMarginLeft: 42,
                    }"
                    :base-filters="scoreOptions.baseFilters"
                    :filters="scoreOptions.humdrumFilters"
                    :sections="sectionsForItems(items)"
                    :notes="notesForItems(items)"
                    :scroll-to-first-section="scoreOptions.showHorizontalViewMode"
                />
            </ChoraleCard>
        </div>
        <div class="flex justify-center my-4">
            <UPagination v-model:page="page" :total="choraleEntries.length" :items-per-page="CHORALES_PER_PAGE" v-bind="paginationProps" />
        </div>
    </template>
</template>
