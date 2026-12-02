<script setup>
const STAFF_LINES = [56, 64, 72, 80, 88];
const LEDGER_LINES = [{ x: 50, y: 48 }, { x: 71, y: 40 }, { x: 92, y: 32 }];
const LEDGER_LINE_HALF_WIDTH = 10;
</script>

<template>
    <ErrorSceneStage class="scene" :floor="false">
        <line v-for="y in STAFF_LINES" :key="y" class="line" x1="-47" x2="111" :y1="y" :y2="y" />
        <line
            v-for="(ledgerLine, index) in LEDGER_LINES"
            :key="ledgerLine.y"
            :class="['line', 'ledger-line', `ledger-line-${index + 1}`]"
            :x1="ledgerLine.x - LEDGER_LINE_HALF_WIDTH"
            :x2="ledgerLine.x + LEDGER_LINE_HALF_WIDTH"
            :y1="ledgerLine.y"
            :y2="ledgerLine.y"
        />
        <g class="climber">
            <g class="squash">
                <g class="balance">
                    <g transform="scale(.6) translate(-32 -59.5)">
                        <BachWig />
                        <BachFace />
                    </g>
                </g>
            </g>
        </g>
    </ErrorSceneStage>
</template>

<style scoped>
.scene {
    --cycle: 10s;
}

.line {
    stroke: var(--ui-border-accented);
    stroke-width: .6;
}

.ledger-line {
    transform-box: fill-box;
    transform-origin: left;
    transform: scaleX(0);
    animation: var(--cycle) infinite;
}

.ledger-line-1 {
    animation-name: ledger-line-1;
}

.ledger-line-2 {
    animation-name: ledger-line-2;
}

.ledger-line-3 {
    transform-origin: right;
    animation-name: ledger-line-3;
}

.climber {
    transform: translate(-34px, 80px);
    animation: climb var(--cycle) infinite;
}

.squash {
    animation: squash var(--cycle) infinite;
}

.balance {
    animation: teeter var(--cycle) ease-in-out infinite;
}

.climber :deep(.eyes) {
    animation: dread var(--cycle) infinite;
}

.climber :deep(.pupils) {
    animation: look-down var(--cycle) ease-in-out infinite;
}

.climber :deep(.mouth) {
    animation: gulp var(--cycle) infinite;
}

/* Four hops up the staff, three slower ones onto the ledger lines, then the fall. */
@keyframes climb {
    0% { transform: translate(-64px, 80px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    2.5% { transform: translate(-49px, 71px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    5%, 6.5% { transform: translate(-34px, 80px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    8.5% { transform: translate(-23.5px, 65px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    10.5%, 12% { transform: translate(-13px, 72px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    14% { transform: translate(-2.5px, 57px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    16%, 17.5% { transform: translate(8px, 64px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    19.5% { transform: translate(18.5px, 49px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    21.5%, 23.5% { transform: translate(29px, 56px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    26% { transform: translate(39.5px, 41px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    28.5%, 32.5% { transform: translate(50px, 48px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    35% { transform: translate(60.5px, 33px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    37.5%, 42% { transform: translate(71px, 40px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    44.5% { transform: translate(81.5px, 25px); animation-timing-function: cubic-bezier(.11, 0, .5, 0); }
    47%, 70% { transform: translate(92px, 32px); animation-timing-function: cubic-bezier(.5, 1, .89, 1); }
    77%, 100% { transform: translate(92px, 150px); }
}

@keyframes squash {
    0%, 4.9%, 6.5%, 12%, 17.5%, 23.5%, 32.5%, 42%, 48.4%, 70% { transform: scale(1); }
    5%, 10.5%, 16%, 21.5%, 28.5%, 37.5%, 47% { transform: scale(1.1, .86); }
    8.5%, 14%, 19.5%, 26%, 35%, 44.5% { transform: scale(.95, 1.07); }
    10.4%, 15.9%, 21.4%, 28.4%, 37.4%, 46.9% { transform: scale(.97, 1.04); }
    73%, 100% { transform: scale(.9, 1.14); }
}

@keyframes ledger-line-1 {
    0%, 25.5%, 82%, 100% { transform: scaleX(0); }
    28%, 78% { transform: scaleX(1); }
}

@keyframes ledger-line-2 {
    0%, 34.5%, 84%, 100% { transform: scaleX(0); }
    37%, 80% { transform: scaleX(1); }
}

@keyframes ledger-line-3 {
    0%, 44%, 57.2%, 100% { transform: scaleX(0); }
    46.5% { transform: scaleX(1); }
    56% { transform: scaleX(1); animation-timing-function: cubic-bezier(.6, 0, 1, .6); }
}

@keyframes teeter {
    0%, 48%, 58%, 100% { transform: rotate(0); }
    50% { transform: rotate(-6deg); }
    53% { transform: rotate(7deg); }
    56% { transform: rotate(-4deg); }
}

@keyframes dread {
    0%, 29%, 34%, 38%, 100% { transform: scale(1); }
    31%, 40%, 58% { transform: scale(1.1); }
    61%, 64%, 68%, 76% { transform: scale(1.3); }
    66% { transform: scale(1.3, .1); }
}

@keyframes look-down {
    0%, 29%, 33%, 38%, 62.5%, 100% { transform: translate(0, 0); }
    30.5%, 32%, 40%, 46% { transform: translate(-.6px, 1.5px); }
    50%, 61% { transform: translate(0, 1.7px); }
}

@keyframes gulp {
    0%, 38%, 100% { transform: scale(1.1, .12); }
    40%, 58% { transform: scale(.55, .4); }
    61%, 69% { transform: scale(1.3, .14); }
    71%, 80% { transform: scale(1.1, 1.1); }
}
</style>
