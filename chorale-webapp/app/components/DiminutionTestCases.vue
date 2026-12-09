<script setup>
// The test cases of the queries of the diminutions in a chorale, beside its score, which stays in use, see
// useDiminutionTestCases. A shown occurrence becomes one once its diminution is said to be expected there or not.
// A click on a passage highlights its notes in the score.
const props = defineProps({
    // The shown occurrences as annotations, by diminution: [{ id, annotations }].
    shownAnnotations: { type: Array, required: true },
    testCases: { type: Object, required: true },
});

const open = defineModel('open', { type: Boolean, default: false });
// The passage highlighted in the score: { voice, positions }, or null.
const highlightedPassage = defineModel('highlightedPassage', { type: Object, default: null });

watch(open, () => {
    highlightedPassage.value = null;
});

// The page makes room for the drawer, which is as wide.
useHead({ bodyAttrs: { class: computed(() => (open.value ? 'lg:pr-112' : '')) } });

const testCaseAnnotation = ({ chorale, diminution, expected, comment, ...annotation }) => annotation;
const annotationPassage = (annotation) => {
    if (Array.isArray(annotation)) return { voice: annotation[1], positions: [annotation[0]] };
    const { voice, uncertain, ...positionsByRole } = annotation;
    return { voice, positions: Object.values(positionsByRole) };
};
const passageLabel = ({ voice, positions }) => `${voice} ${positions.join(' ')}`;
const isHighlighted = (passage) => highlightedPassage.value !== null && passageLabel(highlightedPassage.value) === passageLabel(passage);

function highlight(passage) {
    highlightedPassage.value = isHighlighted(passage) ? null : passage;
}

// The test cases, and below them the shown occurrences that are none yet, both by diminution.
const sections = computed(() => {
    const cases = DIMINUTIONS.map(({ id }) => ({
        id,
        rows: props.testCases.cases.filter(({ diminution }) => diminution === id).map((testCase) => ({
            testCase,
            annotation: testCaseAnnotation(testCase),
            passage: { voice: testCase.voice, positions: props.testCases.positions(testCase) },
        })),
    }));
    const candidates = props.shownAnnotations.map(({ id, annotations }) => ({
        id,
        rows: annotations.filter((annotation) => !props.testCases.find(id, annotation)).map((annotation) => ({ annotation, passage: annotationPassage(annotation) })),
    }));
    return [
        { title: 'choraleDiminutionTestCases', empty: 'diminutionTestCasesEmpty', groups: cases },
        { title: 'diminutionTestCaseCandidates', hint: 'diminutionTestCaseCandidatesHint', groups: candidates },
    ].map((section) => ({ ...section, groups: section.groups.filter(({ rows }) => rows.length) }));
});

const diminutionColor = (id) => highlightColorsByName[DIMINUTIONS.find((diminution) => diminution.id === id).color];
const rowKey = (id, { passage }) => `${id} ${passageLabel(passage)}`;
const commentedRow = ref(null);

function toggleComment(key) {
    commentedRow.value = commentedRow.value === key ? null : key;
}

const expectations = [
    { expected: false, label: 'diminutionTestCaseNotExpected', color: 'error' },
    { expected: true, label: 'diminutionTestCaseExpected', color: 'success' },
];
</script>

