<script setup>
import { ErrorSceneCrab, ErrorSceneCurls, ErrorSceneDive, ErrorSceneGlass, ErrorSceneHeadstand, ErrorSceneLedgerLines } from '#components';

const props = defineProps({
    error: { type: Object, required: true },
});

const { t } = useI18n();
const localePath = useLocalePath();

const SCENES = [
    // Bach is the zero in the middle of the status code.
    { name: 'Dive', component: ErrorSceneDive, drawsStatusCode: true },
    { name: 'Curls', component: ErrorSceneCurls },
    { name: 'LedgerLines', component: ErrorSceneLedgerLines },
    { name: 'Glass', component: ErrorSceneGlass },
    { name: 'Crab', component: ErrorSceneCrab },
    { name: 'Headstand', component: ErrorSceneHeadstand },
];

const statusCode = computed(() => Number(props.error.statusCode) || 500);
const hasZeroInTheMiddle = computed(() => /^\d0\d$/.test(String(statusCode.value)));
const scenes = computed(() => SCENES.filter((scene) => !scene.drawsStatusCode || hasZeroInTheMiddle.value));

// Drawn on the server and kept through hydration.
const sceneIndex = useState('error-scene', () => Math.floor(Math.random() * scenes.value.length));
const scene = computed(() => scenes.value[sceneIndex.value % scenes.value.length]);

const title = computed(() => t(`error${scene.value.name}Title`));
const reason = computed(() => t(statusCode.value === 404 ? 'errorNotFound' : 'errorFailed'));

useHead({ title });
</script>

<template>
    <NuxtLayout>
        <UContainer class="text-center">
            <div class="stage">
                <component :is="scene.component" :key="scene.name" v-bind="scene.drawsStatusCode ? { statusCode } : {}" />
            </div>
            <div class="flex justify-center gap-1.5 mt-2 mb-4">
                <UButton
                    v-for="(option, index) in scenes"
                    :key="option.name"
                    :label="String(index + 1)"
                    :aria-label="t('errorShowScene', { number: index + 1 })"
                    :aria-pressed="option === scene"
                    :color="option === scene ? 'primary' : 'neutral'"
                    :variant="option === scene ? 'solid' : 'outline'"
                    size="xs"
                    square
                    class="rounded-full w-7 justify-center"
                    @click="sceneIndex = index"
                />
            </div>
            <p v-if="!scene.drawsStatusCode" class="text-6xl font-extrabold text-primary mb-2">{{ statusCode }}</p>
            <Heading>{{ title }}</Heading>
            <p class="text-lg text-muted text-pretty mb-6">{{ reason }} {{ t(`error${scene.name}Text`) }}</p>
            <UButton :label="t('errorHome')" icon="lucide:house" @click="clearError({ redirect: localePath('/') })" />
        </UContainer>
    </NuxtLayout>
</template>

<style scoped>
.stage {
    display: flex;
    align-items: center;
    justify-content: center;
    height: 230px;
}

@media (prefers-reduced-motion: reduce) {
    .stage :deep(*) {
        animation: none !important;
    }
}
</style>
