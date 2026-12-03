<script setup>
defineProps({
    curls: { type: Boolean, default: true },
});

const logoShape = useLogoShape();
</script>

<template>
    <g fill="currentColor">
        <use :href="logoShape('dome')" />
        <use v-if="curls" :href="logoShape('curls')" />
    </g>
</template>
