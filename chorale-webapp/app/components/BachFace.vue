<script setup>
const logoShape = useLogoShape();
</script>

<template>
    <g>
        <use class="skin" :href="logoShape('face')" />
        <slot></slot>
        <g class="eyes">
            <ellipse class="eye" cx="27.4" cy="29.5" rx="2.8" ry="3.4" />
            <ellipse class="eye" cx="36.6" cy="29.5" rx="2.8" ry="3.4" />
            <g class="pupils">
                <circle cx="27.4" cy="29.8" r="1.3" />
                <circle cx="36.6" cy="29.8" r="1.3" />
            </g>
        </g>
        <ellipse class="mouth" cx="32" cy="40.5" rx="3" ry="3.6" />
    </g>
</template>

<style scoped>
.skin,
.eye {
    fill: var(--ui-bg);
}

.eye {
    stroke: var(--ui-text-highlighted);
    stroke-width: .7;
}

.pupils,
.mouth {
    fill: var(--ui-text-highlighted);
}

.eyes,
.mouth {
    transform-box: fill-box;
    transform-origin: center;
}

.mouth {
    transform: scale(1.1, .12);
}
</style>
