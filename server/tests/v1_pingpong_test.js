const fs = require('fs');
const net = require('net');

const CHAT1_HOST = process.env.CHAT1_HOST || '127.0.0.1';
const CHAT1_PORT = Number(process.env.CHAT1_PORT || 8990);
const CHAT2_HOST = process.env.CHAT2_HOST || CHAT1_HOST;
const CHAT2_PORT = Number(process.env.CHAT2_PORT || 8991);
const REDIS_HOST = process.env.REDIS_HOST || '127.0.0.1';
const REDIS_PORT = Number(process.env.REDIS_PORT || 6379);
const LOCAL_ADDRESSES = splitStrings(process.env.PP_LOCAL_ADDRESSES || '');
const LOCAL_PORT_START = Number(process.env.PP_LOCAL_PORT_START || 0);
const FIXTURE_UID_START = Number(process.env.PP_UID_START || 200001);
const FIXTURE_PAIRS = Number(process.env.PP_FIXTURE_PAIRS || 500);
const USERS_AVAILABLE = Number(process.env.PP_USERS || FIXTURE_PAIRS * 2);
const DURATION_MS = Number(process.env.PP_DURATION_MS || 10000);
const WARMUP_RTT = Number(process.env.PP_WARMUP_RTT || 10);
const REQUEST_TIMEOUT_MS = Number(process.env.PP_TIMEOUT_MS || 5000);
const CONNECTION_MAX_FAILURES = Number(process.env.PP_CONNECTION_MAX_FAILURES || 20);
const OFFLINE_WAIT_MS = Number(process.env.PP_OFFLINE_WAIT_MS || 60000);
const OUTPUT_FILE = process.env.PP_OUTPUT || 'pingpong-results.json';
const TOKEN = process.env.PP_TOKEN || `pp-token-${Date.now()}`;
const MESSAGE_CONTENT = 'p'.repeat(64);
const LATENCY_THRESHOLD_MS = 10;

const MSG_CHAT_LOGIN = 1005;
const MSG_CHAT_LOGIN_RSP = 1006;
const ID_TEXT_CHAT_MSG_REQ = 1017;
const ID_TEXT_CHAT_MSG_RSP = 1018;
const ID_NOTIFY_TEXT_CHAT_MSG_REQ = 1019;

const COARSE_PAIR_LEVELS = splitNumbers(
    process.env.PP_PAIR_LEVELS || '1,5,10,25,50,100,200,400,500');
const CONNECTION_LEVELS = splitNumbers(
    process.env.PP_CONNECTION_LEVELS || '100,200,400,800,1000');
const MODES = splitStrings(process.env.PP_MODES || 'same,cross');
const ADAPTIVE_SEARCH = process.env.PP_ADAPTIVE !== '0';
const RUN_PINGPONG = process.env.PP_RUN_PINGPONG !== '0';
const RUN_CONNECTIONS = process.env.PP_RUN_CONNECTIONS !== '0';
const RUN_ID = `${Date.now()}-${Math.random().toString(16).slice(2, 8)}`;

function splitNumbers(value) {
    return value.split(',').map(item => Number(item.trim())).filter(value => value > 0);
}

function splitStrings(value) {
    return value.split(',').map(item => item.trim()).filter(Boolean);
}

function elapsedMs(startedAt) {
    return Number(process.hrtime.bigint() - startedAt) / 1e6;
}

function round(value) {
    return Math.round(value * 1000) / 1000;
}

function percentile(values, p) {
    if (values.length === 0) return null;
    const sorted = [...values].sort((a, b) => a - b);
    const index = Math.min(sorted.length - 1,
        Math.max(0, Math.ceil((p / 100) * sorted.length) - 1));
    return round(sorted[index]);
}

function summarizeValues(values) {
    if (values.length === 0) {
        return { count: 0, min: null, mean: null, p50: null, p95: null, p99: null, max: null };
    }
    return {
        count: values.length,
        min: round(Math.min(...values)),
        mean: round(values.reduce((sum, value) => sum + value, 0) / values.length),
        p50: percentile(values, 50),
        p95: percentile(values, 95),
        p99: percentile(values, 99),
        max: round(Math.max(...values))
    };
}

