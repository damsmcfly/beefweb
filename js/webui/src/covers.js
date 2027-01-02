// Small covers for lists. Tracks of the same album share one, and they are kept in the browser, as making them takes the player a while.

/** In pixels. The same everywhere, so that a cover which was loaded once is there for all views. */
export const COVER_SIZE = 400;

/** Browsers allow 6 requests at once. One is for live updates, and one has to stay free for commands. */
const PARALLEL = 4;
const MAX_SAVED = 2000;
const MAX_IN_MEMORY = 600;

// --- In memory ---

/** Addresses of pictures by key; null if there is no cover. */
const known = new Map();

function remember(key, blob)
{
    known.set(key, blob && URL.createObjectURL(blob));
    if (known.size > MAX_IN_MEMORY) {
        const [oldest, address] = known.entries().next().value;
        if (address) URL.revokeObjectURL(address);
        known.delete(oldest);
    }
}

// --- Saved in the browser ---

const promised = (request) => new Promise((resolve, reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
});

const database = (async () => {
    const request = indexedDB.open('rimokon', 1);
    request.onupgradeneeded = () => request.result.createObjectStore('covers').createIndex('time', 'time');
    const db = await promised(request);
    const store = db.transaction('covers', 'readwrite').objectStore('covers');
    let extra = await promised(store.count()) - MAX_SAVED;
    if (extra > 0) {
        // The oldest ones
        const cursor = store.index('time').openCursor();
        cursor.onsuccess = () => { if (cursor.result && extra-- > 0) { cursor.result.delete(); cursor.result.continue(); } };
    }
    return db;
})();
// In private windows there may be none. Then covers last until the page is closed.
database.catch(() => {});

const saved = async (mode) => (await database).transaction('covers', mode).objectStore('covers');
const read = async (key) => { try { return (await promised((await saved('readonly')).get(key)))?.blob; } catch { return undefined; } };
const save = async (key, blob) => { try { await promised((await saved('readwrite')).put({ blob, time: Date.now() }, key)); } catch { /* See above */ } };

export const countSaved = async () => { try { return await promised((await saved('readonly')).count()); } catch { return 0; } };

/** For covers that have changed on the computer. */
export async function deleteSaved()
{
    known.clear();
    await promised((await saved('readwrite')).clear());
}

// --- Loading ---

/** What is on its way: key, address, and who wants it. */
const requests = new Map();
const waiting = [];
let running = 0;

function show(el, address)
{
    if (!address) return;
    const img = new Image();
    img.alt = '';
    img.draggable = false;
    img.onload = () => el.classList.add('loaded');
    img.onerror = () => img.remove();
    img.src = address;
    el.append(img);
}

function finish(request, blob)
{
    requests.delete(request.key);
    if (blob !== undefined) remember(request.key, blob);
    for (const el of request.wantedBy) show(el, known.get(request.key));
}

async function next()
{
    while (running < PARALLEL && waiting.length) {
        const request = waiting.shift();
        running++;
        download(request).finally(() => { running--; next(); });
    }
}

async function download(request)
{
    try {
        const response = await fetch(request.url);
        if (!response.ok) return finish(request, response.status === 404 ? null : undefined);
        const blob = await response.blob();
        finish(request, blob);
        save(request.key, blob);
    } catch {
        // It is tried again when it is shown the next time
        finish(request, undefined);
    }
}

async function load(el, { key, url })
{
    if (known.has(key)) return show(el, known.get(key));
    const existing = requests.get(key);
    if (existing) return existing.wantedBy.add(el);
    const request = { key, url, wantedBy: new Set([el]) };
    requests.set(key, request);
    const blob = await read(key);
    if (blob) return finish(request, blob);
    if (!request.wantedBy.size) return requests.delete(key);
    waiting.push(request);
    next();
}

/** It isn't on the screen anymore, so others go first. */
function giveUp({ key }, el)
{
    const request = requests.get(key);
    if (!request?.wantedBy.delete(el) || request.wantedBy.size) return;
    const i = waiting.indexOf(request);
    if (i < 0) return;
    waiting.splice(i, 1);
    requests.delete(key);
}

const sources = new WeakMap();
const loaded = new WeakSet();

/** Starts a little before something comes into view. */
const observer = new IntersectionObserver((entries) => {
    for (const { target, isIntersecting } of entries) {
        if (isIntersecting && !loaded.has(target)) { loaded.add(target); load(target, sources.get(target)); }
        else if (!isIntersecting && loaded.has(target) && !target.querySelector('img')) { loaded.delete(target); giveUp(sources.get(target), target); }
    }
}, { root: document.getElementById('content'), rootMargin: '400px 0px' });

/** Fills `el` with the cover `source`, which has a key and a url, as soon as it can be seen. */
export function showCover(el, source, { now = false } = {})
{
    if (known.has(source.key)) return show(el, known.get(source.key));
    if (now) return load(el, source);
    sources.set(el, source);
    observer.observe(el);
}
