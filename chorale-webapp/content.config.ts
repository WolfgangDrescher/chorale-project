import { defineCollection, defineContentConfig, z } from '@nuxt/content';

// A key as chorale-info writes it: "E-", "major", its degree in the starting key and its signature.
const keySchema = z.object({
    key: z.string(),
    mode: z.enum(['major', 'minor', 'dorian', 'phrygian', 'lydian', 'mixolydian', 'locrian']),
    keyDeg: z.string(),
    signature: z.number(),
});

// What every chorale has, whatever its collection; the list and its filter rely on it.
const choraleSchema = z.object({
    choraleId: z.string(),
    title: z.string().optional(),
    composer: z.string().optional(),
    key: z.string().optional(),
    mode: z.enum(['major', 'minor', 'ionian', 'dorian', 'phrygian', 'lydian', 'mixolydian', 'aeolian', 'locrian']).optional(),
    meters: z.array(z.string()).optional(),
});

const queriesSchema = z.array(z.object({
    id: z.string(),
    title: z.string(),
    query: z.string(),
}));

const learnSchema = z.object({
    date: z.date().optional(),
    tags: z.array(z.string()).optional(),
    queries: queriesSchema.optional(),
});

export default defineContentConfig({
    collections: {
        // One file per chorale, generated from the `make kern` corpus by
        // scripts/extract-bach-chorales.mjs.
        bachChorales: defineCollection({
            source: 'bach-chorales/**/*.yaml',
            type: 'page',
            schema: choraleSchema.extend({
                bwv: z.string().optional(),
                number: z.number().optional(),
                duration: z.number().optional(),
                phraseCount: z.number().optional(),
                modulations: z.array(z.union([
                    keySchema.extend({ line: z.number(), durationFromStart: z.number() }),
                    z.object({ line: z.number(), durationFromStart: z.number(), key: z.literal('?') }),
                ])).optional(),
                cantusFirmus: keySchema.optional(),
                urlScan: z.string().optional(),
            }),
        }),
        // The other collections, by scripts/extract-collection-chorales.mjs. Not searched.
        collectionChorales: defineCollection({
            source: 'collection-chorales/**/*.yaml',
            type: 'data',
            schema: choraleSchema.extend({
                collection: z.string(),
                number: z.string().optional(),
                signature: z.number().optional(),
            }),
        }),
        lessons: defineCollection({
            type: 'page',
            source: 'lessons/**/*.md',
            schema: z.object({
                icon: z.string().optional(),
                lessonNumber: z.number().optional(),
                queries: queriesSchema.optional(),
                exercises: z.array(z.object({
                    type: z.enum(['composition', 'analysis', 'comparison']).optional(),
                    title: z.string(),
                    description: z.string(),
                    chorales: z.array(z.string()),
                    export: z.object({
                        formats: z.array(z.enum(['pdf', 'mei'])).optional(),
                        content: z.enum(['cantus-firmus', 'outer-voices', 'complete']).optional(),
                        layout: z.enum(['score', 'piano']).optional(),
                        voices: z.enum(['4', '2']).optional(),
                        orientation: z.enum(['portrait', 'landscape']).optional(),
                    }).optional(),
                    scoreFilters: z.array(z.string()).optional(),
                })).optional(),
                analyses: z.array(z.object({
                    name: z.string(),
                    title: z.string().optional(),
                    view: z.enum(['bars', 'stacked']).optional(),
                    colors: z.record(z.string(), z.string()).optional(),
                    labels: z.array(z.string()).optional(),
                })).optional(),
                analysesDescription: z.string().optional(),
            }),
        }),
        topics: defineCollection({
            type: 'page',
            source: 'topics/*.md',
            schema: learnSchema.extend({
                authors: z.array(z.string()).optional(),
                // Fields as in BibTeX, names as "Family, Given".
                literature: z.array(z.object({
                    type: z.enum(['book', 'incollection', 'article', 'phdthesis', 'unpublished', 'online']),
                    author: z.array(z.string()).optional(),
                    title: z.string(),
                    booktitle: z.string().optional(),
                    journal: z.string().optional(),
                    editor: z.array(z.string()).optional(),
                    translator: z.array(z.string()).optional(),
                    volume: z.union([z.number(), z.string()]).optional(),
                    series: z.string().optional(),
                    edition: z.union([z.number(), z.string()]).optional(),
                    school: z.string().optional(),
                    note: z.string().optional(),
                    address: z.string().optional(),
                    publisher: z.string().optional(),
                    year: z.union([z.number(), z.string()]).optional(),
                    pages: z.string().optional(),
                    url: z.string().optional(),
                    urldate: z.date().optional(),
                })).optional(),
            }),
        }),
        faq: defineCollection({
            type: 'page',
            source: 'faq/*.md',
            schema: learnSchema.extend({
                answer: z.string(),
                stat: z.object({
                    value: z.string(),
                    label: z.string(),
                    chorales: z.string().optional(),
                    confirm: z.array(z.object({ query: z.string(), matches: z.string() })).optional(),
                    query: z.string().optional(),
                    counts: z.enum(['matches', 'chorales']).optional(),
                }).optional(),
                verdict: z.enum(['yes', 'no']).optional(),
                topics: z.array(z.string()).optional(),
            }),
        }),
        analysisResults: defineCollection({
            type: 'data',
            source: 'analysis-results/*.json',
            schema: z.object({
                matchCount: z.number(),
                choraleCount: z.number(),
                query: z.record(z.string(), z.any()),
                groups: z.array(z.any()),
                omittedMatchCount: z.number(),
                groupBy: z.array(z.any()),
                variants: z.record(z.string(), z.any()).optional(),
            }),
        }),
        changelog: defineCollection({
            type: 'page',
            source: 'changelog/*.md',
            schema: z.object({
                date: z.date(),
                lastCommit: z.string().optional(),
                commitCount: z.number().optional(),
                changes: z.array(z.object({
                    type: z.enum(['feature', 'improvement', 'fix']),
                    text: z.string(),
                    to: z.string().optional(),
                    commits: z.array(z.string()).optional(),
                    github: z.array(z.string().regex(/^([\w.-]+\/[\w.-]+)?#\d+$/)).optional(),
                })).optional(),
            }),
        }),
        docs: defineCollection({
            type: 'page',
            source: 'docs/**/*.md',
            schema: z.object({
                icon: z.string().optional(),
                spine: z.boolean().optional(), // a page named after a spine, shown as code
            }),
        }),
    },
});
