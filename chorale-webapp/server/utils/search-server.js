import { spawn } from 'node:child_process';
import { randomUUID } from 'node:crypto';
import { statSync } from 'node:fs';
import {
    DEFAULT_TIMEOUT, InvalidToolOutputError, MAX_STDOUT_BYTES, ResponseTooLargeError, ServiceUnavailableError,
    ToolFailedError, ToolTimeoutError,
} from './cli-endpoint.js';

const TOOL_NAME = 'chorale-search';
const CHORALE_SEARCH_BIN = '../chorale-search/build/chorale-search';

// The generated corpus (`make corpus`) carries the computed spines already, so
// chorale-search reads them as they are.
const CORPUS_DIR = '../corpus/bach-370-chorales';

// In development the process stops when unused this long and gives back the memory of the corpus.
const IDLE_TIMEOUT = import.meta.dev ? 10 * 60_000 : null;

const NEWLINE = 10;

let server = null;

function modifiedAt(file) {
    try {
        return statSync(file).mtimeMs;
    } catch {
        return null;
    }
}

// A chorale-search that keeps the corpus loaded (--serve), about 400 MB. It answers its requests
// in the order they were written, one line each.
function startServer() {
    const child = spawn(CHORALE_SEARCH_BIN, [CORPUS_DIR, '--serve'], { stdio: ['pipe', 'pipe', 'inherit'] });
    const started = { binModifiedAt: modifiedAt(CHORALE_SEARCH_BIN), pending: [], idleTimer: null };
    let lineParts = [];
    let lineBytes = 0;

    const failPending = (toError) => {
        if (server === started) server = null;
        clearTimeout(started.idleTimer);
        for (const request of started.pending.splice(0)) request.settle(request.reject, toError(request));
    };

    const addToLine = (part) => {
        lineBytes += part.length;
        if (lineBytes > MAX_STDOUT_BYTES) lineParts = [];
        else lineParts.push(part);
    };
    const finishLine = () => {
        const request = started.pending.shift();
        const tooLarge = lineBytes > MAX_STDOUT_BYTES;
        const line = Buffer.concat(lineParts).toString('utf8');
        lineParts = [];
        lineBytes = 0;
        if (!request) return;
        if (tooLarge) request.settle(request.reject, request.tooLargeError());
        else request.settle(request.resolve, line);
        if (IDLE_TIMEOUT && !started.pending.length) started.idleTimer = setTimeout(started.stop, IDLE_TIMEOUT);
    };

    child.stdout.on('data', (chunk) => {
        let start = 0;
        for (let end; (end = chunk.indexOf(NEWLINE, start)) !== -1; start = end + 1) {
            addToLine(chunk.subarray(start, end));
            finishLine();
        }
        addToLine(chunk.subarray(start));
    });
    child.stdin.on('error', () => {});
    child.on('error', () => {
        failPending(() => new ServiceUnavailableError(`The ${TOOL_NAME} tool could not be started`));
    });
    child.on('close', () => {
        failPending((request) => request.timedOut
            ? new ToolTimeoutError(`The ${TOOL_NAME} tool timed out after ${request.timeout / 1000} seconds`)
            : new ToolFailedError(`The ${TOOL_NAME} tool stopped before it answered`));
    });

    // Answers what it was asked already, then exits.
    started.stop = () => {
        if (server === started) server = null;
        child.stdin.end();
    };
    started.kill = () => child.kill();
    started.write = (line) => child.stdin.write(`${line}\n`);
    return started;
}

// The running server, or a new one: the first, after it stopped, or after the binary was built again.
function currentServer() {
    if (server && server.binModifiedAt !== modifiedAt(CHORALE_SEARCH_BIN)) server.stop();
    server ??= startServer();
    return server;
}

// The answers come in the order of the requests. One that is not to this request means the order is
// lost and the answers after it would go to the wrong searches, so the process goes.
function answerToRequest(id, line, answering) {
    let answer = null;
    try {
        answer = JSON.parse(line);
    } catch {}
    if (answer?.id === id) return answer;
    answering.kill();
    throw new InvalidToolOutputError(`The ${TOOL_NAME} tool answered another request`);
}

// Searches the corpus with the chorale-search that keeps it loaded. Resolves with the results as
// chorale-search groups them by chorale, plus durationMs. `exitCodeErrors` and `overflowHint` are
// those of runCliTool.
export function searchLoadedCorpus({ query, exitCodeErrors = {}, overflowHint, timeout = DEFAULT_TIMEOUT }) {
    const startedAt = performance.now();
    const id = randomUUID();
    const target = currentServer();
    return new Promise((resolve, reject) => {
        clearTimeout(target.idleTimer);

        const request = {
            timeout,
            timedOut: false,
            resolve,
            reject,
            tooLargeError: () => new ResponseTooLargeError(
                `The ${TOOL_NAME} tool returned more than ${MAX_STDOUT_BYTES / 1024 / 1024} MB of results`,
                overflowHint,
            ),
        };
        // A search that hangs holds up those behind it, so the process goes with it.
        const timer = setTimeout(() => {
            request.timedOut = true;
            target.kill();
        }, timeout);
        request.settle = (finish, value) => {
            clearTimeout(timer);
            finish(value);
        };

        target.pending.push(request);
        target.write(JSON.stringify({ id, query, groupByChorale: true }));
    }).then((line) => {
        const answer = answerToRequest(id, line, target);
        if (answer.error) {
            const { exitCode, message } = answer.error;
            const toError = exitCodeErrors[exitCode];
            throw toError ? toError(message) : new ToolFailedError(`The ${TOOL_NAME} tool failed with code ${exitCode}`, message);
        }
        return { results: answer.results, durationMs: Number((performance.now() - startedAt).toFixed(3)) };
    });
}
