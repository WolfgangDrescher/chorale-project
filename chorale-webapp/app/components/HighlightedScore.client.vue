<script setup lang="ts">
import { useEventListener, useResizeObserver } from '@vueuse/core';

const props = withDefaults(defineProps<{
    // The URL of the score, or its **kern itself, e.g. of an upload. scoreData wins.
    scoreUrl?: String,
    scoreData?: String,
    verovioOptions?: {
        type: Object,
        default: () => ({}),
    },
    notes?: NotesProp,
    lines?: LinesProp,
    sections?: SectionsProp,
    connections?: ConnectionsProp,
    filters?: Array<string>,
    // Applied before filters, see BASE_FILTERS.
    baseFilters?: Array<string>,
    horizontal?: Boolean,
    scrollToFirstSection?: Boolean,
    // The line of a note to keep in view: scrolled to whenever it changes and is out of view, in
    // the horizontal view the score, otherwise the page. Wins over scrollToFirstSection.
    scrollToLine?: Number,
    // Shows the notes and rests as clickable, for a noteClick that does something.
    clickableNotes?: Boolean,
    // Also a click where a voice holds a note, beside a note another voice attacks, as a noteClick.
    clickableHeldNotes?: Boolean,
}>(), {
    baseFilters: () => BASE_FILTERS,
});

const emit = defineEmits<{
    // A click on (or near) a note or a rest: its element id, and the line and voice read off it.
    // Where the voice holds the note, the line is that of the other note and `held` is true.
    noteClick: [note: { id: string, line: number, voice: number, held?: boolean, altKey: boolean }],
    // Whenever the score is loaded into Verovio, also again with other filters: the function that
    // calls a method of the toolkit it is loaded into, e.g. to render it to MIDI.
    scoreLoaded: [event: { callVerovioMethod: (method: string, ...args: unknown[]) => Promise<unknown> }],
}>();

defineOptions({ inheritAttrs: false });

const { resolvedNotes, resolvedLines, resolvedSections } = useResolveHighlightedScoreProps(props);

const hasBottomLabels = computed(() => [...resolvedSections.value, ...resolvedLines.value]
    .some((group) => group.items.some((item) => item.label?.position === 'bottom')));

// A label under a marker with its gap above, as space below a system for it.
const BOTTOM_LABEL_HEIGHT_REM = 2.5;

// Space below the last system for the labels under a marker.
const bottomLabelSpace = computed(() => hasBottomLabels.value ? `${BOTTOM_LABEL_HEIGHT_REM}rem` : '0px');

// The labels under a marker stand between the systems, Verovio's spacing begins below the figured bass.
const spacingSystemForBottomLabels = computed(() => {
    if (!hasBottomLabels.value) return null;
    const { spacingSystem = 4, scale = 100 } = props.verovioOptions ?? {};
    const labelHeightPx = BOTTOM_LABEL_HEIGHT_REM * parseFloat(getComputedStyle(document.documentElement).fontSize);
    // A Verovio unit is 9px at a scale of 100.
    return Math.max(spacingSystem, Math.ceil(labelHeightPx / (9 * scale / 100)));
});

// Two sections over the same lines with other gaps are other markers.
const gapsKey = (section) => (section.gaps ?? []).map(({ startLine, endLine }) => `${startLine}-${endLine}`).join(',');

const verovioCanvas = ref(null);

const { loadScore, setScore, applyScoreFormatting, formattedScoreData } = useScoreFormatter();

const scoreFilters = computed(() => [...props.baseFilters, ...(props.filters ?? [])]);

watch(scoreFilters, (filters) => {
    applyScoreFormatting([], filters);
});

const verovioCanvasAttrs = computed(() => {
    return Object.assign({
        pageMargin: 50,
        viewMode: props.horizontal ? 'horizontal' : 'vertical',
        options: {
            // Every measure gets its number, to find the measures of a text by.
            mnumInterval: 1,
            // Repeats are not played.
            expandNever: true,
            ...props.verovioOptions,
            ...(spacingSystemForBottomLabels.value && { spacingSystem: spacingSystemForBottomLabels.value }),
            svgBoundingBoxes: true,
            // svgViewBox: true,
        },
        data: formattedScoreData.value,
    });
});

const scoreContainer = useTemplateRef('scoreContainer');
const markerContainer = useTemplateRef('markerContainer');
const wrapperElem = useTemplateRef('wrapperElem');
const scoreKey = ref(Date.now());

