<script setup>
import { useElementBounding, useElementHover, useMouse, useTimeoutFn } from '@vueuse/core';

const FALL_ASLEEP_AFTER_MS = 2500;
const PEEK_PAUSE_MS = { min: 8000, max: 20000 };
const MAX_PUPIL_OFFSET = 1.7;
const EYE_LEVEL = 30 / 64;

const logo = useTemplateRef('logo');
const isAwake = useElementHover(logo, { delayLeave: FALL_ASLEEP_AFTER_MS });
const isPeeking = ref(false);

const { x: pointerX, y: pointerY } = useMouse({ type: 'client' });
const { left, top, width, height } = useElementBounding(logo);

const pupilTransform = computed(() => {
    if (!isAwake.value) return null;
    const dx = pointerX.value - (left.value + width.value / 2);
    const dy = pointerY.value - (top.value + height.value * EYE_LEVEL);
    const distance = Math.hypot(dx, dy);
    if (!distance) return null;
    const reach = Math.min(1, distance / (width.value / 2)) * MAX_PUPIL_OFFSET;
    return `translate(${dx / distance * reach}px, ${dy / distance * reach}px)`;
});

const { start: peekLater, stop: cancelPeek } = useTimeoutFn(() => {
    isPeeking.value = true;
}, () => PEEK_PAUSE_MS.min + Math.random() * (PEEK_PAUSE_MS.max - PEEK_PAUSE_MS.min));

function stopPeeking() {
    isPeeking.value = false;
    peekLater();
}

watch(isAwake, (awake) => {
    isPeeking.value = false;
    if (awake) {
        cancelPeek();
    } else {
        peekLater();
    }
});

const logoShape = useLogoShape();
</script>

<template>
    <svg ref="logo" xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" aria-hidden="true" :class="{ awake: isAwake, peeking: isPeeking }">
        <use :href="logoShape('logo')" />
        <g class="eyelids" @animationend.self="stopPeeking">
            <g class="eyes">
                <ellipse cx="27.3" cy="30" rx="3.3" ry="3.7" fill="#fff" />
                <ellipse cx="36.7" cy="30" rx="3.3" ry="3.7" fill="#fff" />
                <g class="pupils" fill="#1e293b" :style="{ transform: pupilTransform }">
                    <circle cx="27.3" cy="30" r="1.7" />
                    <circle cx="36.7" cy="30" r="1.7" />
                </g>
            </g>
        </g>
    </svg>
</template>

<style scoped>
.eyelids,
.eyes {
    transform-box: fill-box;
    transform-origin: center;
}

.eyelids {
    transform: scaleY(0);
    transition: transform .18s ease-out;
}

.awake .eyelids {
    transform: scaleY(1);
}

.awake .eyes {
    animation: blink 4.6s infinite;
}

.awake .pupils {
    transition: transform .08s linear;
}

.peeking .eyelids {
    animation: peek 2.4s;
}

.peeking .pupils {
    animation: glance 2.4s ease-in-out;
}

@keyframes blink {
    0%, 94%, 100% { transform: scaleY(1); }
    97% { transform: scaleY(.08); }
}

@keyframes peek {
    0%, 100% { transform: scaleY(0); }
    8%, 42%, 52%, 90% { transform: scaleY(1); }
    47% { transform: scaleY(.08); }
}

@keyframes glance {
    0%, 12%, 88%, 100% { transform: translate(0, 0); }
    22%, 38% { transform: translate(-1.6px, .3px); }
    58%, 78% { transform: translate(1.6px, .3px); }
}

@media (prefers-reduced-motion: reduce) {
    .eyelids,
    .pupils {
        transition: none;
    }

    .awake .eyes,
    .peeking .eyelids,
    .peeking .pupils {
        animation: none;
    }
}
</style>
