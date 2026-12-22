'use strict';
(async () => {
    const registration = 'serviceWorker' in navigator
        ? navigator.serviceWorker.register('sw.js').catch(() => null)
        : Promise.resolve(null);
    const tools = document.querySelector('.pwa-tools');
    const badge = document.getElementById('unread');
    const button = document.getElementById('enable-notifications');
    const setBadge = count => {
        if (badge) badge.textContent = count ? (count >= 100 ? '100+' : count) + ' unread' : '';
        if (count && navigator.setAppBadge) navigator.setAppBadge(count).catch(() => {});
        else if (!count && navigator.clearAppBadge) navigator.clearAppBadge().catch(() => {});
    };
    if (!tools) {
        setBadge(0);
        return;
    }
    const session = document.querySelector('input[name=session]').value;
    const csrf = document.querySelector('input[name=csrf]').value;
    const key = 'communicator-notified:' + location.pathname + ':' + tools.dataset.user;
    let known = new Set();
    let revision = '';
    let timer;
    let running = false;
    let stopped = false;
    const permissionButton = () => {
        button.hidden = !('Notification' in window) || Notification.permission !== 'default';
    };
    permissionButton();
    button.addEventListener('click', async () => {
        await Notification.requestPermission();
        permissionButton();
    });
    const request = (op, extra = {}) => fetch('index.php', {
        method: 'POST', cache: 'no-store', credentials: 'same-origin',
        body: new URLSearchParams({op, session, csrf, ...extra})
    });
    const show = async count => {
        if (!('Notification' in window) || Notification.permission !== 'granted') return;
        const worker = await registration;
        const options = {body: count === 1 ? 'New unread message' : count + ' new unread messages',
            icon: 'icon-192.png', tag: 'communicator-' + tools.dataset.user};
        if (worker) await worker.showNotification('Communicator', options);
        else new Notification('Communicator', options);
    };
    const check = async () => {
        if (running || stopped) return;
        clearTimeout(timer);
        running = true;
        try {
            if (revision) {
                const poll = await request('status', {revision});
                if ([401,403].includes(poll.status)) { stopped = true; setBadge(0); return; }
                if (poll.status === 204) return;
                if (!poll.ok) throw new Error('Poll failed');
            }
            const result = await request('sync');
            if ([401,403].includes(result.status)) { stopped = true; setBadge(0); return; }
            if (!result.ok) throw new Error('Sync failed');
            const data = await result.json();
            revision = data.revision;
            const ids = data.unread.map(item => String(item.id));
            try {
                const stored = JSON.parse(localStorage.getItem(key) || '[]');
                if (Array.isArray(stored)) for (const id of stored) known.add(id);
            } catch (_) {}
            const fresh = ids.filter(id => !known.has(id));
            known = new Set(ids);
            try { localStorage.setItem(key, JSON.stringify(ids)); } catch (_) {}
            setBadge(ids.length);
            if (fresh.length) await show(fresh.length);
        } catch (_) { /* Retry after a network or notification error. */ }
        finally {
            running = false;
            if (!stopped) timer = setTimeout(check, 15000);
        }
    };
    window.addEventListener('online', check);
    window.addEventListener('pageshow', check);
    document.addEventListener('visibilitychange', () => { if (!document.hidden) check(); });
    if ('serviceWorker' in navigator) navigator.serviceWorker.addEventListener('message', event => {
        if (event.data?.type === 'communicator-notifications') {
            document.querySelector('button[name=route][value="op=notifications"]')?.click();
        }
    });
    check();
})();