function summarizeRecords(records, durationMs) {
    const successful = records.filter(record => record.ok);
    const errorCounts = {};
    for (const record of records) {
        if (record.ok) continue;
        const key = String(record.error ?? 'unknown');
        errorCounts[key] = (errorCounts[key] || 0) + 1;
    }
    const values = successful.map(record => record.latencyMs);
    return {
        durationSeconds: round(durationMs / 1000),
        attempts: records.length,
        successes: successful.length,
        failures: records.length - successful.length,
        successRatePercent: records.length === 0
            ? 0
            : round(successful.length * 100 / records.length),
        errorCounts,
        throughputPerSecond: records.length === 0
            ? 0
            : round(successful.length * 1000 / durationMs),
        latencyMs: summarizeValues(values)
    };
}

class MiniRedis {
    constructor() {
        this.socket = null;
        this.buffer = Buffer.alloc(0);
        this.pending = [];
    }

    connect() {
        return new Promise((resolve, reject) => {
            this.socket = net.createConnection({ host: REDIS_HOST, port: REDIS_PORT });
            this.socket.once('connect', resolve);
            this.socket.once('error', reject);
            this.socket.on('data', data => {
                this.buffer = Buffer.concat([this.buffer, data]);
                this.parseReplies();
            });
        });
    }

    parseReplies() {
        while (this.pending.length > 0) {
            const parsed = parseResp(this.buffer);
            if (!parsed) return;
            this.buffer = parsed.rest;
            const waiter = this.pending.shift();
            if (parsed.error) waiter.reject(parsed.error);
            else waiter.resolve(parsed.value);
        }
    }

    command(...args) {
        return new Promise((resolve, reject) => {
            this.pending.push({ resolve, reject });
            const parts = [`*${args.length}\r\n`];
            for (const arg of args) {
                const value = Buffer.from(String(arg));
                parts.push(`$${value.length}\r\n`);
                parts.push(value);
                parts.push('\r\n');
            }
            this.socket.write(Buffer.concat(parts.map(
                part => Buffer.isBuffer(part) ? part : Buffer.from(part))));
        });
    }

    close() {
        if (this.socket && !this.socket.destroyed) this.socket.destroy();
    }
}

function parseResp(buffer) {
    if (buffer.length < 3) return null;
    const lineEnd = buffer.indexOf('\r\n');
    if (lineEnd < 0) return null;
    const marker = String.fromCharCode(buffer[0]);
    const line = buffer.subarray(1, lineEnd).toString();

    if (marker === '+') return { value: line, rest: buffer.subarray(lineEnd + 2) };
    if (marker === '-') return { error: new Error(line), rest: buffer.subarray(lineEnd + 2) };
    if (marker === ':') return { value: Number(line), rest: buffer.subarray(lineEnd + 2) };

    if (marker === '$') {
        const length = Number(line);
        if (length < 0) return { value: null, rest: buffer.subarray(lineEnd + 2) };
        const end = lineEnd + 2 + length;
        if (buffer.length < end + 2) return null;
        return {
            value: buffer.subarray(lineEnd + 2, end).toString(),
            rest: buffer.subarray(end + 2)
        };
    }

    if (marker === '*') {
        const count = Number(line);
        if (count < 0) return { value: null, rest: buffer.subarray(lineEnd + 2) };
        let offset = lineEnd + 2;
        const values = [];
        for (let index = 0; index < count; index += 1) {
            const itemEnd = buffer.indexOf('\r\n', offset);
            if (itemEnd < 0) return null;
            const itemMarker = String.fromCharCode(buffer[offset]);
            const itemLength = Number(buffer.subarray(offset + 1, itemEnd).toString());
            if (itemMarker !== '$' || itemLength < 0) {
                throw new Error(`unsupported Redis array item marker: ${itemMarker}`);
            }
            const itemStart = itemEnd + 2;
            const itemStop = itemStart + itemLength;
            if (buffer.length < itemStop + 2) return null;
            values.push(buffer.subarray(itemStart, itemStop).toString());
            offset = itemStop + 2;
        }
        return { value: values, rest: buffer.subarray(offset) };
    }

    throw new Error(`unsupported Redis response marker: ${marker}`);
}

class TcpPeer {
    constructor(label) {
        this.label = label;
        this.socket = null;
        this.buffer = Buffer.alloc(0);
        this.pending = new Map();
        this.textWaiters = new Map();
        this.closed = false;
    }