// The top of each row of labels under the markers, which the labels of a row agree on.
const bottomLabelRows = reactive(new Map());
provide('bottomLabelRows', bottomLabelRows);
watch(scoreKey, () => bottomLabelRows.clear(), { flush: 'sync' });

const markerContainerStyle = reactive<{
    width: string | undefined,
    height: string | undefined,
}>({
    width: undefined,
    height: undefined,
});

const { scrollElementIntoView } = useHorizontalScroll();

// The first background color found walking up from the element, since the page behind the score
// may not be white.
function backgroundBehind(elem) {
    for (let current = elem; current; current = current.parentElement) {
        const color = getComputedStyle(current).backgroundColor;
        if (color && color !== 'transparent' && !/rgba?\(.*,\s*0\)$/.test(color)) return color;
    }
    return '#fff';
}

// The fade on the right edge of the sticky system start of the horizontal view, in pixels.
const STICKY_FADE_WIDTH = 28;

// In the horizontal view the system start (labels, brace, clef, key and time signature) stays at
// the left edge while the score scrolls: a clone of just those parts, on an opaque background so
// the notes scrolling underneath do not show through. It sits above the markers (up to z-30).
function useStickySystemStart({ scoreContainer, wrapperElem, horizontal, bottomLabelSpace }) {
    const PADDING = 8;
    // A fade on its right edge hints that the score continues to its left; it is only shown
    // together with the copy, so it does not mark the true start of the piece.

    const elem = useTemplateRef('stickySystemStartElem');
    const style = reactive({ width: '0px', height: '0px', backgroundColor: '#fff' });
    const scrollLeft = ref(0);
    // The copy only takes over once the real system start has scrolled out of view. Before that
    // it would cover markers reaching left of the first note (a segment at the start of the
    // piece), which then jump as soon as the score is scrolled by a pixel.
    const visible = computed(() => scrollLeft.value >= (parseFloat(style.width) || 0));

    const fadeStyle = computed(() => ({
        left: '100%',
        width: `${STICKY_FADE_WIDTH}px`,
        height: style.height,
        backgroundImage: `linear-gradient(to right, ${style.backgroundColor}, transparent)`,
        opacity: visible.value ? 1 : 0,
    }));

    function onScroll() {
        scrollLeft.value = wrapperElem.value?.scrollLeft ?? 0;
    }

    function update() {
        const target = elem.value;
        if (!target) return;
        target.replaceChildren();
        style.width = '0px';
        const svg = scoreContainer.value?.querySelector('svg');
        const firstMeasure = svg?.querySelector('g.measure');
        const system = firstMeasure?.parentElement;
        if (!horizontal() || !svg || !firstMeasure || !system) return;

        const svgRect = svg.getBoundingClientRect();
        const eventLefts = Array.from(firstMeasure.querySelectorAll('.note, .rest, .mRest'), el => el.getBoundingClientRect().left);
        const firstEventLeft = eventLefts.length ? Math.min(...eventLefts) : Infinity;
        let right = 0;

        // Only what the system start shows is cloned: the ancestors of the system as empty shells (they
        // carry the scale and viewBox), then the system's own line, brace and labels, and per staff
        // its lines and the leading clef, key and time signature. Glyphs are <use> references into
        // the original's <defs>, which are not cloned and resolve within the document.
        const chain = [];
        for (let el = system; el && el !== svg; el = el.parentElement) chain.unshift(el);
        const root = svg.cloneNode(false);
        let shell = root;
        for (const el of chain) shell = shell.appendChild(el.cloneNode(false));

        for (const child of system.children) {
            if (child.matches('path, .grpSym, .label, .labelAbbr')) shell.appendChild(child.cloneNode(true));
        }
        const measureClone = shell.appendChild(firstMeasure.cloneNode(false));
        for (const staff of firstMeasure.querySelectorAll(':scope > .staff')) {
            const staffClone = measureClone.appendChild(staff.cloneNode(false));
            for (const child of staff.children) {
                if (child.matches('path')) {
                    staffClone.appendChild(child.cloneNode(true));
                } else if (child.matches('.clef, .keySig, .meterSig')) {
                    const rect = child.getBoundingClientRect();
                    if (rect.right > firstEventLeft + 1) continue;
                    right = Math.max(right, rect.right - svgRect.left);
                    staffClone.appendChild(child.cloneNode(true));
                }
            }
        }
        if (!right) return;

        // Duplicate ids would only get in the way of lookups in the original. The root keeps its id:
        // verovio's <style> rules are scoped to it, so the clone is drawn by the original's styles.
        for (const el of root.querySelectorAll('[id]')) el.removeAttribute('id');
        target.appendChild(root);
        style.width = `${Math.ceil(right + PADDING)}px`;
        style.height = `calc(${svgRect.height}px + ${bottomLabelSpace()})`;
        style.backgroundColor = backgroundBehind(wrapperElem.value);
    }

    function containsPoint(x, y) {
        const rect = elem.value?.getBoundingClientRect();
        return visible.value && !!rect?.width && x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
    }

    return { style, fadeStyle, visible, update, onScroll, containsPoint };
}

