<script setup>
defineProps({
    floor: { type: Boolean, default: true },
});
</script>

<template>
    <svg viewBox="-50.5 0 165 100" class="w-[380px] max-w-full text-primary" aria-hidden="true">
        <line v-if="floor" class="floor" x1="-50" x2="114" y1="97.5" y2="97.5" />
        <slot></slot>
    </svg>
</template>

<style scoped>
/* A figure leaves at the sides and through the floor, but may jump above the stage. */
svg {
    overflow: visible;
    clip-path: inset(-2rem 0 0);
}

.floor {
    stroke: var(--ui-border);
}
</style>
