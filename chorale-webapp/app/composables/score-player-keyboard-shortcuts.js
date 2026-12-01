// What takes the space bar itself: a text field, the editor of a query, a button but a tab, a slider.
const TAKES_SPACE = 'input, textarea, select, button:not([role="tab"]), a[href], [contenteditable], [role="slider"], [role="button"], .monaco-editor';

// The fallbacks of the mounted components. The last mounted one that has a player wins: a drawer
// over the page, the open tab of a page that keeps its tabs mounted.
const fallbacks = [];

function fallbackPlayer() {
    for (const getFallback of fallbacks.toReversed()) {
        const player = getFallback();
        if (player) return player;
    }
    return null;
}

function onSpace(event) {
    if (event.key !== ' ' || document.activeElement?.closest(TAKES_SPACE)) return;
    event.preventDefault();
    toggleCurrentScorePlayer(fallbackPlayer());
}

// The space bar plays and pauses the player used last, or else the player getFallback returns.
export function useScorePlayerKeyboardShortcuts(getFallback) {
    if (import.meta.server) return;
    if (!fallbacks.length) window.addEventListener('keydown', onSpace);
    fallbacks.push(getFallback);
    onScopeDispose(() => {
        fallbacks.splice(fallbacks.indexOf(getFallback), 1);
        if (!fallbacks.length) window.removeEventListener('keydown', onSpace);
    });
}