const {
    style: stickySystemStartStyle,
    fadeStyle: stickySystemStartFadeStyle,
    visible: stickySystemStartVisible,
    update: updateStickySystemStart,
    onScroll,
    containsPoint: stickySystemStartContainsPoint,
} = useStickySystemStart({ scoreContainer, wrapperElem, horizontal: () => props.horizontal, bottomLabelSpace: () => bottomLabelSpace.value });

// In the horizontal view, while the score goes on to the right, its right edge fades out to the
// background behind it (see .continuation), and a custos on each staff at the edge tells that it
// continues, as at the end of a line in a print.
function useContinuation({ wrapperElem, scoreContainer, horizontal }) {
    const continues = ref(false);
    const style = reactive({ '--continuation-height': '0px', '--continuation-background': 'transparent', '--custos-width': '0px' });
    // The bottom line and the height of each staff, in pixels, to set a custos of Bravura Text on.
    const custodes = ref([]);

    function update() {
        const wrapper = wrapperElem.value;
        continues.value = horizontal() && !!wrapper && wrapper.scrollLeft + wrapper.clientWidth < wrapper.scrollWidth - 1;
        if (!continues.value) return;
        style['--continuation-height'] = `${wrapper.clientHeight}px`;
        style['--continuation-background'] = backgroundBehind(wrapper);
        const staffs = scoreContainer.value?.querySelectorAll('g.measure:not(.bounding-box) > g.staff:not(.bounding-box)') ?? [];
        const firstMeasure = staffs[0]?.parentElement;
        const top = wrapper.getBoundingClientRect().top;
        custodes.value = [...staffs].filter((staff) => staff.parentElement === firstMeasure).map((staff) => {
            const lines = [...staff.querySelectorAll(':scope > path')].map((line) => line.getBoundingClientRect());
            const bottom = Math.max(...lines.map((line) => line.bottom));
            return { y: bottom - top, size: bottom - Math.min(...lines.map((line) => line.top)) };
        });
        // A custos is about half as wide as its staff is high; the fade is opaque from just before it.
        style['--custos-width'] = `${Math.max(0, ...custodes.value.map(({ size }) => size)) * 0.52 + 2}px`;
    }

    useResizeObserver(wrapperElem, update);

    return { continues, style, custodes, update };
}

const { continues, style: continuationStyle, custodes, update: updateContinuation } = useContinuation({ wrapperElem, scoreContainer, horizontal: () => props.horizontal });

// How far from a notehead or a rest, in pixels, a click still counts as a click on it.
const NOTE_CLICK_PADDING = 10;

function noteAtPoint(x: number, y: number) {
    let nearest: Element | null = null;
    let nearestDistance = Infinity;
    for (const note of scoreContainer.value?.querySelectorAll('g.note:not(.bounding-box), g.rest:not(.bounding-box), g.mRest:not(.bounding-box)') ?? []) {
        const rect = (note.querySelector('.notehead') ?? note).getBoundingClientRect();
        const dx = Math.max(rect.left - x, 0, x - rect.right);
        const dy = Math.max(rect.top - y, 0, y - rect.bottom);
        if (dx > NOTE_CLICK_PADDING || dy > NOTE_CLICK_PADDING) continue;
        const distance = Math.hypot(rect.left + rect.width / 2 - x, rect.top + rect.height / 2 - y);
        if (distance < nearestDistance) {
            nearest = note;
            nearestDistance = distance;
        }
    }
    return nearest;
}

