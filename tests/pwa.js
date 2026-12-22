'use strict';
// Run with Node.js. Exercise the poll/sync loop without a live browser.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
(async () => {
    const source = fs.readFileSync(path.join(__dirname, '../public/pwa.js'), 'utf8');
    const requests = [], notifications = [], storage = new Map(), callbacks = [];
    let unread = [{id: 7}], revision = 'r1', changed = true;
    const badge = {};
    const button = {addEventListener() {}};
    const win = {Notification: {}, addEventListener() {}};
    const context = {
        window: win, document: {
            querySelector(selector) {
                if (selector === '.pwa-tools') return {dataset: {user: 1}};
                return {value: 'token'};
            },
            getElementById(id) { return id === 'unread' ? badge : button; },
            addEventListener() {}
        },
        Notification: {permission: 'granted'},
        navigator: {serviceWorker: {
            register: async () => ({showNotification: async (title, opts) => notifications.push(opts)}),
            addEventListener() {}
        }, setAppBadge: async () => {}, clearAppBadge: async () => {}},
        location: {pathname: '/public/index.php'},
        localStorage: {getItem: k => storage.get(k), setItem: (k,v) => storage.set(k,v)},
        fetch: async (url, opts) => {
            const op = opts.body.get('op');
            requests.push(op);
            assert.equal(opts.body.get('csrf'), 'token');
            if (op === 'status') return {status: changed ? 200 : 204, ok: true};
            changed = false;
            return {status: 200, ok: true, json: async () => ({unread, revision})};
        },
        URLSearchParams, setTimeout: fn => callbacks.push(fn), clearTimeout() {}
    };
    await vm.runInNewContext(source, context);
    const flush = () => new Promise(resolve => setImmediate(resolve));
    await flush();
    assert.equal(badge.textContent, '1 unread');
    assert.equal(notifications.length, 1);
    await callbacks.shift()();
    assert.deepEqual(requests, ['sync','status']);
    assert.equal(notifications.length, 1);
    changed = true; revision = 'r2'; unread = [{id: 7},{id: 8}];
    await callbacks.shift()();
    assert.equal(notifications.length, 2);
    assert.equal(notifications[1].body, 'New unread message');
    assert.equal(badge.textContent, '2 unread');
    changed = true; revision = 'r3'; unread = [];
    await callbacks.shift()();
    assert.equal(badge.textContent, '');
    assert.equal(notifications.length, 2);
    console.log('PWA polling, deduplication and badges passed');
})().catch(err => { console.error(err); process.exitCode = 1; });
