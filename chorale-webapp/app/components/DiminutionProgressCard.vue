<script setup>
import progress from '~~/diminution-progress.json';

const props = defineProps({
    // { choraleId, number } of all chorales, for the numbers of the annotated ones.
    chorales: { type: Array, required: true },
});

const { t } = useI18n();
const localePath = useLocalePath();
const choraleRoute = useChoraleRoute();

const shareFound = ({ found, annotated }) => (annotated ? found / annotated : 0);

// A diminution is done when its queries find every annotated one and no other and meet all its test cases. The
// furthest come first.
const diminutions = DIMINUTIONS.map(({ id }) => {
    const counts = progress.diminutions[id];
    return { id, ...counts, done: counts.annotated > 0 && counts.found === counts.annotated && !counts.surplus && counts.testCasesMet === counts.testCases };
}).sort((a, b) => b.done - a.done || shareFound(b) - shareFound(a) || a.surplus - b.surplus);
const doneCount = diminutions.filter(({ done }) => done).length;
const annotatedCount = diminutions.reduce((sum, { annotated }) => sum + annotated, 0);
const testCaseCount = diminutions.reduce((sum, { testCases }) => sum + testCases, 0);

// The bar of a diminution stacks what is found of the annotated chorales and the test cases that are met, out of
// all of both. Each part is green once it is complete.
function barItems({ annotated, found, testCases, testCasesMet }) {
    return [
        { value: found, color: annotated > 0 && found === annotated ? 'success' : 'primary', ui: { segment: testCases ? 'box-content border-e-2 border-(--ui-bg)' : '' } },
        { value: testCasesMet, color: testCasesMet === testCases ? 'success' : 'primary' },
    ];
}

const UNCERTAIN_CHIP = { icon: 'lucide:question-mark', color: UNCERTAIN_COLOR, size: 12 };
// More dots than this no longer fit in a line and are not counted at a glance.
const MAX_UNCERTAIN_DOTS = 10;
const statusIcon = ({ done }) => (done ? 'lucide:circle-check' : 'lucide:circle-dashed');
const statusLabel = ({ done }) => t(done ? 'projectProgressDiminutionDone' : 'projectProgressDiminutionInProgress');

const annotatedChorales = computed(() => props.chorales.filter((chorale) => progress.chorales.includes(chorale.choraleId)));
</script>

<template>
    <UCard>
        <div class="flex items-center gap-2 font-semibold text-highlighted">
            <UIcon name="lucide:scan-search" class="size-4 text-muted" />
            {{ t('projectProgressDiminutions') }}
        </div>
        <i18n-t keypath="projectProgressDiminutionsCount" tag="div" class="mt-1 text-muted" scope="global">
            <template #done>
                <span class="text-3xl font-semibold text-highlighted">{{ doneCount }}</span>
            </template>
            <template #total>{{ diminutions.length }}</template>
        </i18n-t>
        <p class="mt-3 text-sm text-muted">{{ t('projectProgressDiminutionsExplanation') }}</p>
        <ul class="mt-3 text-sm">
            <li v-for="diminution in diminutions" :key="diminution.id" class="sm:grid sm:grid-cols-[minmax(0,1fr)_14rem] gap-x-4 items-center py-2.5 border-t border-default">
                <div class="flex items-center gap-2">
                    <UIcon :name="statusIcon(diminution)" class="size-4 shrink-0" :class="diminution.done ? 'text-success' : 'text-dimmed'" :title="statusLabel(diminution)" />
                    <span class="leading-tight" :class="{ 'font-medium text-highlighted': diminution.done }">{{ t(`diminution.${diminution.id}`) }}</span>
                </div>
                <div class="pl-6 mt-2 sm:pl-0 sm:mt-0">
                    <UProgressGroup :items="barItems(diminution)" :max="diminution.annotated + diminution.testCases" :ui="{ base: 'h-1.5' }" aria-hidden="true" />
                    <div class="flex flex-wrap gap-x-3 mt-1.5 text-xs text-muted tabular-nums">
                        <span>{{ t('projectProgressFoundOf', diminution) }}</span>
                        <span v-if="diminution.surplus" class="ml-auto text-warning">{{ t('projectProgressSurplus', diminution) }}</span>
                    </div>
                    <div v-if="diminution.testCases" class="mt-1 text-xs text-muted tabular-nums">{{ t('projectProgressTestCasesMet', diminution) }}</div>
                    <UTooltip v-if="diminution.uncertain" :text="t('projectProgressUncertainFound', diminution)">
                        <div class="inline-flex items-center gap-1.5 mt-1.5 text-xs leading-none text-muted tabular-nums" :aria-label="t('projectProgressUncertainFound', diminution)">
                            <NoteChip v-bind="UNCERTAIN_CHIP" />
                            {{ t('projectProgressUncertainLabel') }}
                            <span v-if="diminution.uncertain <= MAX_UNCERTAIN_DOTS" class="flex gap-0.5">
                                <span v-for="dot in diminution.uncertain" :key="dot" class="size-1 rounded-full nth-[5n+6]:ml-1" :class="dot <= diminution.uncertainFound ? 'bg-primary' : 'ring ring-inset ring-(--ui-text-dimmed)'" />
                            </span>
                            <template v-else>
                                <span class="flex w-14 h-1 rounded-full overflow-hidden ring ring-inset ring-(--ui-text-dimmed)">
                                    <span class="bg-primary" :style="{ width: `${diminution.uncertainFound / diminution.uncertain * 100}%` }" />
                                </span>
                                {{ t('projectProgressUncertainFoundOf', diminution) }}
                            </template>
                        </div>
                    </UTooltip>
                </div>
            </li>
        </ul>
        <p class="pt-3 mb-4 border-t border-default text-sm text-muted">
            {{ t('projectProgressComparedWith', { count: annotatedCount, chorales: annotatedChorales.length }) }}
            <template v-for="(chorale, index) in annotatedChorales" :key="chorale.choraleId">
                <ULink :to="choraleRoute(BACH_CHORALES.id, chorale.choraleId)" class="text-default underline decoration-dotted">{{ chorale.number }}</ULink>{{ index < annotatedChorales.length - 1 ? ', ' : '.' }}
            </template>
            <template v-if="testCaseCount">{{ ` ${t('projectProgressTestCases', { count: testCaseCount })}` }}</template>
            {{ t('projectProgressDoneExplanation') }}
        </p>
        <ULink :to="localePath('/query-comparison')" class="inline-flex items-center gap-1 text-sm text-primary">
            {{ t('queryComparison') }}
            <UIcon name="lucide:arrow-right" />
        </ULink>
    </UCard>
</template>
