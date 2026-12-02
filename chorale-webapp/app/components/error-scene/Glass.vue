<script setup>
const BOWL_CENTER = { x: 92, y: 70 };
const SHARD_REST_Y = 94;

const shards = [
    { x: -5, y: -3, scatter: -17, spin: -200 },
    { x: 0, y: -4, scatter: -8, spin: 140 },
    { x: 5, y: -3, scatter: 9, spin: 260 },
    { x: -4, y: 4, scatter: -12, spin: -120 },
    { x: 4, y: 4, scatter: 15, spin: 190 },
    { x: 0, y: 6, scatter: 3, spin: -300 },
    { x: -1, y: 0, scatter: -22, spin: 90 },
].map((shard) => {
    const x = BOWL_CENTER.x + shard.x;
    const y = BOWL_CENTER.y + shard.y;
    return {
        outline: `M${x - 2.5} ${y + 1.5} L${x} ${y - 2.5} L${x + 2.8} ${y + 1.8} Z`,
        style: {
            '--scatter': `${shard.scatter}px`,
            '--drop': `${SHARD_REST_Y - y}px`,
            '--spin': `${shard.spin}deg`,
        },
    };
});
</script>

<template>
    <ErrorSceneStage class="scene">
        <g class="waves" transform="rotate(27 32 40.5)">
            <path d="M48.4 29 A20 20 0 0 1 48.4 52" />
            <path d="M57.4 23.2 A31 31 0 0 1 57.4 57.8" />
            <path d="M66.4 17.4 A42 42 0 0 1 66.4 63.6" />
        </g>
        <g class="head">
            <g class="vibrato">
                <BachWig />
                <BachFace>
                    <circle class="blush" cx="25" cy="36" r="2.2" />
                    <circle class="blush" cx="39" cy="36" r="2.2" />
                </BachFace>
            </g>
        </g>
        <g class="glass">
            <g class="rattle">
                <path d="M92 80 L92 96.5 M86 96.5 L98 96.5" />
                <path class="bowl" d="M84 61 L100 61 C100 74 96.5 80 92 80 C87.5 80 84 74 84 61 Z" />
                <path class="cracks" d="M88 61 L90 67 L87 72 M97 63 L93 69 L95 75 L92 78 M90 67 L93 69" />
            </g>
        </g>
        <path v-for="shard in shards" :key="shard.outline" class="shard" :d="shard.outline" :style="shard.style" />
    </ErrorSceneStage>
</template>

<style scoped>
/* How strongly the head and the glass tremble, from 0 to 1. */
@property --vibrato {
    syntax: '<number>';
    inherits: true;
    initial-value: 0;
}

@property --resonance {
    syntax: '<number>';
    inherits: true;
    initial-value: 0;
}

.scene {
    --cycle: 9s;
}

.head {
    transform-origin: 32px 60px;
    animation: sing var(--cycle) infinite;
}

.vibrato {
    animation: vibrato .09s linear infinite alternate;
}

.head :deep(.eyes) {
    animation: close-eyes var(--cycle) infinite;
}

.head :deep(.pupils) {
    animation: look-ashamed var(--cycle) ease-in-out infinite;
}

.head :deep(.mouth) {
    animation: open-mouth var(--cycle) infinite;
}

.blush {
    fill: var(--color-rose-400);
    opacity: 0;
    animation: blush var(--cycle) infinite;
}

.waves {
    fill: none;
    stroke: currentColor;
    stroke-width: 1.3;
    stroke-linecap: round;
    opacity: 0;
    animation: swell var(--cycle) infinite;
}

.waves path {
    animation: pulse .6s linear infinite;
}

.waves path:nth-child(2) {
    animation-delay: .2s;
}

.waves path:nth-child(3) {
    animation-delay: .4s;
}

.glass,
.shard {
    stroke: var(--ui-text-highlighted);
    stroke-linecap: round;
    stroke-linejoin: round;
}

.glass {
    fill: none;
    stroke-width: 1.1;
    animation: resonate var(--cycle) linear infinite;
}

.rattle {
    animation: rattle .07s linear infinite alternate;
}

.bowl {
    fill: var(--ui-bg);
    animation: break var(--cycle) infinite;
}

.cracks {
    stroke-width: .6;
    opacity: 0;
    animation: crack var(--cycle) infinite;
}

.shard {
    fill: var(--ui-bg);
    stroke-width: .8;
    opacity: 0;
    transform-box: fill-box;
    transform-origin: center;
    animation: burst var(--cycle) infinite;
}

@keyframes sing {
    0%, 8%, 58%, 100% { transform: rotate(0); --vibrato: 0; }
    13% { transform: rotate(-8deg); }
    15% { --vibrato: 0; }
    16%, 50.5% { transform: rotate(-5deg); --vibrato: 1; }
    52% { transform: rotate(4deg); --vibrato: 0; }
}

@keyframes vibrato {
    from { transform: translateY(calc(var(--vibrato) * -.5px)); }
    to { transform: translateY(calc(var(--vibrato) * .5px)); }
}

@keyframes close-eyes {
    0%, 11%, 62%, 100% { transform: scale(1); }
    15%, 50.5% { transform: scale(1, .12); }
    52.5%, 57% { transform: scale(1.3); }
}

@keyframes open-mouth {
    0%, 8% { transform: scale(1.1, .12); }
    12% { transform: scale(.5, .4); }
    16% { transform: scale(1.1, 1.2); }
    40%, 50.5% { transform: scale(1.5, 1.7); }
    52.5%, 58% { transform: scale(.5, .35); }
    64%, 100% { transform: scale(.8, .12); }
}

@keyframes look-ashamed {
    0%, 52%, 70%, 74%, 96%, 100% { transform: translate(0, 0); }
    56%, 66% { transform: translate(1.6px, 1.3px); }
    79%, 91% { transform: translate(-1.4px, -1.2px); }
}

@keyframes blush {
    0%, 58%, 97%, 100% { opacity: 0; }
    66%, 91% { opacity: .75; }
}

@keyframes swell {
    0%, 15%, 51%, 100% { opacity: 0; }
    18% { opacity: .5; }
    40%, 50% { opacity: 1; }
}

@keyframes pulse {
    0%, 100% { stroke-opacity: .15; }
    30% { stroke-opacity: 1; }
}

@keyframes resonate {
    0%, 27%, 50.5%, 100% { --resonance: 0; }
    28% { --resonance: .12; }
    50% { --resonance: 1; }
}

@keyframes rattle {
    from { transform: translateX(calc(var(--resonance) * -1.25px)); }
    to { transform: translateX(calc(var(--resonance) * 1.25px)); }
}

@keyframes break {
    0%, 50%, 98%, 100% { opacity: 1; }
    50.1%, 94% { opacity: 0; }
}

@keyframes crack {
    0%, 42%, 50.1%, 100% { opacity: 0; }
    43%, 50% { opacity: 1; }
}

@keyframes burst {
    0%, 50% { opacity: 0; transform: translate(0, 0) rotate(0); }
    50.1% { opacity: 1; transform: translate(0, 0) rotate(0); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    53.5% { opacity: 1; transform: translate(calc(var(--scatter) * .6), -7px) rotate(calc(var(--spin) * .4)); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    59%, 90% { opacity: 1; transform: translate(var(--scatter), var(--drop)) rotate(var(--spin)); }
    94%, 100% { opacity: 0; transform: translate(var(--scatter), var(--drop)) rotate(var(--spin)); }
}
</style>