    connect(host, port, localAddress = undefined, localPort = undefined) {
        return new Promise((resolve, reject) => {
            this.socket = net.createConnection({
                host,
                port,
                localAddress,
                localPort
            });
            this.socket.setNoDelay(true);
            this.socket.once('connect', resolve);
            this.socket.once('error', reject);
            this.socket.on('data', data => this.onData(data));
            this.socket.on('error', error => this.rejectAll(error));
            this.socket.on('close', () => {
                this.closed = true;
                this.rejectAll(new Error('TCP connection closed'));
            });
        });
    }

    onData(data) {
        this.buffer = Buffer.concat([this.buffer, data]);
        while (this.buffer.length >= 4) {
            const id = this.buffer.readUInt16BE(0);
            const length = this.buffer.readUInt16BE(2);
            if (this.buffer.length < 4 + length) return;
            const payload = this.buffer.subarray(4, 4 + length).toString('utf8');
            this.buffer = this.buffer.subarray(4 + length);
            let body;
            try {
                body = JSON.parse(payload);
            } catch (error) {
                this.rejectAll(new Error(`invalid frame ${id}: ${error.message}`));
                return;
            }

            if (id === ID_NOTIFY_TEXT_CHAT_MSG_REQ) {
                for (const item of body.text_array || []) {
                    const waiter = this.textWaiters.get(item.unique_id);
                    if (!waiter) continue;
                    this.textWaiters.delete(item.unique_id);
                    clearTimeout(waiter.timer);
                    waiter.resolve({
                        receivedAt: process.hrtime.bigint(),
                        body
                    });
                    break;
                }
                continue;
            }

            const queue = this.pending.get(id);
            if (queue && queue.length > 0) {
                const waiter = queue.shift();
                clearTimeout(waiter.timer);
                waiter.resolve(body);
            }
        }
    }

    rejectAll(error) {
        for (const queue of this.pending.values()) {
            for (const waiter of queue) {
                clearTimeout(waiter.timer);
                waiter.reject(error);
            }
        }
        for (const waiter of this.textWaiters.values()) {
            clearTimeout(waiter.timer);
            waiter.reject(error);
        }
        this.pending.clear();
        this.textWaiters.clear();
    }

    waitFor(id, timeoutMs = REQUEST_TIMEOUT_MS) {
        return new Promise((resolve, reject) => {
            let queue = this.pending.get(id);
            if (!queue) {
                queue = [];
                this.pending.set(id, queue);
            }
            const waiter = { resolve, reject, timer: null };
            waiter.timer = setTimeout(() => {
                const current = this.pending.get(id) || [];
                const index = current.indexOf(waiter);
                if (index >= 0) current.splice(index, 1);
                reject(new Error(`timeout waiting for frame ${id}`));
            }, timeoutMs);
            queue.push(waiter);
        });
    }

    waitForText(uniqueId, timeoutMs = REQUEST_TIMEOUT_MS) {
        return new Promise((resolve, reject) => {
            if (this.textWaiters.has(uniqueId)) {
                reject(new Error(`duplicate text waiter: ${uniqueId}`));
                return;
            }
            const waiter = { resolve, reject, timer: null };
            waiter.timer = setTimeout(() => {
                this.textWaiters.delete(uniqueId);
                reject(new Error(`timeout waiting for text ${uniqueId}`));
            }, timeoutMs);
            this.textWaiters.set(uniqueId, waiter);
        });
    }

    send(id, body) {
        const payload = Buffer.from(JSON.stringify(body));
        if (payload.length > 2048) throw new Error(`payload too large: ${payload.length}`);
        const frame = Buffer.alloc(4 + payload.length);
        frame.writeUInt16BE(id, 0);
        frame.writeUInt16BE(payload.length, 2);
        payload.copy(frame, 4);
        this.socket.write(frame);
    }

    async request(id, body, responseId, timeoutMs = REQUEST_TIMEOUT_MS) {
        const response = this.waitFor(responseId, timeoutMs);
        this.send(id, body);
        return response;
    }

    async login(uid) {
        const startedAt = process.hrtime.bigint();
        const response = await this.request(
            MSG_CHAT_LOGIN,
            { uid, token: TOKEN },
            MSG_CHAT_LOGIN_RSP);
        return { response, latencyMs: elapsedMs(startedAt) };
    }

    close() {
        if (this.socket && !this.socket.destroyed) this.socket.destroy();
    }
}

function fixtureUser(index) {
    const uid = FIXTURE_UID_START + index;
    return {
        uid,
        name: `pingpong${uid}`,
        email: `pingpong${uid}@perf.local`
    };
}

