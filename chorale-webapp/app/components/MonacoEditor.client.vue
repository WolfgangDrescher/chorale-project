<script setup>
import { useClipboard, useMediaQuery } from '@vueuse/core';
import * as monaco from 'monaco-editor';
import { jsonDefaults } from 'monaco-editor/language/json/monaco.contribution';

const modelValue = defineModel();

const props = defineProps({
    options: {
        type: Object,
        default: () => ({}),
    },
    schema: {
        type: Object,
        default: null,
    },
    // Each schema needs its own URI, or Monaco keeps the one of another page.
    schemaUri: {
        type: String,
        default: 'inmemory://schema/chorale-search-query.json',
    },
    // Without a maxHeight the editor fills its parent, at least as tall as minHeight. With one,
    // it grows with its content between minHeight and maxHeight (in px) and scrolls beyond that.
    minHeight: {
        type: Number,
        default: 300,
    },
    maxHeight: {
        type: Number,
        default: null,
    },
});

const height = ref(props.minHeight);

const monacoEl = ref();
let editor = null;
const hasSelection = ref(false);

// As an edit rather than setValue, which would clear the undo stack: a query loaded or handed over
// can be undone like typing.
function replaceText(range, text) {
    editor.pushUndoStop();
    editor.executeEdits('chorale-webapp', [{ range, text }]);
    editor.pushUndoStop();
}

function replaceAll(text) {
    replaceText(editor.getModel().getFullModelRange(), text);
}

watch(modelValue, (newValue) => {
    if (!editor) return;
    if (newValue !== editor.getValue()) replaceAll(newValue ?? '');
});

onMounted(() => {
    nextTick(() => {
        if (props.schema) {
            jsonDefaults.setDiagnosticsOptions({
                validate: true,
                schemas: [
                    {
                        uri: props.schemaUri,
                        fileMatch: ['*'],
                        schema: props.schema,
                    },
                ],
            });
        }
        editor = monaco.editor.create(monacoEl.value, Object.assign({
            value: modelValue.value,
            language: 'json',
            scrollBeyondLastLine: false,
            // wordWrap: 'on',
            wrappingStrategy: 'advanced',
            minimap: {
                enabled: false,
            },
            stickyScroll: {
                enabled: false,
            },
            fontSize: 16,
            // readOnly: true,
            hideCursorInOverviewRuler: true,
            overviewRulerLanes: 0,
            theme: 'vs-dark',
        }, props.options));
        editor.getModel().onDidChangeContent(() => modelValue.value = editor.getValue());
        editor.onDidChangeCursorSelection(({ selection }) => hasSelection.value = !selection.isEmpty());

        if (props.maxHeight) {
            const fitHeightToContent = () => {
                height.value = Math.min(Math.max(editor.getContentHeight(), props.minHeight), props.maxHeight);
            };
            editor.onDidContentSizeChange(fitHeightToContent);
            fitHeightToContent();
        }

        // The suggestion details panel (property/enum descriptions) is collapsed by
        // default and its open/closed state is a flag shared across every editor on the
        // page, persisted only for this page load. Flipping it the first time the
        // suggest widget appears makes it show expanded from then on, without a manual
        // toggle click every time.
        const suggestController = editor.getContribution('editor.contrib.suggestController');
        if (suggestController) {
            const widget = suggestController.widget.value;
            const subscription = widget.onDidShow(() => {
                editor.trigger('chorale-webapp', 'toggleSuggestionDetails', {});
                subscription.dispose();
            });
        }
    });
});

// On a touch screen Monaco can neither select all text nor paste from outside the editor.
const isTouchScreen = useMediaQuery('(pointer: coarse)');
// Unsupported outside a secure context, e.g. on a phone that opens the dev server over http.
const { isSupported: canReadClipboard } = useClipboard();
const toast = useToast();
const { t } = useI18n();

function offerUndo(title, icon, previousQuery) {
    toast.add({
        title,
        icon,
        actions: [{
            label: t('undo'),
            color: 'neutral',
            variant: 'outline',
            onClick: () => replaceAll(previousQuery),
        }],
    });
}

async function paste() {
    let text;
    try {
        text = await navigator.clipboard.readText();
    } catch {
        toast.add({ title: t('pasteQueryFailed'), color: 'error', icon: 'lucide:clipboard-x' });
        return;
    }
    const previousQuery = editor.getValue();
    const pastesOverSelection = hasSelection.value;
    if (pastesOverSelection) replaceText(editor.getSelection(), text);
    else replaceAll(text);
    offerUndo(t(pastesOverSelection ? 'selectionPasted' : 'queryPasted'), 'lucide:clipboard-paste', previousQuery);
}

function clear() {
    const previousQuery = editor.getValue();
    replaceAll('');
    offerUndo(t('queryCleared'), 'lucide:eraser', previousQuery);
    editor.focus();
}
</script>

<template>
    <div class="flex w-full flex-col" :class="maxHeight ? undefined : 'h-full'">
        <div
            ref="monacoEl"
            :class="maxHeight ? undefined : 'min-h-75 flex-1'"
            :style="maxHeight ? { height: `${height}px` } : undefined"
        ></div>
        <div v-if="isTouchScreen" class="flex justify-end gap-1 pt-1">
            <UButton
                v-if="canReadClipboard"
                color="neutral"
                variant="ghost"
                size="sm"
                icon="lucide:clipboard-paste"
                :label="hasSelection ? $t('pasteOverSelection') : $t('pasteQuery')"
                @click="paste"
            />
            <UButton
                color="neutral"
                variant="ghost"
                size="sm"
                icon="lucide:eraser"
                :label="$t('clearQuery')"
                :disabled="!modelValue"
                @click="clear"
            />
        </div>
    </div>
</template>