// Listens on the wrapper rather than on the notes, so a click on a highlight marker above a
// note reaches it too.
function onClick(event: MouseEvent) {
    // The system start covers the scrolled score, so a click on it is not a click on a note below.
    if (stickySystemStartContainsPoint(event.clientX, event.clientY)) return;
    const note = noteAtPoint(event.clientX, event.clientY);
    const parsed = note && lineAndVoiceOf(note.id);
    if (parsed) {
        emit('noteClick', { id: note.id, line: parsed.line, voice: voiceInScore(voiceOfField(scoreContainer.value, parsed.voice), props.filters), altKey: event.altKey });
        return;
    }
    const held = props.clickableHeldNotes ? heldNoteAtPoint(event.clientX, event.clientY) : null;
    if (held) emit('noteClick', { ...held, voice: voiceInScore(held.voice, props.filters), held: true, altKey: event.altKey });
}

// The note a voice holds at the height of a click, on the line of the note another voice attacks
// right above or below it in the same system.
function heldNoteAtPoint(x: number, y: number) {
    const container = scoreContainer.value;
    const system = Array.from(container?.querySelectorAll('g.system') ?? []).find((elem) => {
        const rect = elem.getBoundingClientRect();
        return rect.top <= y && y <= rect.bottom;
    });
    if (!container || !system) return null;
    let line: number | null = null;
    let nearestDx = NOTE_CLICK_PADDING;
    for (const note of system.querySelectorAll('g.note:not(.bounding-box)')) {
        const rect = (note.querySelector('.notehead') ?? note).getBoundingClientRect();
        const dx = Math.max(rect.left - x, 0, x - rect.right);
        if (dx <= nearestDx) {
            line = lineAndVoiceOf(note.id)?.line ?? line;
            nearestDx = dx;
        }
    }
    if (line === null) return null;
    let nearest = null;
    let nearestDy = NOTE_CLICK_PADDING;
    for (let voice = 1; voice <= 4; voice++) {
        const field = fieldOfVoice(container, voice);
        const sounding = soundingNoteElem(container, line, field);
        if (!sounding || lineAndVoiceOf(sounding.id)?.line === line || !system.contains(sounding)) continue;
        const rect = (sounding.querySelector('.notehead') ?? sounding).getBoundingClientRect();
        const dy = Math.max(rect.top - y, 0, y - rect.bottom);
        if (dy <= nearestDy) {
            nearest = { id: sounding.id, line, voice };
            nearestDy = dy;
        }
    }
    return nearest;
}

// In the horizontal view, the note of the line is scrolled to once it nears the right edge or is
// out of view, and as far as it goes: to right after the system start and its fade. Otherwise the
// page is scrolled once the line moves on to a system that is cut off, into the upper quarter;
// within a system the view is left alone, so the reader can scroll away.
let scrolledToSystem: Element | null = null;

async function scrollToLineNumber(line: number) {
    const selector = `g[id^="note-L${line}F"]`;
    const note = scoreContainer.value?.querySelector(selector);
    if (!note) return;
    if (props.horizontal) {
        if (!wrapperElem.value) return;
        const rect = note.getBoundingClientRect();
        const wrapperRect = wrapperElem.value.getBoundingClientRect();
        const left = (parseFloat(stickySystemStartStyle.width) || 0) + STICKY_FADE_WIDTH + 4;
        if (rect.left >= wrapperRect.left + left && rect.right <= wrapperRect.right - 24) return;
        await scrollElementIntoView(selector, scoreContainer.value, wrapperElem.value, true, left / wrapperElem.value.clientWidth);
    } else {
        const system = note.closest('g.system') ?? note;
        if (system === scrolledToSystem) return;
        scrolledToSystem = system;
        const rect = system.getBoundingClientRect();
        if (rect.top >= 0 && rect.bottom <= window.innerHeight) return;
        window.scrollBy({ top: rect.top - Math.min(window.innerHeight / 4, Math.max(window.innerHeight - rect.height, 0)), behavior: 'smooth' });
    }
}

watch(() => props.scrollToLine, (line) => {
    if (line) scrollToLineNumber(line);
    else scrolledToSystem = null;
});

// The line of the first mark: the earliest of the first group that has any, sections before notes.
const firstMarkedLine = computed(() => {
    const sectionLines = resolvedSections.value.map(({ items }) => items.map(({ startLine }) => startLine));
    const noteLines = resolvedNotes.value.map(({ items }) => items.map((id) => lineAndVoiceOf(`note-${id}`).line));
    const lines = [...sectionLines, ...noteLines].find((groupLines) => groupLines.length);
    return lines ? Math.min(...lines) : null;
});