function fixturePair(index) {
    return {
        index,
        a: fixtureUser(index * 2),
        b: fixtureUser(index * 2 + 1)
    };
}

async function seedTokens(redis, count) {
    for (let index = 0; index < count; index += 1) {
        const user = fixtureUser(index);
        await redis.command('SET', `utoken_${user.uid}`, TOKEN, 'EX', '3600');
    }
}

async function clearTokens(redis, count) {
    const keys = [];
    for (let index = 0; index < count; index += 1) {
        const user = fixtureUser(index);
        keys.push(`utoken_${user.uid}`, `uip_${user.uid}`);
    }
    for (let index = 0; index < keys.length; index += 500) {
        await redis.command('DEL', ...keys.slice(index, index + 500));
    }
}

async function openPeer(
    user,
    host,
    port,
    localAddress = undefined,
    localPort = undefined) {
    const peer = new TcpPeer(String(user.uid));
    const startedAt = process.hrtime.bigint();
    try {
        await peer.connect(host, port, localAddress, localPort);
        const login = await peer.login(user.uid);
        const latencyMs = elapsedMs(startedAt);
        if (login.response.error !== 0) {
            throw new Error(`login uid=${user.uid} failed: ${JSON.stringify(login.response)}`);
        }
        return { peer, latencyMs, loginLatencyMs: login.latencyMs };
    } catch (error) {
        peer.close();
        const source = `${localAddress || 'auto'}:${localPort || 'auto'}`;
        error.message = `source ${source} -> ${host}:${port}: ${error.message}`;
        throw error;
    }
}

function pairTargets(pair, mode) {
    if (mode === 'cross') {
        return {
            a: [CHAT1_HOST, CHAT1_PORT],
            b: [CHAT2_HOST, CHAT2_PORT]
        };
    }
    if (pair.index % 2 === 0) {
        return {
            a: [CHAT1_HOST, CHAT1_PORT],
            b: [CHAT1_HOST, CHAT1_PORT]
        };
    }
    return {
        a: [CHAT2_HOST, CHAT2_PORT],
        b: [CHAT2_HOST, CHAT2_PORT]
    };
}

async function openPairs(pairCount, mode) {
    const connections = [];
    const openRecords = [];
    for (let index = 0; index < pairCount; index += 1) {
        const pair = fixturePair(index);
        const targets = pairTargets(pair, mode);
        try {
            const openedA = await openPeer(pair.a, targets.a[0], targets.a[1]);
            const openedB = await openPeer(pair.b, targets.b[0], targets.b[1]);
            connections.push({
                pair,
                a: openedA.peer,
                b: openedB.peer
            });
            openRecords.push(
                { ok: true, latencyMs: openedA.latencyMs },
                { ok: true, latencyMs: openedB.latencyMs });
        } catch (error) {
            openRecords.push({ ok: false, latencyMs: 0, error: error.message });
            break;
        }
    }
    return { connections, openRecords };
}

async function pingpongOnce(pair, connection, sequence) {
    const startedAt = process.hrtime.bigint();
    const forwardId = `${RUN_ID}-${pair.index}-a-${sequence}`;
    const replyId = `${RUN_ID}-${pair.index}-b-${sequence}`;
    const forwardDelivery = connection.b.waitForText(forwardId);
    const forwardAck = connection.a.waitFor(ID_TEXT_CHAT_MSG_RSP);

    connection.a.send(ID_TEXT_CHAT_MSG_REQ, {
        to_uid: pair.b.uid,
        text_array: [{ unique_id: forwardId, content: MESSAGE_CONTENT }]
    });

    const deliveredForward = await forwardDelivery;
    const forwardReceivedAt = deliveredForward.receivedAt;
    const forwardAckResponse = await forwardAck;
    if (forwardAckResponse.error !== 0) {
        throw new Error(`forward ACK error=${forwardAckResponse.error}`);
    }

    const replyStartedAt = process.hrtime.bigint();
    const replyDelivery = connection.a.waitForText(replyId);
    const replyAck = connection.b.waitFor(ID_TEXT_CHAT_MSG_RSP);
    connection.b.send(ID_TEXT_CHAT_MSG_REQ, {
        to_uid: pair.a.uid,
        text_array: [{ unique_id: replyId, content: MESSAGE_CONTENT }]
    });

    const deliveredReply = await replyDelivery;
    const replyAckResponse = await replyAck;
    if (replyAckResponse.error !== 0) {
        throw new Error(`reply ACK error=${replyAckResponse.error}`);
    }

    return {
        ok: true,
        rttMs: elapsedMs(startedAt),
        forwardMs: Number(forwardReceivedAt - startedAt) / 1e6,
        replyMs: Number(deliveredReply.receivedAt - replyStartedAt) / 1e6,
        deliveryLatencyMs: Number(deliveredReply.receivedAt - startedAt) / 1e6
    };
}

