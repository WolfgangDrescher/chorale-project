// What annotations/bach-modulations.json annotates the key of the cantus firmus at, in place of a
// position.
export const CANTUS_FIRMUS_POSITION = 'cf';

// "measure/beat", the part of a beat as a fraction: "5/2+1/2".
export const MODULATION_POSITION_PATTERN = /^\d+\/\d+(\+\d+\/\d+)?$/;

// A key as the annotations write it ("G", "e", "B-", "g:dor"), or "?" for an undefined one.
export const MODULATION_KEY_PATTERN = /^(\?|[A-Ga-g][#-]*(:(ion|dor|phr|lyd|mix|aeo|loc))?)$/;
