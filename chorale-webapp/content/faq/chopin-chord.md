---
title: Wie häufig ist der Chopin-Akkord?
answer: "Sehr selten: Nur neunmal steht über der 5. Bassstufe eine Dominante mit Sexte und Septime. Sie wird nie als Akkord angeschlagen, sondern entsteht über dem liegenden Bass aus einer Durchgangsseptime oder einer Verzierung der Melodie. Dreimal folgt ein Trugschluss."
date: 2026-12-02
tags: [Dominante, Dissonanz, Diminution]
stat:
    value: "9"
    label: Chopin-Akkorde
    chorales: "9"
    query: chopin-chord
    confirm:
        - query: chopin-chord
          matches: "9"
        - query: wrong-voicing
          matches: "1"
        - query: major
          matches: "3"
        - query: minor
          matches: "6"
        - query: struck-with-bass
          matches: "0"
        - query: sixth-in-soprano
          matches: "8"
        - query: sixth-held
          matches: "4"
        - query: sixth-leaps
          matches: "5"
        - query: sixth-stays
          matches: "3"
        - query: sixth-sustained
          matches: "1"
        - query: sixth-passes
          matches: "0"
        - query: evaded-cadence
          matches: "5"
        - query: deceptive
          matches: "3"
        - query: other-bass-degree
          matches: "1"
queries:
    - id: chopin-chord
      title: Chopin-Akkord über der 5. Bassstufe
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            }
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: wrong-voicing
      title: Sexte und Septime als None statt als Septime
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "hint-**": "2",
                            "@1": {
                                "deg": "5"
                            }
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: major
      title: Mit großer Sexte in Dur
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 M6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            }
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: minor
      title: Mit kleiner Sexte in Moll
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 m6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            }
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: struck-with-bass
      title: "Gegenprobe: mit dem Basston angeschlagen (keine Treffer)"
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5",
                                "attack": true
                            }
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: sixth-in-soprano
      title: Sexte im Sopran
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            },
                            "hint-14": "6"
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: sixth-held
      title: Sexte im Sopran klingt schon, wenn die Septime hinzukommt
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            },
                            "hint-14": "6",
                            "sustain": true
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: sixth-leaps
      title: Sexte springt in den Grundton
      query: |
                {
                    "feature": "fb",
                    "voices": "234",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            },
                            "hint-1": "6"
                        },
                        {
                            "repeat": "*",
                            "@1": {
                                "sustain": true
                            }
                        },
                        {
                            "@1": {
                                "attack": true
                            },
                            "deg": "1",
                            "mint": "-3"
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: sixth-stays
      title: Sexte bleibt liegen und wird neu angeschlagen
      query: |
                {
                    "feature": "fb",
                    "voices": "234",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            },
                            "hint-1": "6"
                        },
                        {
                            "repeat": "*",
                            "@1": {
                                "sustain": true
                            }
                        },
                        {
                            "@1": {
                                "attack": true
                            },
                            "mint": "P1"
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: sixth-sustained
      title: Sexte bleibt gehalten liegen
      query: |
                {
                    "feature": "fb",
                    "voices": "234",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            },
                            "hint-1": "6"
                        },
                        {
                            "repeat": "*",
                            "@1": {
                                "sustain": true
                            }
                        },
                        {
                            "@1": {
                                "attack": true
                            },
                            "sustain": true
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: sixth-passes
      title: "Gegenprobe: Sexte geht schrittweise weiter (keine Treffer)"
      query: |
                {
                    "feature": "fb",
                    "voices": "234",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            },
                            "hint-1": "6"
                        },
                        {
                            "repeat": "*",
                            "@1": {
                                "sustain": true
                            }
                        },
                        {
                            "@1": {
                                "attack": true
                            },
                            "mint": "2"
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: evaded-cadence
      title: "Kadenzflucht: Der Bass löst sich nicht in die 1. Stufe auf"
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            }
                        },
                        {
                            "repeat": "*",
                            "@1": {
                                "sustain": true
                            }
                        },
                        {
                            "@1": {
                                "attack": true,
                                "!deg": "1"
                            }
                        }
                    ],
                    "hintReduceCompound": true
                }
    - id: deceptive
      title: Trugschluss in die 6. Bassstufe
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "deg": "5"
                            }
                        },
                        {
                            "fb": "5 3",
                            "@1": {
                                "deg": "6",
                                "attack": true
                            }
                        }
                    ],
                    "fbCompareExactChord": true,
                    "hintReduceCompound": true
                }
    - id: other-bass-degree
      title: Chopin-Akkord nicht über der 5. Bassstufe
      query: |
                {
                    "feature": "fb",
                    "voices": "soprano",
                    "pattern": [
                        {
                            "fb": "m7 6 M3",
                            "!hint-**": "2",
                            "@1": {
                                "!deg": "5"
                            }
                        }
                    ],
                    "hintReduceCompound": true
                }
---

Als Chopin-Akkord gilt der Dominantseptakkord, in dem die Sexte die Quinte
ersetzt: über der :deg{v="5" bass} klingen große Terz, Sexte und kleine Septime
(:fb{v="7 6 3"}). Die Sexte ist die :deg{v="3"} der Tonart und liegt meist im
Sopran.

Zum Akkord gehört sein Voicing: Die Sexte liegt über der Septime, beide sind
eine Septime voneinander entfernt und nie als Sekunde nebeneinander. Die Queries
verlangen das mit. Nur in
:chorale{id="chor116" highlight-query="wrong-voicing"}, T. 30, ist der Klang
anders gesetzt (:query-ref{show-title id="wrong-voicing"}) und deshalb hier
nicht mitgezählt.

