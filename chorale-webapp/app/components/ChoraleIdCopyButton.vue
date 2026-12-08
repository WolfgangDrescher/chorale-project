<script setup>
import { useClipboard } from '@vueuse/core';

const props = defineProps({
    choraleId: { type: String, required: true },
    iconOnlyWhenCopied: { type: Boolean, default: false },
});

const { t } = useI18n();
const { copy, copied } = useClipboard();

const icon = computed(() => {
    if (copied.value) return 'lucide:copy-check';
    return props.iconOnlyWhenCopied ? undefined : 'lucide:copy';
});
</script>

<template>
    <UTooltip :text="copied ? t('copied') : t('copy')" :content="{ side: 'top' }">
        <UButton
            :label="choraleId"
            :trailing-icon="icon"
            color="neutral"
            variant="soft"
            size="xs"
            class="min-w-0 font-mono"
            :ui="{ trailingIcon: 'text-dimmed' }"
            @click="copy(choraleId)"
        />
    </UTooltip>
</template>
