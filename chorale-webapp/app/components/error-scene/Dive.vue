<script setup>
const props = defineProps({
    statusCode: { type: Number, required: true },
});

const digits = computed(() => String(props.statusCode));
const badgeClip = useId();

const logoShape = useLogoShape();
</script>

<template>
    <div class="digits">
        <span>{{ digits[0] }}</span>
        <svg viewBox="0 0 64 64" aria-hidden="true">
            <clipPath :id="badgeClip">
                <rect width="64" height="64" rx="12" />
            </clipPath>
            <g :clip-path="`url(#${badgeClip})`">
                <rect class="skin" width="64" height="64" />
                <BachWig class="text-white" />
                <g class="bach">
                    <use class="skin" :href="logoShape('face')" />
                    <g class="eyes">
                        <ellipse cx="27.3" cy="30" rx="3.3" ry="3.7" />
                        <ellipse cx="36.7" cy="30" rx="3.3" ry="3.7" />
                        <g class="pupils">
                            <circle cx="27.3" cy="30" r="1.7" />
                            <circle cx="36.7" cy="30" r="1.7" />
                        </g>
                    </g>
                </g>
            </g>
        </svg>
        <span>{{ digits[2] }}</span>
    </div>
</template>

<style scoped>
.digits {
    --cycle: 9s;
    display: flex;
    align-items: center;
    gap: .075em;
    font-size: min(160px, 30vw);
    font-weight: 800;
    line-height: 1;
    color: var(--ui-primary);
}

svg {
    width: .94em;
    height: .94em;
}

.skin {
    fill: var(--ui-primary);
}

.bach {
    animation: dive var(--cycle) ease-in-out infinite;
}

.eyes {
    fill: #fff;
    transform-box: fill-box;
    transform-origin: center;
    animation: blink var(--cycle) infinite;
}

.pupils {
    fill: var(--ui-text-highlighted);
    animation: glance var(--cycle) ease-in-out infinite;
}

@keyframes dive {
    0%, 14% { transform: translateY(0); }
    22%, 34% { transform: translateY(50px); }
    40%, 78% { transform: translateY(21px); }
    84%, 92% { transform: translateY(50px); }
    100% { transform: translateY(0); }
}

@keyframes blink {
    0%, 5%, 9%, 44%, 48%, 70%, 73%, 75.5%, 78.5%, 100% { transform: scaleY(1); }
    7%, 46%, 71.5%, 77% { transform: scaleY(.08); }
}

@keyframes glance {
    0%, 8%, 22%, 48%, 72%, 100% { transform: translate(0, 0); }
    11%, 14% { transform: translate(0, 1.3px); }
    52%, 58% { transform: translate(-1.7px, 0); }
    62%, 68% { transform: translate(1.7px, 0); }
}
</style>
