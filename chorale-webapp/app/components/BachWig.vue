<script setup>
defineProps({
    curls: { type: Boolean, default: true },
});
</script>

<template>
    <g fill="currentColor">
        <use href="/favicon.svg#dome" />
        <use v-if="curls" href="/favicon.svg#curls" />
    </g>
</template>