async function onScoreIsReady() {
    if (props.scrollToLine) return scrollToLineNumber(props.scrollToLine);
    if (!props.scrollToFirstSection) return;
    if (!firstMarkedLine.value) return;
    if (!scoreContainer.value || !wrapperElem.value) return;

    const selector = `g[id^="note-L${firstMarkedLine.value}"]`;

    await scrollElementIntoView(selector, scoreContainer.value, wrapperElem.value, true);
}

function updateMarkerWidth() {
    if (props.horizontal && scoreContainer.value && markerContainer.value) {
        const width = scoreContainer.value.querySelector('svg')?.getAttribute('width');
        if (width) {
            markerContainerStyle.width = width;
        }
        const height = scoreContainer.value.querySelector('svg')?.getAttribute('height');
        if (height) {
            markerContainerStyle.height = height;
        }
    }
    if (!props.horizontal) {
        markerContainerStyle.width = undefined;
        markerContainerStyle.height = undefined;
    }
}

// Verovio lays the score out again for the other view, which is scrolled like a loaded score then.
let scrollsAfterRedraw = false;
watch(() => props.horizontal, () => {
    scrollsAfterRedraw = true;
});

async function redrawMarkers() {
    scoreKey.value = Date.now();
    await nextTick();
    updateMarkerWidth();
    updateStickySystemStart();
    updateContinuation();
    if (scrollsAfterRedraw) {
        scrollsAfterRedraw = false;
        onScoreIsReady();
    }
}

// The markers are measured on screen, so an animation that moves or scales the score, like a modal
// opening, leaves them out of place until it ends.
useEventListener(document, ['animationend', 'transitionend'], (event) => {
    if (event.target instanceof Element && wrapperElem.value && event.target.contains(wrapperElem.value)) redrawMarkers();
});

const mutationObserver = ref<MutationObserver | null>(null);

function setupMutationObserver() {
    if (mutationObserver.value) {
        mutationObserver.value.disconnect();
    }
    mutationObserver.value = new MutationObserver(redrawMarkers);
    if (scoreContainer.value) {
        mutationObserver.value.observe(scoreContainer.value, {
            // attributes: true,
            childList: true,
            subtree: true,
        });
    }
}

watch(() => props.scoreData, (data) => {
    if (data) setScore(data, scoreFilters.value);
});

onMounted(async () => {
    if (props.scoreData) setScore(props.scoreData, scoreFilters.value);
    else loadScore(props.scoreUrl, scoreFilters.value);
    await nextTick();
    updateMarkerWidth();
    updateStickySystemStart();
    setupMutationObserver();
});
</script>

