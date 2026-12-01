// The Humdrum filters the score can be shown through, by the name of the option that
// toggles them. A filter with a higher priority is applied first, so the score is
// transposed and its voices are extracted before the remaining spines are analyzed. The
// command of an option with a value (not true or false) is made from the state. The downloads
// of a chorale take some of them over, see chorale-export.js.
export const CHORALE_HUMDRUM_FILTERS = {
    transposeKey: { command: (state) => `transpose -k ${state.transposeKey}`, priority: 3 },
    showMeter: { command: 'meter -f' },
    satb2gs: { command: 'satb2gs', priority: 1 },
    oldClefs: {
        command: 'shed -s 2 -e "s/^clef.*/clefC4/I" | shed -s 3 -e "s/^clef.*/clefC3/I" | shed -s 4 -e "s/^clef.*/clefC1/I"',
        priority: 4,
    },
    intervallsatz: { command: 'fb -icatm', priority: -1 },
    extendedFiguredbass: { command: 'fb -acon3' },
    bassScaleDegree: { command: 'deg --circle -k 1' },
    scaleDegree: { command: 'deg --circle' },
    dissonant: { command: 'dissonant' },
    // -k counts only **kern spines, so $ is the soprano and not its **text.
    hideMiddleVoices: { command: 'extract -k 1,$', priority: 2 },
    extractCantusFirmus: { command: 'extract -k $', priority: 2 },
    hideNonCantusFirmusVoices: {
        command: 'shed -s 1-3 -e "s/.*/$0yy/D s/.*//L s/^[^I].*//I"',
        priority: 2,
    },
};