<template>
    <UDrawer
        v-model:open="open"
        direction="right"
        :handle="false"
        :modal="false"
        :overlay="false"
        :dismissible="false"
        :title="$t('diminutionTestCases')"
        :description="$t('diminutionTestCasesDescription')"
        :portal="false"
        :ui="{ content: 'z-50 w-full max-w-md select-text!', container: 'min-w-0', header: 'shrink-0' }"
    >
        <template #actions>
            <UTooltip :text="testCases.error ?? undefined" :disabled="testCases.status !== 'failed'">
                <UIcon v-if="testCases.status === 'failed'" name="lucide:circle-alert" class="text-error" />
            </UTooltip>
            <template v-if="!testCases.saves">
                <UTooltip :text="$t('downloadModulations')">
                    <UButton size="sm" color="neutral" variant="ghost" icon="lucide:download" :aria-label="$t('downloadModulations')" @click="testCases.download()" />
                </UTooltip>
                <UTooltip :text="$t('createGithubIssue')">
                    <UButton size="sm" color="neutral" variant="ghost" icon="lucide:github" :aria-label="$t('createGithubIssue')" :to="testCases.issueUrl" target="_blank" />
                </UTooltip>
            </template>
            <UButton color="neutral" variant="ghost" size="sm" icon="lucide:x" :aria-label="$t('diminutionTestCasesClose')" @click="open = false" />
        </template>
        <template #body>
            <template v-for="section in sections" :key="section.title">
                <section v-if="section.groups.length || section.empty" class="mb-6">
                    <h3 class="text-sm font-semibold text-highlighted">{{ $t(section.title) }}</h3>
                    <p v-if="section.hint" class="text-xs text-muted">{{ $t(section.hint) }}</p>
                    <p v-if="!section.groups.length" class="mt-1 text-sm text-muted">{{ $t(section.empty) }}</p>
                    <template v-for="group in section.groups" :key="group.id">
                        <h4 class="mt-3 mb-1 flex items-start gap-1.5 text-sm text-highlighted">
                            <span class="mt-0.5 size-4 shrink-0 rounded-full" :style="{ backgroundColor: diminutionColor(group.id) }" />
                            {{ $t(`diminution.${group.id}`) }}
                        </h4>
                        <ul class="divide-y divide-default border-y border-default">
                            <li v-for="row in group.rows" :key="rowKey(group.id, row)" class="py-1.5 pr-1 pl-2" :class="isHighlighted(row.passage) && 'bg-primary/10 shadow-[inset_3px_0_0_var(--ui-primary)]'">
                                <div class="flex items-center gap-1">
                                    <button type="button" class="flex flex-1 cursor-pointer items-center gap-2 text-left text-sm tabular-nums" :aria-pressed="isHighlighted(row.passage)" @click="highlight(row.passage)">
                                        <UBadge size="md" color="neutral" variant="subtle" class="w-15 justify-center" :label="$t(`voice.${row.passage.voice}`)" />
                                        {{ row.passage.positions.join(' · ') }}
                                    </button>
                                    <UButton
                                        v-if="row.testCase"
                                        size="xs"
                                        color="neutral"
                                        variant="ghost"
                                        :icon="row.testCase.comment ? 'lucide:message-square-text' : 'lucide:message-square'"
                                        :class="!row.testCase.comment && 'text-dimmed'"
                                        :aria-label="$t('diminutionTestCaseComment')"
                                        :aria-expanded="commentedRow === rowKey(group.id, row)"
                                        @click="toggleComment(rowKey(group.id, row))"
                                    />
                                    <UButton
                                        v-for="expectation in expectations"
                                        :key="expectation.label"
                                        size="xs"
                                        :label="$t(expectation.label)"
                                        :color="row.testCase?.expected === expectation.expected ? expectation.color : 'neutral'"
                                        :variant="row.testCase?.expected === expectation.expected ? 'soft' : 'ghost'"
                                        :aria-pressed="row.testCase ? row.testCase.expected === expectation.expected : undefined"
                                        @click="testCases.expect(group.id, row.annotation, expectation.expected)"
                                    />
                                </div>
                                <UInput
                                    v-if="commentedRow === rowKey(group.id, row)"
                                    :model-value="row.testCase.comment ?? ''"
                                    size="xs"
                                    autofocus
                                    class="mt-1 mb-0.5 w-full"
                                    :placeholder="$t('diminutionTestCaseComment')"
                                    @change="testCases.comment(row.testCase, $event.target.value.trim())"
                                    @keydown.enter="$event.target.blur(); commentedRow = null"
                                />
                                <p v-else-if="row.testCase?.comment" class="px-1 pt-0.5 text-xs text-muted">{{ row.testCase.comment }}</p>
                            </li>
                        </ul>
                    </template>
                </section>
            </template>
        </template>
    </UDrawer>
</template>