async function warmPair(pair, connection) {
    for (let index = 0; index < WARMUP_RTT; index += 1) {
        await pingpongOnce(pair, connection, `warm-${index}`);
    }
}

async function benchmarkPingpong(pairCount, mode) {
    const startedAt = process.hrtime.bigint();
    const opened = await openPairs(pairCount, mode);
    const openDurationMs = elapsedMs(startedAt);
    const records = [];
    let stopAt = null;
    let measurementFinishedAt = null;
    try {
        if (opened.connections.length > 0) {
            await Promise.all(opened.connections.map(
                ({ pair, a, b }) => warmPair(pair, { a, b })));
            stopAt = process.hrtime.bigint() + BigInt(DURATION_MS) * 1000000n;
            const workers = opened.connections.map(async connection => {
                let sequence = 0;
                while (process.hrtime.bigint() < stopAt) {
                    sequence += 1;
                    try {
                        records.push(await pingpongOnce(
                            connection.pair, connection, sequence));
                    } catch (error) {
                        records.push({ ok: false, latencyMs: 0, error: error.message });
                        return;
                    }
                }
            });
            await Promise.all(workers);
            measurementFinishedAt = process.hrtime.bigint();
        }
    } finally {
        for (const connection of opened.connections) {
            connection.a.close();
            connection.b.close();
        }
        await new Promise(resolve => setTimeout(resolve, 1000));
    }

    const durationMs = stopAt && measurementFinishedAt
        ? Number(measurementFinishedAt - stopAt) / 1e6 + DURATION_MS
        : 0;
    const deliveryRecords = records.map(record => ({
        ok: record.ok,
        latencyMs: record.deliveryLatencyMs ?? 0,
        error: record.error
    }));
    const forwardRecords = records.map(record => ({
        ok: record.ok,
        latencyMs: record.forwardMs ?? 0,
        error: record.error
    }));
    const replyRecords = records.map(record => ({
        ok: record.ok,
        latencyMs: record.replyMs ?? 0,
        error: record.error
    }));
    const summary = summarizeRecords(
        records.map(record => ({
            ok: record.ok,
            latencyMs: record.rttMs ?? 0,
            error: record.error
        })),
        durationMs);

    return {
        phase: 'pingpong',
        mode,
        pairsRequested: pairCount,
        pairsOpened: opened.connections.length,
        tcpConnectionsRequested: pairCount * 2,
        tcpConnectionsOpened: opened.connections.length * 2,
        passesP95Threshold: summary.latencyMs.p95 !== null &&
            summary.latencyMs.p95 <= LATENCY_THRESHOLD_MS &&
            summary.failures === 0,
        open: summarizeRecords(opened.openRecords, openDurationMs),
        rtt: summary,
        forward: summarizeRecords(forwardRecords, durationMs),
        reply: summarizeRecords(replyRecords, durationMs)
    };
}

