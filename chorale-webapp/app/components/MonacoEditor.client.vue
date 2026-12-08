<script setup>
import { useClipboard, useMediaQuery, useWindowSize } from '@vueuse/core';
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
    // The editor grows with its content between minHeight and maxHeight (in px) and scrolls beyond
    // that. Without a maxHeight it grows up to a share of the window.
    minHeight: {
        type: Number,
        default: 300,
    },
    maxHeight: {
        type: Number,
        default: null,
    },
    // The model of another editor to edit in its place, as the fullscreen editor does. Such an
    // editor fills its parent.
    sharedModel: {
        type: Object,
        default: null,
    },
});

const MAX_SHARE_OF_WINDOW = 0.6;
const { height: windowHeight } = useWindowSize();
const maxHeight = computed(() => props.maxHeight ?? Math.round(windowHeight.value * MAX_SHARE_OF_WINDOW));

const height = ref(props.minHeight);
// What the content alone asks for, so that a page can keep editors side by side equally tall.
const contentHeight = defineModel('contentHeight', { type: Number, default: 0 });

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

function fitHeightToContent() {
    if (!editor || props.sharedModel) return;
    contentHeight.value = Math.min(editor.getContentHeight(), maxHeight.value);
    height.value = Math.min(Math.max(contentHeight.value, props.minHeight), maxHeight.value);
    // Laid out at once, or the new line scrolls the content until the layout follows.
    monacoEl.value.style.height = `${height.value}px`;
    editor.layout({ width: monacoEl.value.clientWidth, height: height.value });
}

watch([() => props.minHeight, maxHeight], fitHeightToContent);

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
            ...(props.sharedModel ? { model: props.sharedModel } : { value: modelValue.value }),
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
        editor.onDidChangeModelContent(() => modelValue.value = editor.getValue());
        editor.onDidChangeCursorSelection(({ selection }) => hasSelection.value = !selection.isEmpty());

        if (props.sharedModel) editor.focus();

        editor.onDidContentSizeChange(keepCornerButtonOffScrollbar);
        editor.onDidLayoutChange(keepCornerButtonOffScrollbar);
        keepCornerButtonOffScrollbar();

        if (!props.sharedModel) {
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

onBeforeUnmount(() => editor?.dispose());

const emit = defineEmits(['closeFullscreen']);

const CORNER_BUTTON_MARGIN = 4;
const cornerButtonRight = ref(CORNER_BUTTON_MARGIN);

function keepCornerButtonOffScrollbar() {
    const { height, verticalScrollbarWidth } = editor.getLayoutInfo();
    const scrolls = editor.getScrollHeight() > height;
    cornerButtonRight.value = CORNER_BUTTON_MARGIN + (scrolls ? verticalScrollbarWidth : 0);
}

const isFullscreen = ref(false);
const fullscreenModel = shallowRef(null);
const enclosingForm = shallowRef(null);

function openFullscreen() {
    fullscreenModel.value = editor.getModel();
    enclosingForm.value = monacoEl.value.closest('form');
    isFullscreen.value = true;
}

// Focus returning to the fullscreen button would open its tooltip.
function focusEditorAfterFullscreen(event) {
    event.preventDefault();
    editor.focus();
}

function submitFromFullscreen() {
    if (!enclosingForm.value) return;
    isFullscreen.value = false;
    enclosingForm.value.requestSubmit();
}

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
    <div class="flex w-full flex-col" :class="sharedModel ? 'h-full' : undefined">
        <div class="relative flex flex-col" :class="sharedModel ? 'flex-1' : undefined">
            <div
                ref="monacoEl"
                :class="sharedModel ? 'flex-1' : undefined"
                :style="sharedModel ? undefined : { height: `${height}px` }"
            ></div>
            <UTooltip :text="$t(sharedModel ? 'closeFullscreenEditor' : 'fullscreenEditor')">
                <UButton
                    color="neutral"
                    variant="ghost"
                    size="xs"
                    :icon="sharedModel ? 'lucide:minimize-2' : 'lucide:maximize-2'"
                    :aria-label="$t(sharedModel ? 'closeFullscreenEditor' : 'fullscreenEditor')"
                    class="absolute top-1 z-10 bg-neutral-900/70 text-white/60 hover:bg-neutral-700 hover:text-white"
                    :style="{ right: `${cornerButtonRight}px` }"
                    @click="sharedModel ? emit('closeFullscreen') : openFullscreen()"
                />
            </UTooltip>
        </div>
        <div v-if="isTouchScreen" class="flex justify-end gap-1 pt-1" :class="sharedModel ? 'px-4' : undefined">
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
        <UModal
            v-if="!sharedModel"
            v-model:open="isFullscreen"
            fullscreen
            :title="$t('fullscreenEditor')"
            :close="false"
            :content="{ onCloseAutoFocus: focusEditorAfterFullscreen }"
            :ui="{ header: 'sr-only', body: 'p-0 sm:p-0', footer: 'justify-end' }"
        >
            <template #body>
                <div
                    class="h-full"
                    @keydown.ctrl.enter.capture.prevent.stop="submitFromFullscreen"
                    @keydown.meta.enter.capture.prevent.stop="submitFromFullscreen"
                >
                    <LazyMonacoEditor
                        v-model="modelValue"
                        :shared-model="fullscreenModel"
                        :schema="schema"
                        :schema-uri="schemaUri"
                        :options="options"
                        @close-fullscreen="isFullscreen = false"
                    />
                </div>
            </template>
            <template #footer>
                <UButton color="neutral" variant="ghost" :label="$t('closeFullscreenEditor')" @click="isFullscreen = false" />
                <UButton v-if="enclosingForm" :label="$t('submit')" @click="submitFromFullscreen" />
            </template>
        </UModal>
    </div>
</template>
