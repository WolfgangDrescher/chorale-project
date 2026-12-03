---
title: Lässt sich unter eine 3–2–1-Kadenz im Cantus firmus der Bass 4–5–1 setzen?
answer: "Die 3. Skalenstufe im Cantus firmus bildet dabei über der 4. Bassstufe eine Septime. Bach nutzt die Wendung selten und führt die Septime fast immer als Durchgang oder Syncopatio ein."
verdict: yes
date: 2026-11-16
tags: [Kadenz, Außenstimmen, Dissonanz]
stat:
    value: "25"
    label: Kadenzen
    chorales: "19"
    query: seventh
queries:
    - id: seventh
      title: 3–2–1 im Cantus firmus über 4–5–1 im Bass
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "7" },
                        { "mint": ["+M2", "+m2"], "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: passing-quarter
      title: Septime als Durchgang in Vierteln
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "7" },
                        { "mint": ["+M2", "+m2"], "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                { "mint": "-2", "duration": "4" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: passing-eighth
      title: Septime als Durchgang in Achteln
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "7" },
                        { "mint": ["+M2", "+m2"], "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                {
                                    "!mint": ["-2", "P1"],
                                    "duration": "4"
                                },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        },
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "-2" }
                            ],
                            "metweightSkipUnclassified": false,
                            "simultaneousAlignment": "start"
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: syncopation
      title: Septime als Syncopatio
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "7" },
                        { "mint": ["+M2", "+m2"], "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*", "duration": "2" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ],
                            "durationAllowSplitNotes": true
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: leap
      title: Septime angesprungen
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "7" },
                        { "mint": ["+M2", "+m2"], "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                { "!mint": "P1", "duration": "4" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        },
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "!mint": ["-2", "+2"] }
                            ],
                            "metweightSkipUnclassified": false,
                            "simultaneousAlignment": "start"
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: step-below
      title: Septime schrittweise von unten
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "7" },
                        { "mint": ["+M2", "+m2"], "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                { "!mint": "P1", "duration": "4" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        },
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "+2" }
                            ],
                            "metweightSkipUnclassified": false,
                            "simultaneousAlignment": "start"
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: seventh-major
      title: Große Septime in Dur
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "M7" },
                        { "mint": "+M2", "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: seventh-minor
      title: Kleine Septime in Moll
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "m7" },
                        { "mint": "+M2", "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
    - id: diminished-seventh
      title: Verminderte Septime über ♯4
      query: |
                {
                    "feature": "mint",
                    "voices": "bass",
                    "pattern": [
                        { "mint": "*", "duration": "4", "hint-14": "7" },
                        { "mint": "+m2", "duration": "4" },
                        { "mint": "-P5", "fermata": true }
                    ],
                    "simultaneousWith": [
                        {
                            "feature": "mint",
                            "voices": "soprano",
                            "pattern": [
                                { "mint": "*" },
                                { "mint": "-2" },
                                { "mint": "-2", "fermata": true }
                            ]
                        }
                    ],
                    "mintAllowIntervalComplementation": "5",
                    "hintReduceCompound": true,
                    "metweightSkipUnclassified": true,
                    "simultaneousAlignment": "end"
                }
---

Steht in der Kadenz im Cantus firmus :deg{v="3 2 1" upper} und im
Bass :deg{v="4 5 1" bass} oder :deg{v="4+ 5 1" bass}, entsteht über
der :deg{v="4" bass} bzw. :deg{v="4+" bass} eine Septime zwischen den
Außenstimmen. Die eigentliche Frage ist, ob diese Septime
satztechnisch vertretbar ist. Bach zeigt: ja, wenn sie gut eingeführt wird.

Gezählt sind die Kadenzen, in denen der Bass in Vierteln in die Fermate geht.
Verzierungen auf Zwischenschlägen werden dabei ignoriert.

## Behandlung der Septime

| Behandlung | Anz. Kadenzen | Query |
|---|---|---|
| Durchgang in Vierteln | 12 | :query-ref{show-title id="passing-quarter"} |
| Durchgang in Achteln | 1 | :query-ref{show-title id="passing-eighth"} |
| Syncopatio | 9 | :query-ref{show-title id="syncopation"} |
| Sprung | 2 | :query-ref{show-title id="leap"} |
| Schritt von unten | 1 | :query-ref{show-title id="step-below"} |

### Durchgang

Meist erreicht der Sopran die Septime im Durchgang von der :deg{v="4" upper}
her. Oft löst sich die :fb{v="7"} aber bereits in der nächsten Achtel in eine
:fb{v="6"} auf, wodurch eine Anticipatio der :deg{v="2" upper} über der
:deg{v="4" bass} entsteht. Nur in
:chorale{id="chor083" highlight-query="passing-eighth"}, T. 14, wird die Septime
nicht über einen Durchgang in Vierteln erreicht, sondern über einen in Achteln:
Die :deg{v="4" upper} davor ist eine Achtel auf dem Zwischenschlag.

::score-examples
:::score-example{chorale-id="chor017" highlight-query="passing-quarter" measures="3-4"}
:::
:::score-example{chorale-id="chor297" highlight-query="passing-quarter" measures="1-2"}
:::
:::score-example{chorale-id="chor083" highlight-query="passing-eighth" measures="13-14"}
:::
::

### Syncopatio

Ebenso oft ist die Septime vorbereitet. Die :deg{v="3" upper} klingt schon über
dem Basston davor als Konsonanz, gehalten oder neu angeschlagen, und erst der
Schritt des Basses zur :deg{v="4" bass} bzw. :deg{v="4+" bass} macht sie zur
Septime. In :chorale{id="chor013" highlight-query="syncopation"}, T. 6, und
:chorale{id="chor341" highlight-query="syncopation"}, T. 8, ist im Cantus firmus
vor dem neuen Anschlag eine untere Wechselnote eingeschoben. Die drei gehaltenen
Fälle stehen im 3/4-Takt, die Septime fällt dort auf die zweite Zählzeit.

::score-examples
:::score-example{chorale-id="chor047" highlight-query="syncopation" measures="9-10"}
:::
:::score-example{chorale-id="chor203" highlight-query="syncopation" measures="6-7"}
:::
::

### Sprung

Frei angesprungen wird die Septime nur zweimal: In
:chorale{id="chor292" highlight-query="leap"}, T. 2, springt der Sopran eine
Terz abwärts in sie hinein, in :chorale{id="chor321" highlight-query="leap"},
T. 2, eine Terz aufwärts in die verminderte Septime über :deg{v="4+" bass}. In
:chorale{id="chor146" highlight-query="step-below"}, T. 9, erreicht er die
verminderte Septime schrittweise von unten.

::score-examples
:::score-example{chorale-id="chor292" highlight-query="leap" measures="1-2"}
:::
:::score-example{chorale-id="chor321" highlight-query="leap" measures="1-2"}
:::
::

## Große, kleine und verminderte Septime

| Bassstufe | Septime | Anz. Kadenzen | Query |
|---|---|---|---|
| :deg{v="4" bass} in Dur | groß | 13 | :query-ref{show-title id="seventh-major"} |
| :deg{v="4" bass} in Moll | klein | 7 | :query-ref{show-title id="seventh-minor"} |
| :deg{v="4+" bass} | vermindert | 5 | :query-ref{show-title id="diminished-seventh"} |

In Dur bildet die 3. Skalenstufe über der 4. Bassstufe eine große Septime, in
Moll eine kleine.

Geht der Bass :deg{v="4+ 5 1" bass}, ist die Septime über :deg{v="4+" bass}
immer vermindert, die Wendung steht also nur in Moll.

::score-example{chorale-id="chor047" highlight-query="diminished-seventh" measures="11-12"}
::
