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
    contentItems,
    layoutItems,
    voicesChoosable,
    voicesDescription,
    downloadLinks,
    downloadAll,
} = useChoraleExport(toRef(props, 'chorale'));
const isDev = import.meta.dev;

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
            <div class="w-80 p-3 flex flex-col gap-3">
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
