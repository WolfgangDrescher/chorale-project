<script setup>
// The downloads of a chorale in a popover: which voices are written out and how, as a PDF or a MEI.
const props = defineProps({
    // An item of the bachChorales collection.
    chorale: { type: Object, required: true },
});

const {
    content,
    layout,
    fourVoices,
    landscape,
    lyrics,
    takeFilters,
    activeFilters,
    contentItems,
    layoutItems,
    voicesChoosable,
    voicesDescription,
    downloadLinks,
    downloadAll,
} = useChoraleExport(toRef(props, 'chorale'));
const isDev = import.meta.dev;

// Why a filter of the page stays out of the PDF, see exportFilterRestriction.
const RESTRICTION_LABELS = { scoreOnly: 'exportFiltersScoreOnly', allVoicesOnly: 'exportFiltersAllVoicesOnly' };

const { t } = useI18n();
const activeFiltersShown = ref(false);
const takenFilters = computed(() => activeFilters.value.filter(({ restriction }) => !restriction));
const someFiltersOnlyInPdf = computed(() => takenFilters.value.some(({ inMei }) => !inMei));
const filtersNotTaken = computed(() => activeFilters.value
    .filter(({ restriction }) => restriction)
    .map(({ label, restriction }) => `${label} (${t(RESTRICTION_LABELS[restriction])})`)
    .join(', '));

// Options side by side, the chosen one filled with the primary color.
const SEGMENTED_UI = {
    fieldset: 'w-full',
    item: 'group flex-1 justify-center py-1.5 has-data-[state=checked]:bg-primary has-data-[state=checked]:border-primary',
    label: 'font-normal group-has-data-[state=checked]:text-inverted',
};
</script>

<template>
    <UPopover arrow :content="{ align: 'end', onOpenAutoFocus: (event) => event.preventDefault() }">
        <UButton icon="lucide:download" trailing-icon="lucide:chevron-down" color="neutral" variant="outline" :aria-label="$t('download')" />
        <template #content>
            <div class="w-80 max-h-(--reka-popover-content-available-height) overflow-y-auto p-3 flex flex-col gap-3">
                <UFormField :label="$t('exportContent')" size="xs">
                    <URadioGroup v-model="content" :items="contentItems" variant="table" orientation="horizontal" indicator="hidden" size="xs" :ui="SEGMENTED_UI" />
                </UFormField>
                <UFormField :label="$t('exportLayout')" size="xs">
                    <URadioGroup v-model="layout" :items="layoutItems" variant="table" orientation="horizontal" indicator="hidden" size="xs" :ui="SEGMENTED_UI" />
                </UFormField>
                <USeparator />
                <div class="flex flex-col gap-2">
                    <USwitch v-if="voicesChoosable" v-model="fourVoices" :label="$t('exportFourVoices')" :description="voicesDescription" size="xs" />
                    <USwitch v-model="landscape" :label="$t('landscape')" size="xs" />
                    <USwitch v-model="lyrics" :label="$t('exportLyrics')" size="xs" />
                    <div class="flex items-center gap-2">
                        <USwitch v-model="takeFilters" :label="$t('exportFilters')" :description="activeFilters.length ? undefined : $t('exportFiltersNone')" :disabled="!activeFilters.length" size="xs" />
                        <UButton
                            v-if="takeFilters && activeFilters.length"
                            :label="String(takenFilters.length)"
                            :trailing-icon="activeFiltersShown ? 'lucide:chevron-up' : 'lucide:chevron-down'"
                            :aria-label="$t('exportFiltersShow')"
                            :aria-expanded="activeFiltersShown"
                            color="neutral"
                            variant="soft"
                            size="xs"
                            class="ml-auto -my-1"
                            @click="activeFiltersShown = !activeFiltersShown"
                        />
                    </div>
                </div>
                <div v-if="takeFilters && activeFiltersShown && activeFilters.length" class="rounded-md bg-elevated/60 p-2.5 flex flex-col gap-2 text-xs">
                    <div v-if="takenFilters.length">
                        <div v-for="filter in takenFilters" :key="filter.option" class="flex items-baseline gap-3 py-0.5">
                            <span class="truncate">
                                {{ filter.label }}<span v-if="filter.suffix" class="text-muted"> ({{ filter.suffix }})</span>
                            </span>
                            <UTooltip :text="filter.command" :ui="{ content: 'h-auto max-w-sm', text: 'whitespace-normal font-mono text-xs' }">
                                <span class="ml-auto max-w-32 truncate font-mono text-[0.6rem] text-muted">{{ filter.command }}</span>
                            </UTooltip>
                        </div>
                    </div>
                    <div
                        v-if="filtersNotTaken || someFiltersOnlyInPdf"
                        class="flex flex-col gap-1 text-[0.65rem] text-dimmed"
                        :class="{ 'border-t border-default pt-2': takenFilters.length }"
                    >
                        <p v-if="filtersNotTaken">
                            {{ $t('exportFiltersNotTaken', { filters: filtersNotTaken }) }}
                        </p>
                        <p v-if="someFiltersOnlyInPdf">
                            {{ $t('exportFiltersMei') }}
                        </p>
                    </div>
                </div>
                <USeparator />
                <div class="flex gap-2">
                    <UButton
                        v-for="(link, format) in downloadLinks"
                        :key="format"
                        :to="link.to"
                        :download="link.download"
                        external
                        :label="format.toUpperCase()"
                        :aria-label="$t('downloadFormat', { format: format.toUpperCase() })"
                        icon="lucide:download"
                        :color="format === 'pdf' ? 'primary' : 'neutral'"
                        :variant="format === 'pdf' ? 'solid' : 'outline'"
                        class="flex-1 justify-center"
                    />
                </div>
                <UButton v-if="isDev" :label="$t('downloadAll')" icon="lucide:bug" color="neutral" variant="ghost" size="xs" @click="downloadAll" />
            </div>
        </template>
    </UPopover>
</template>