Drei Stellen zeigen den Klang exemplarisch: in
:chorale{id="chor244" highlight-query="chopin-chord"}, T. 4, in Moll mit der
Sexte als Sechzehntel, in :chorale{id="chor280" highlight-query="chopin-chord"},
T. 4, in Dur als Achtel und in
:chorale{id="chor142" highlight-query="chopin-chord"}, T. 6, in Moll als
Viertel.

::score-examples
:::score-example{chorale-id="chor244" highlight-query="chopin-chord" measures="4"}
:::
:::score-example{chorale-id="chor280" highlight-query="chopin-chord" measures="4"}
:::
:::score-example{chorale-id="chor142" highlight-query="chopin-chord" measures="6"}
:::
::

In keinem der neun Fälle wird der Klang mit dem Basston angeschlagen
(:query-ref{show-title id="struck-with-bass"}). Siebenmal entsteht er, wenn eine
Mittelstimme über dem liegenden Bass im Durchgang die Septime erreicht. In
:chorale{id="chor209" highlight-query="chopin-chord"}, T. 11, und
:chorale{id="chor234" highlight-query="chopin-chord"}, T. 26, ist der Septakkord
schon angeschlagen, und der Sopran bringt die Sexte als Verzierung nach.

::score-examples
:::score-example{chorale-id="chor209" highlight-query="chopin-chord" measures="11-12"}
:::
:::score-example{chorale-id="chor234" highlight-query="chopin-chord" measures="26"}
:::
::

## Dur und Moll

| Tongeschlecht | Sexte | Anz. Klänge | Query |
|---|---|---|---|
| Dur | groß | 3 | :query-ref{show-title id="major"} |
| Moll | klein | 6 | :query-ref{show-title id="minor"} |

## Die Sexte im Cantus firmus

Fast immer liegt die Sexte im Cantus firmus
(:query-ref{show-title id="sixth-in-soprano"}), nur in
:chorale{id="chor338" highlight-query="chopin-chord"}, T. 1, im Alt. Im Sopran
ist sie viermal ein Melodieton, der schon klingt, wenn die Septime hinzukommt
(:query-ref{show-title id="sixth-held"}): Der Akkord entsteht unter der
:deg{v="3" upper} der Melodie. In Moll klingt dabei mit dem Leitton zuerst ein
übermäßiger Dreiklang (:chorale{id="chor142" highlight-query="chopin-chord"},
T. 6). In Dur ist der Klang mit der großen Sexte milder
(:chorale{id="chor063" highlight-query="chopin-chord"}, T. 9).

Viermal ist die Sexte eine Verzierung auf einer unbetonten Achtel oder
Sechzehntel: dreimal eine abspringende Nebennote, in
:chorale{id="chor209" highlight-query="chopin-chord"}, T. 11, eine Antizipation
des Schlusstons.

## Weiterführung der Sexte

| Sexte | Anz. Klänge | Query |
|---|---|---|
| springt in den Grundton | 5 | :query-ref{show-title id="sixth-leaps"} |
| bleibt liegen, neu angeschlagen | 3 | :query-ref{show-title id="sixth-stays"} |
| bleibt liegen, gehalten | 1 | :query-ref{show-title id="sixth-sustained"} |
| geht schrittweise weiter | 0 | :query-ref{show-title id="sixth-passes"} |

Die Queries zeigen, wie die Sexte weitergeführt wird, sobald der Bass seinen
nächsten Ton anschlägt. Ein Durchgang ist sie nie: Sie wird immer mit einem
Schritt von unten erreicht und geht in keinem Fall schrittweise weiter. Bleibt
sie liegen, wird sie Terz der :deg{v="1" bass}, über einem Trugschluss Quinte
der :deg{v="6" bass}.

## Kadenzflucht

Als Kadenzflucht zählt jede Stelle, an der sich der Bass nach dem Chopin-Akkord
nicht in die :deg{v="1" bass} auflöst
(:query-ref{show-title id="evaded-cadence"}). Das trifft auf fünf der neun Fälle
zu. Die vier anderen lösen sich in eine Fermate auf.

Dreimal ist es ein Trugschluss: Der Bass steigt zur :deg{v="6" bass} und trägt
dort einen Grundakkord (:query-ref{show-title id="deceptive"}).

::score-examples
:::score-example{chorale-id="chor338" highlight-query="chopin-chord" measures="1-2"}
:::
:::score-example{chorale-id="chor252" highlight-query="chopin-chord" measures="19-20"}
:::
:::score-example{chorale-id="chor063" highlight-query="chopin-chord" measures="9-10"}
:::
:::score-example{chorale-id="chor133" highlight-query="chopin-chord" measures="9-10"}
:::
::

## Über anderen Bassstufen

Ein weiterer Klang steht nicht über der :deg{v="5" bass}
(:query-ref{show-title id="other-bass-degree"}).
:chorale{id="chor321" highlight-query="other-bass-degree"}, T. 9, steht in einer
*Monte*-artigen Sequenz und ist deshalb in Es-Dur annotiert, der Bass geht dort
von der :deg{v="7" bass} in die :deg{v="1" bass}. Man kann die Stelle auch als
:deg{v="5 6" bass} in g-Moll verstehen, als Chopin-Akkord mit Trugschluss.

Für das Komponieren eigener Choräle heißt das: Der Chopin-Akkord ist bei Bach
kein eigenständiger Akkord. Die Sexte ist meist die :deg{v="3" upper} der
Melodie über der :deg{v="5" bass}, als Melodieton oder als kurze Verzierung. Zum
Chopin-Akkord wird der Klang erst über dem liegenden Bass, durch eine
Durchgangsseptime in einer Mittelstimme oder durch die Verzierung über dem schon
angeschlagenen Septakkord.
