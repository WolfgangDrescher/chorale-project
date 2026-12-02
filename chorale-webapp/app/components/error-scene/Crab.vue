<template>
    <ErrorSceneStage class="scene">
        <g class="walk">
            <BachWig class="wig" />
        </g>
        <BachFace class="face" />
    </ErrorSceneStage>
</template>

<style scoped>
/* 1 while the wig walks on its curls, 0 while it rests. */
@property --scuttle {
    syntax: '<number>';
    inherits: true;
    initial-value: 0;
}

.scene {
    --cycle: 9s;
}

.walk {
    animation: walk var(--cycle) infinite;
}

.wig {
    transform-origin: 32px 56px;
    animation: scuttle .1s linear infinite alternate;
}

.face :deep(.eyes) {
    animation: blink var(--cycle) infinite;
}

.face :deep(.pupils) {
    animation: follow-wig var(--cycle) ease-in-out infinite;
}

.face :deep(.mouth) {
    animation: gape var(--cycle) infinite;
}

/* Down from the head, out to the right, back in from the left and up again. */
@keyframes walk {
    0%, 8% { transform: translate(0, 0); --scuttle: 0; animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    12% { transform: translate(3px, -6px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    17.9% { --scuttle: 0; }
    18% { transform: translate(16px, 38px); --scuttle: 1; animation-timing-function: linear; }
    40% { transform: translate(125px, 38px); animation-timing-function: step-end; }
    50% { transform: translate(-125px, 38px); animation-timing-function: linear; }
    72% { transform: translate(-16px, 38px); --scuttle: 1; }
    72.1% { --scuttle: 0; }
    74% { transform: translate(-16px, 38px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    79% { transform: translate(-4px, -9px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    83%, 100% { transform: translate(0, 0); --scuttle: 0; }
}

@keyframes scuttle {
    from { transform: rotate(calc(var(--scuttle) * -6deg)); }
    to { transform: rotate(calc(var(--scuttle) * 6deg)); }
}

@keyframes follow-wig {
    0%, 10%, 43%, 51%, 84%, 100% { transform: translate(0, 0); }
    18% { transform: translate(.9px, 1.4px); }
    30%, 40% { transform: translate(1.7px, .6px); }
    54%, 60% { transform: translate(-1.7px, .6px); }
    72% { transform: translate(-.9px, 1.4px); }
    79% { transform: translate(0, -1.5px); }
}

@keyframes blink {
    0%, 43.5%, 46.5%, 47.5%, 50%, 100% { transform: scaleY(1); }
    45%, 48.7% { transform: scaleY(.08); }
}

@keyframes gape {
    0%, 10%, 86%, 100% { transform: scale(1.1, .12); }
    14%, 40% { transform: scale(.55, .4); }
    44%, 82% { transform: scale(.8, .12); }
}
</style>
