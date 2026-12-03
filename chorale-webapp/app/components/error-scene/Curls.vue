<script setup>
// The lowest curls drop first and roll the farthest, so no curl passes another.
// The drop is the way of a curl from its place in the logo down to the floor.
const curls = [
    { shape: 'curl-3', drop: 37.5, roll: -56, delay: 0 },
    { shape: 'curl-6', drop: 37.5, roll: 49, delay: .25 },
    { shape: 'curl-5', drop: 47.5, roll: 30, delay: .6 },
    { shape: 'curl-2', drop: 47.5, roll: -37, delay: .75 },
    { shape: 'curl-1', drop: 58.5, roll: -19, delay: 1.05 },
    { shape: 'curl-4', drop: 58.5, roll: 16, delay: 1.2 },
].map((curl) => ({
    ...curl,
    style: {
        '--drop': `${curl.drop}px`,
        '--roll': `${curl.roll}px`,
        '--delay': `${curl.delay}s`,
    },
}));

const pallor = useId();

const logoShape = useLogoShape();
</script>

<template>
    <ErrorSceneStage class="scene">
        <defs>
            <linearGradient :id="pallor" x1="0" y1="0" x2="0" y2="1">
                <stop offset="0" stop-color="var(--color-sky-400)" />
                <stop offset=".8" stop-color="var(--color-sky-400)" stop-opacity="0" />
            </linearGradient>
        </defs>
        <g class="head">
            <BachWig :curls="false" />
            <BachFace>
                <use class="pallor" :href="logoShape('face')" :fill="`url(#${pallor})`" />
            </BachFace>
        </g>
        <g v-for="curl in curls" :key="curl.shape" class="roll" :style="curl.style">
            <use class="drop" :href="logoShape(curl.shape)" fill="currentColor" />
        </g>
    </ErrorSceneStage>
</template>

<style scoped>
.scene {
    --cycle: 8s;
}

.roll,
.drop {
    animation: var(--cycle) var(--delay) infinite;
}

.roll {
    animation-name: roll;
}

.drop {
    animation-name: drop;
}

.head {
    animation: shiver var(--cycle) infinite;
}

.pallor {
    opacity: 0;
    animation: pale var(--cycle) infinite;
}

.head :deep(.eyes) {
    animation: stare var(--cycle) infinite;
}

.head :deep(.pupils) {
    animation: search var(--cycle) ease-in-out infinite;
}

.head :deep(.mouth) {
    animation: scream var(--cycle) infinite;
}

@keyframes drop {
    0%, 10% { transform: translateY(0); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    15.5% { transform: translateY(var(--drop)); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    17.2% { transform: translateY(calc(var(--drop) * .9)); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    19% { transform: translateY(var(--drop)); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    19.7% { transform: translateY(calc(var(--drop) * .985)); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    20.4%, 70% { transform: translateY(var(--drop)); animation-timing-function: cubic-bezier(.3, 1, .7, 1); }
    75% { transform: translateY(-6px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    77%, 100% { transform: translateY(0); }
}

@keyframes roll {
    0%, 10% { transform: translateX(0); animation-timing-function: linear; }
    15.5% { transform: translateX(calc(var(--roll) * .3)); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    38%, 70% { transform: translateX(var(--roll)); animation-timing-function: cubic-bezier(.4, 0, .8, 1); }
    76.5%, 100% { transform: translateX(0); }
}

@keyframes shiver {
    0%, 16%, 52%, 100% { transform: translateX(0); }
    18%, 22%, 26%, 30%, 34%, 38%, 42%, 46%, 50% { transform: translateX(-.9px); }
    20%, 24%, 28%, 32%, 36%, 40%, 44%, 48% { transform: translateX(.9px); }
}

@keyframes pale {
    0%, 16%, 92%, 100% { opacity: 0; }
    21%, 70% { opacity: 1; }
}

@keyframes stare {
    0%, 10%, 93%, 100% { transform: scale(.6); }
    12%, 16%, 56%, 88% { transform: scale(1); }
    18%, 52% { transform: scale(1.25); }
}

@keyframes scream {
    0%, 10%, 93%, 100% { transform: scale(1.1, .12); }
    12%, 16% { transform: scale(.55, .4); }
    18%, 52% { transform: scale(1, 1.25); }
    56%, 88% { transform: scale(.6, .35); }
}

@keyframes search {
    0%, 10%, 18%, 54%, 71%, 100% { transform: translate(0, 0); }
    12%, 16% { transform: translate(-.8px, 1.2px); }
    57%, 61% { transform: translate(-1.2px, 1px); }
    64%, 68% { transform: translate(1.2px, 1px); }
}
</style>
