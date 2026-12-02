<template>
    <ErrorSceneStage class="scene">
        <g class="fall">
            <g class="squash">
                <BachWig class="flip-wig" />
            </g>
        </g>
        <BachFace class="head">
            <circle class="blush" cx="25" cy="36" r="2.2" />
            <circle class="blush" cx="39" cy="36" r="2.2" />
        </BachFace>
    </ErrorSceneStage>
</template>

<style scoped>
.scene {
    --cycle: 8s;
}

.head,
.flip-wig {
    transform-origin: 32px 33.5px;
}

.head {
    animation: flip-head var(--cycle) infinite;
}

.flip-wig {
    animation: flip-wig var(--cycle) infinite;
}

.fall {
    animation: fall var(--cycle) infinite;
}

.squash {
    transform-origin: 32px 60.3px;
    animation: squash var(--cycle) ease-in-out infinite;
}

.head :deep(.pupils) {
    animation: watch-wig var(--cycle) ease-in-out infinite;
}

.head :deep(.mouth) {
    animation: gape var(--cycle) infinite;
}

.blush {
    fill: var(--color-rose-400);
    opacity: 0;
    animation: blush var(--cycle) infinite;
}

@keyframes flip-head {
    0%, 10% { transform: rotate(0); animation-timing-function: cubic-bezier(.5, 0, .3, 1.4); }
    17%, 62% { transform: rotate(180deg); animation-timing-function: cubic-bezier(.5, 0, .3, 1.4); }
    69%, 100% { transform: rotate(360deg); }
}

@keyframes flip-wig {
    0%, 10% { transform: rotate(0); animation-timing-function: cubic-bezier(.5, 0, .3, 1.4); }
    17%, 72% { transform: rotate(180deg); animation-timing-function: ease-in-out; }
    81%, 100% { transform: rotate(360deg); }
}

/* The wig drops off the upturned head, bounces three times and hops back. */
@keyframes fall {
    0%, 18.5% { transform: translateY(0); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    25% { transform: translateY(37.2px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    27.5% { transform: translateY(30.2px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    30% { transform: translateY(37.2px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    31.5% { transform: translateY(35px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    33% { transform: translateY(37.2px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    33.7% { transform: translateY(36.7px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    34.4%, 72% { transform: translateY(37.2px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    78% { transform: translateY(-6px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    81%, 100% { transform: translateY(0); }
}

@keyframes squash {
    0%, 24.6%, 28%, 29.7%, 32%, 100% { transform: scale(1); }
    25.6% { transform: scale(1.035, .945); }
    30.5% { transform: scale(1.015, .975); }
}

@keyframes watch-wig {
    0%, 19%, 46%, 56%, 100% { transform: translate(0, 0); }
    24%, 42% { transform: translate(0, -1.6px); }
    60%, 76% { transform: translate(0, 1.5px); }
}

@keyframes gape {
    0%, 10%, 84%, 100% { transform: scale(1.1, .12); }
    14%, 44% { transform: scale(.8, .7); }
    48%, 80% { transform: scale(.5, .35); }
}

@keyframes blush {
    0%, 44%, 86%, 100% { opacity: 0; }
    50%, 78% { opacity: .7; }
}
</style>