async function benchmarkConnections(connectionCount, redis) {
    const peers = [];
    const records = [];
    const startedAt = process.hrtime.bigint();
    let loginFinishedAt = null;
    let stoppedEarly = false;
    let lastSuccessfulConnection = 0;
    let firstFailedConnection = null;
    try {
        for (let index = 0; index < connectionCount; index += 1) {
            const target = index % 2 === 0
                ? [CHAT1_HOST, CHAT1_PORT]
                : [CHAT2_HOST, CHAT2_PORT];
            const user = fixtureUser(index);
            const localAddress = LOCAL_ADDRESSES.length > 0
                ? LOCAL_ADDRESSES[index % LOCAL_ADDRESSES.length]
                : undefined;
            const localPort = LOCAL_ADDRESSES.length > 0 && LOCAL_PORT_START > 0
                ? LOCAL_PORT_START + Math.floor(index / LOCAL_ADDRESSES.length)
                : undefined;
            try {
                const opened = await openPeer(
                    user, target[0], target[1], localAddress, localPort);
                peers.push(opened.peer);
                records.push({ ok: true, latencyMs: opened.latencyMs });
                lastSuccessfulConnection = index + 1;
            } catch (error) {
                if (firstFailedConnection === null) {
                    firstFailedConnection = index + 1;
                }
                records.push({ ok: false, latencyMs: 0, error: error.message });
                if (records.filter(record => !record.ok).length >= CONNECTION_MAX_FAILURES) {
                    stoppedEarly = true;
                    break;
                }
            }
        }
        const online = await onlineCount(redis);
        const localPorts = peers
            .map(peer => peer.socket && peer.socket.localPort)
            .filter(port => Number.isInteger(port) && port > 0);
        const localTuples = new Set(peers
            .map(peer => {
                const address = peer.socket && peer.socket.localAddress;
                const port = peer.socket && peer.socket.localPort;
                return address && port ? `${address}:${port}` : null;
            })
            .filter(Boolean));
        loginFinishedAt = process.hrtime.bigint();
        await new Promise(resolve => setTimeout(resolve, 1000));
        return {
            phase: 'connection_stress',
            connectionsRequested: connectionCount,
            connectionsEstablished: peers.length,
            stoppedEarly,
            failureLimit: CONNECTION_MAX_FAILURES,
            holdSeconds: 1,
            lastSuccessfulConnection,
            firstFailedConnection,
            onlineWhileHolding: online,
            clientLocalPorts: {
                count: localPorts.length,
                unique: new Set(localPorts).size,
                uniqueAddressPortTuples: localTuples.size,
                min: localPorts.length ? Math.min(...localPorts) : null,
                max: localPorts.length ? Math.max(...localPorts) : null,
                localAddresses: LOCAL_ADDRESSES
            },
            ...summarizeRecords(records, Number(loginFinishedAt - startedAt) / 1e6)
        };
    } finally {
        for (const peer of peers) peer.close();
    }
}

async function onlineCount(redis) {
    const values = await redis.command(
        'HMGET', 'logincount', 'chatserver1', 'chatserver2');
    return {
        chat1: Number((values && values[0]) || 0),
        chat2: Number((values && values[1]) || 0),
        total: (values || []).reduce((sum, value) => sum + Number(value || 0), 0)
    };
}

async function waitForOffline(redis) {
    const maxAttempts = Math.max(40, Math.ceil(OFFLINE_WAIT_MS / 250));
    for (let attempt = 0; attempt < maxAttempts; attempt += 1) {
        const count = await onlineCount(redis);
        if (count.total === 0) return count;
        await new Promise(resolve => setTimeout(resolve, 250));
    }
    return onlineCount(redis);
}

function nextProbe(lower, upper) {
    if (upper - lower <= 1) return null;
    return Math.floor((lower + upper) / 2);
}

async function findLimit(results, mode) {
    const points = results.phases
        .filter(point => point.phase === 'pingpong' && point.mode === mode);
    let lowerPass = 0;
    let upperFail = null;
    for (const point of points.sort((a, b) => a.pairsRequested - b.pairsRequested)) {
        if (point.passesP95Threshold) {
            lowerPass = point.pairsRequested;
        } else if (upperFail === null) {
            upperFail = point.pairsRequested;
            break;
        }
    }
    if (!ADAPTIVE_SEARCH || upperFail === null || lowerPass === 0) {
        return { lowerPass, upperFail, searched: false };
    }

    while (true) {
        const probe = nextProbe(lowerPass, upperFail);
        if (probe === null) break;
        console.log(`Adaptive ${mode}: probing ${probe} pairs (${probe * 2} sockets)`);
        const point = await benchmarkPingpong(probe, mode);
        results.phases.push(point);
        if (point.passesP95Threshold) lowerPass = probe;
        else upperFail = probe;
    }
    return {
        lowerPass,
        upperFail,
        searched: true,
        maxPassingPairs: lowerPass,
        maxPassingConnections: lowerPass * 2,
        firstFailingPairs: upperFail,
        firstFailingConnections: upperFail * 2
    };
}

function cpuInfo() {
    return process.env.PROCESSOR_IDENTIFIER || process.env.PROCESSOR_ARCHITECTURE || 'unknown';
}

