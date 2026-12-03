<script setup>
const props = defineProps({
    // { choraleId, number, title, modulationsAnnotated } in the order of their numbers.
    chorales: { type: Array, required: true },
});

const { t } = useI18n();
const localePath = useLocalePath();
const choraleRoute = useChoraleRoute();

const KEY_DEPENDENT_PATTERN_KEYS = ['deg', 'key', 'mode', 'keyDeg'];

const annotatedCount = computed(() => props.chorales.filter((chorale) => chorale.modulationsAnnotated).length);

const annotationStateLabel = (chorale) => t(chorale.modulationsAnnotated ? 'projectProgressAnnotated' : 'projectProgressOpen');
const accessibleLabel = (chorale) => `${t('choraleNumber', chorale)}, ${chorale.title}: ${annotationStateLabel(chorale)}`;
</script>

<template>
    <UCard>
        <div class="flex items-center gap-2 font-semibold text-highlighted">
            <UIcon name="lucide:music" class="size-4 text-muted" />
            {{ t('projectProgressModulations') }}
        </div>
        <i18n-t keypath="projectProgressModulationsCount" tag="div" class="mt-1 text-muted" scope="global">
            <template #annotated>
                <span class="text-3xl font-semibold text-highlighted">{{ annotatedCount }}</span>
            </template>
            <template #total>{{ chorales.length }}</template>
        </i18n-t>
        <div class="grid grid-cols-[repeat(37,minmax(0,1fr))] gap-0.5 sm:gap-[3px] mt-4">
            <UPopover v-for="chorale in chorales" :key="chorale.choraleId" mode="hover" arrow :open-delay="100" :content="{ side: 'top' }">
                <NuxtLink
                    :to="choraleRoute(BACH_CHORALES.id, chorale.choraleId)"
                    :aria-label="accessibleLabel(chorale)"
                    class="aspect-square rounded-full hover:ring-2 hover:ring-primary/40"
                    :class="chorale.modulationsAnnotated ? 'bg-primary' : 'bg-accented/70'"
                />
                <template #content>
                    <div class="px-2 py-1 text-xs">{{ chorale.number }}. {{ chorale.title }}</div>
                </template>
            </UPopover>
        </div>
        <div class="flex items-center gap-4 mt-3 text-xs text-muted">
            <span class="flex items-center gap-1.5"><span class="size-2 rounded-full bg-primary" /> {{ t('projectProgressAnnotated') }}</span>
            <span class="flex items-center gap-1.5"><span class="size-2 rounded-full bg-accented" /> {{ t('projectProgressOpen') }}</span>
        </div>
        <i18n-t keypath="projectProgressModulationsExplanation" tag="p" class="my-4 text-sm text-muted" scope="global">
            <template v-for="name in KEY_DEPENDENT_PATTERN_KEYS" #[name] :key="name"><ProseCode class="text-[0.8em]">{{ name }}</ProseCode></template>
            <template #annotateKeys>{{ t('annotateKeys') }}</template>
        </i18n-t>
        <ULink :to="localePath({ name: 'chorale' })" class="inline-flex items-center gap-1 text-sm text-primary">
            {{ t('projectProgressToChorales') }}
            <UIcon name="lucide:arrow-right" />
        </ULink>
    </UCard>
</template>
