'use strict';
const CACHE = 'communicator-static-v1-' + self.registration.scope;
const ASSETS = ['style.css', 'pwa.js', 'manifest.webmanifest', 'icon.svg', 'icon-192.png', 'icon-512.png', 'offline.html'];
const urls = ASSETS.map(path => new URL(path, self.registration.scope).href);

self.addEventListener('install', event => {
    event.waitUntil(caches.open(CACHE).then(cache => cache.addAll(urls)));
});
self.addEventListener('activate', event => {
    event.waitUntil((async () => {
        for (const key of await caches.keys()) {
            if (key.startsWith('communicator-static-') && key.endsWith(self.registration.scope) && key !== CACHE)
                await caches.delete(key);
        }
        await self.clients.claim();
    })());
});
self.addEventListener('fetch', event => {
    const request = event.request;
    if (request.method !== 'GET') return;
    if (request.mode === 'navigate') {
        event.respondWith(fetch(request).catch(() => caches.match(new URL('offline.html', self.registration.scope).href)));
        return;
    }
    if (urls.includes(request.url)) {
        event.respondWith(fetch(request).then(response => {
            if (response.ok) {
                const copy = response.clone();
                caches.open(CACHE).then(cache => cache.put(request, copy)).catch(() => {});
            }
            return response;
        }).catch(() => caches.match(request)));
    }
});
self.addEventListener('notificationclick', event => {
    event.notification.close();
    event.waitUntil((async () => {
        const windows = await self.clients.matchAll({type: 'window', includeUncontrolled: true});
        const client = windows.find(w => w.url.startsWith(self.registration.scope));
        if (client) {
            await client.focus();
            client.postMessage({type: 'communicator-notifications'});
        } else {
            await self.clients.openWindow(new URL('index.php', self.registration.scope).href);
        }
    })());
});