async function main() {
    const redis = new MiniRedis();
    const levelsNeedingUsers = [
        ...(RUN_PINGPONG ? COARSE_PAIR_LEVELS.map(value => value * 2) : []),
        ...(RUN_CONNECTIONS ? CONNECTION_LEVELS : [])
    ];
    const requiredUsers = Math.min(
        USERS_AVAILABLE,
        Math.max(0, ...levelsNeedingUsers));
    const results = {
        runId: RUN_ID,
        startedAt: new Date().toISOString(),
        definition: {
            pingpong: 'A sends 1017, B receives 1019, B replies with 1017, A receives 1019',
            threshold: `full round-trip p95 <= ${LATENCY_THRESHOLD_MS}ms`,
            connectionCount: 'one pair has two TCP connections'
        },
        environment: {
            appHost: 'Windows',
            appBuild: 'Release',
            processor: cpuInfo(),
            node: process.version,
            chat1: `${CHAT1_HOST}:${CHAT1_PORT}`,
            chat2: `${CHAT2_HOST}:${CHAT2_PORT}`,
            redis: `${REDIS_HOST}:${REDIS_PORT}`,
            payloadBytes: Buffer.byteLength(MESSAGE_CONTENT),
            durationMs: DURATION_MS,
            warmupRtt: WARMUP_RTT,
            requestTimeoutMs: REQUEST_TIMEOUT_MS
        },
        settings: {
            fixtureUidStart: FIXTURE_UID_START,
            fixturePairs: FIXTURE_PAIRS,
            usersAvailable: USERS_AVAILABLE,
            coarsePairLevels: COARSE_PAIR_LEVELS,
            connectionLevels: CONNECTION_LEVELS,
            localAddresses: LOCAL_ADDRESSES,
            localPortStart: LOCAL_PORT_START || null,
            modes: MODES,
            adaptiveSearch: ADAPTIVE_SEARCH,
            runPingpong: RUN_PINGPONG,
            runConnections: RUN_CONNECTIONS
        },
        phases: []
    };

    try {
        await redis.connect();
        const before = await onlineCount(redis);
        if (before.total !== 0) {
            throw new Error(`refusing to test with pre-existing online connections: ${JSON.stringify(before)}`);
        }

        console.log(`Seeding ${requiredUsers} Redis tokens...`);
        await seedTokens(redis, requiredUsers);

        for (const mode of RUN_PINGPONG ? MODES : []) {
            for (const pairCount of COARSE_PAIR_LEVELS) {
                if (pairCount > FIXTURE_PAIRS) continue;
                console.log(`${mode} ping-pong pairs=${pairCount}, sockets=${pairCount * 2}`);
                const point = await benchmarkPingpong(pairCount, mode);
                results.phases.push(point);
                console.log(JSON.stringify({
                    mode,
                    pairs: pairCount,
                    p95: point.rtt.latencyMs.p95,
                    failures: point.rtt.failures,
                    passes: point.passesP95Threshold
                }));
                const offline = await waitForOffline(redis);
                if (offline.total !== 0) {
                    console.warn(`online count did not settle after ${mode}/${pairCount}: ${JSON.stringify(offline)}`);
                }
            }
            results.limits = results.limits || {};
            results.limits[mode] = await findLimit(results, mode);
        }

        for (const connectionCount of RUN_CONNECTIONS ? CONNECTION_LEVELS : []) {
            console.log(`Connection stress sockets=${connectionCount}`);
            const point = await benchmarkConnections(connectionCount, redis);
            results.phases.push(point);
            console.log(JSON.stringify({
                connections: connectionCount,
                established: point.connectionsEstablished,
                failures: point.failures,
                stoppedEarly: point.stoppedEarly,
                p95: point.latencyMs.p95
            }));
            const offline = await waitForOffline(redis);
            if (offline.total !== 0) {
                throw new Error(`online count did not settle after ${connectionCount} connections: ${JSON.stringify(offline)}`);
            }
        }

        results.finalOnline = await waitForOffline(redis);
        results.finishedAt = new Date().toISOString();
        results.durationSeconds = round(
            (Date.now() - new Date(results.startedAt).getTime()) / 1000);
        fs.writeFileSync(OUTPUT_FILE, `${JSON.stringify(results, null, 2)}\n`);
        console.log(JSON.stringify(results, null, 2));
    } finally {
        try {
            await clearTokens(redis, requiredUsers);
        } catch (error) {
            console.error(`token cleanup failed: ${error.message}`);
        }
        redis.close();
    }
}

main().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