<template>
    <div class="relative" :class="[horizontal && 'overflow-x-auto', clickableNotes && '[&_g.note]:cursor-pointer [&_g.rest]:cursor-pointer [&_g.mRest]:cursor-pointer']" ref="wrapperElem" @click="onClick" @scroll.passive="onScroll(); updateContinuation()">
        <div class="relative" :class="horizontal && 'w-max min-w-full'" :style="{ paddingBottom: bottomLabelSpace }">
            <div v-if="horizontal" class="sticky left-0 z-40 h-0" :style="{ width: stickySystemStartStyle.width }">
                <div ref="stickySystemStartElem" class="overflow-hidden transition-opacity duration-150" :class="!stickySystemStartVisible && 'opacity-0'" :style="stickySystemStartStyle" />
                <div class="absolute top-0 pointer-events-none transition-opacity duration-150" :style="stickySystemStartFadeStyle" />
            </div>
            <div v-if="continues" class="continuation" :style="continuationStyle">
                <svg class="custodes">
                    <text v-for="(custos, index) in custodes" :key="index" class="custos" x="0" :y="custos.y" :font-size="custos.size">&#xEA02;</text>
                </svg>
            </div>
            <div class="absolute h-full top-0 left-0 overflow-x-clip" :class="!horizontal && 'w-full'" ref="markerContainer" :key="scoreKey" :style="markerContainerStyle">
                <template v-if="scoreContainer">
                    <template v-for="(noteGroup, groupIndex) in resolvedNotes" :key="groupIndex">
                        <HighlightedNote v-for="noteId in noteGroup.items" :key="`${noteId}-${noteGroup.color}-${noteGroup.borderColor}`" :note-id="noteId" :color="noteGroup.color" :border-color="noteGroup.borderColor" :focus="noteGroup.focus" :container="scoreContainer" />
                    </template>
                    <template v-for="(sectionGroup, groupIndex) in resolvedSections" :key="groupIndex">
                        <HighlightedSection v-for="section in sectionGroup.items" :key="`${section.startLine}-${section.endLine}-${section.voice}-${section.type}-${section.verse}-${section.label?.value}-${sectionGroup.color}-${sectionGroup.outline}-${sectionGroup.fitBoundingBox}-${sectionGroup.noteheads}-${gapsKey(section)}`" :start-line="section.startLine" :end-line="section.endLine" :gaps="section.gaps" :label="section.label" :voice="section.voice" :type="section.type" :verse="section.verse" :color="sectionGroup.color" :outline="sectionGroup.outline" :fit-bounding-box="sectionGroup.fitBoundingBox" :noteheads="sectionGroup.noteheads" :container="scoreContainer" />
                        <template v-for="section in sectionGroup.items" :key="`linked-${section.startLine}-${section.endLine}-${section.voice}`">
                            <HighlightedSection v-for="linked in section.linkedSections" :key="`${linked.startLine}-${linked.endLine}-${linked.voice}-${linked.type}-${linked.verse}-${sectionGroup.color}-${sectionGroup.fitBoundingBox}-${gapsKey(linked)}`" :start-line="linked.startLine" :end-line="linked.endLine" :gaps="linked.gaps" :voice="linked.voice" :type="linked.type" :verse="linked.verse" :color="sectionGroup.color" :outline="true" :fit-bounding-box="sectionGroup.fitBoundingBox" :container="scoreContainer" />
                        </template>
                    </template>
                    <template v-for="(connectionGroup, groupIndex) in connections" :key="`connection-${groupIndex}`">
                        <HighlightedConnection v-for="(connection, index) in connectionGroup.items" :key="`${index}-${connection.from.line}F${connection.from.voice}-${connection.to.line}F${connection.to.voice}-${connectionGroup.color}`" :from="connection.from" :to="connection.to" :color="connectionGroup.color" :width="connectionGroup.width" :container="scoreContainer" />
                    </template>
                    <template v-for="(lineGroup, groupIndex) in resolvedLines" :key="groupIndex">
                        <HighlightedSection v-for="line in lineGroup.items" :key="`${line.lineNumber}-${line.label?.value}-${lineGroup.color}`" :start-line="line.lineNumber" :end-line="line.lineNumber" :label="line.label" :color="lineGroup.color" :container="scoreContainer" />
                    </template>
                    <slot name="markers" :container="scoreContainer" />
                </template>
            </div>
            <div ref="scoreContainer" class="verovio-canvas-container">
                <VerovioCanvas v-if="verovioCanvasAttrs.data" ref="verovioCanvas" v-bind="{ ...$attrs, ...verovioCanvasAttrs }" @score-is-ready="onScoreIsReady" @score-loaded="emit('scoreLoaded', $event)" />
            </div>
            <div class="pointer-events-none absolute h-full top-0 left-0 overflow-x-clip" :class="!horizontal && 'w-full'" :key="`chips-${scoreKey}`" :style="markerContainerStyle">
                <template v-if="scoreContainer">
                    <template v-for="(noteGroup, groupIndex) in resolvedNotes" :key="groupIndex">
                        <template v-if="noteGroup.chips?.length">
                            <HighlightedNote v-for="noteId in noteGroup.items" :key="`${noteId}-${JSON.stringify(noteGroup.chips)}`" :note-id="noteId" color="transparent" :chips="noteGroup.chips" :container="scoreContainer" />
                        </template>
                    </template>
                </template>
            </div>
        </div>
    </div>
</template>

<style scoped>
:deep(.verovio-canvas-horizontal) {
    overflow-y: visible;
}

/* At the right edge of the view while the score scrolls, as high as the score, see useContinuation.
   The fade is opaque under the custos, so no note shows behind it. */
.continuation {
    --continuation-width: 3.5rem;
    position: sticky;
    left: calc(100% - var(--continuation-width));
    z-index: 40;
    width: var(--continuation-width);
    height: 0;
    pointer-events: none;
}

.continuation::before {
    content: '';
    position: absolute;
    inset: 0 0 auto;
    height: var(--continuation-height);
    background-image: linear-gradient(to right, transparent, var(--continuation-background) calc(100% - var(--custos-width)));
}

.custodes {
    position: absolute;
    top: 0;
    right: 0;
    width: 1px;
    height: var(--continuation-height);
    overflow: visible;
}

.custos {
    font-family: 'Bravura Custos';
    text-anchor: end;
    fill: black;
    fill-opacity: 0.75;
}
</style>
