// Pretends to be foobar2000 with Rimokon Server, for working on the page: node js/webui/tests/fake_server.mjs [port] [steps | buttons]
// With "steps" the volume is like that of a UPnP device, and with "buttons" like that of one which doesn't tell its range.
// It plays nothing, and everything in it is invented.

import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const SOURCE = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'src');
const TYPES = { html: 'text/html; charset=utf-8', js: 'application/javascript', css: 'text/css', svg: 'image/svg+xml', png: 'image/png', webmanifest: 'application/manifest+json' };

// --- Library ---

const FIRST = ['Paper', 'Night', 'Small', 'Copper', 'Field', 'Glass', 'Second', 'Long', 'Harbour', 'Winter', 'Seven', 'Open', 'Émile', 'Quiet', 'Yellow', 'Under', 'Vast', 'Keen', 'Iron', 'Dust', 'Zero', 'Jade', 'Mono', 'Ruby', 'Twin', '99'];
const SECOND = ['Lanterns', 'Ferry', 'Rooms', 'Wire', 'Notes', 'Hours', 'Floor', 'Division', 'Lights', 'Birds', 'Doors', 'Strings'];
const ARTISTS = ['Oskar Lind', 'Mira Holt', 'The Annex', 'Jonas Weir', 'Ama Serra', 'Trio Velasco', 'Keld', 'Nora Blanc', '山田 花', ...FIRST.map((n) => `${n} Quartet`)];
const WORDS = ['Departure', 'Crossing at Two', 'Engine Room', 'Salt', 'The Upper Deck', 'No Signal', 'Lighthouse', 'Slow Water', 'Arrival, and a very long title which does not fit in any row of a phone'];
const GENRES = ['Jazz', 'Ambient', 'Folk', 'Rock'];

const library = [];
for (let i = 0; i < FIRST.length * SECOND.length; i++) {
    const artist = ARTISTS[i * 7 % ARTISTS.length];
    const album = `${FIRST[i % FIRST.length]} ${SECOND[Math.floor(i / FIRST.length)]}`;
    for (let n = 0; n < 9; n++) {
        library.push({
            path: `file://C:\\Music\\${GENRES[i % 4]}\\${artist}\\${album}\\0${n + 1} - ${WORDS[n]}.flac`, subsong: 0, title: WORDS[n], artist, albumArtist: artist, album,
            date: String(1970 + i % 57), discNumber: i % 10 === 3 ? 1 + Math.floor(n / 5) : 1, trackNumber: i % 10 === 3 ? 1 + n % 5 : n + 1,
            duration: 150 + (i * 13 + n * 37) % 300, genre: GENRES[i % 4], composer: ARTISTS[i % 5], label: `Label ${i % 8}`, album_index: i
        });
    }
}

const compare = new Intl.Collator('en').compare;
const withText = (t, words) => words.every((w) => [t.title, t.artist, t.album, t.label ?? ''].some((v) => v.toLowerCase().includes(w)));

function find(q)
{
    const words = (q.query ?? q.search ?? '').toLowerCase().split(' ').filter(Boolean);
    return library.filter((t) => ['genre', 'composer', 'label', 'album'].every((k) => q[k] === undefined || t[k] === q[k])
        && (q.artist === undefined || t.albumArtist === q.artist) && (q.path === undefined || t.path === q.path && !(t.genre === 'Rock' && q.count)) && withText(t, words));
}

function groups(kind, q)
{
    const key = { albums: 'album', artists: 'albumArtist', genres: 'genre', composers: 'composer', labels: 'label' }[kind];
    const found = new Map();
    for (const t of find(q)) {
        const id = kind === 'albums' ? `${t.album}/${t.albumArtist}` : t[key];
        const g = found.get(id) ?? found.set(id, { name: t[key], trackCount: 0, duration: 0, firstTrack: { path: t.path, subsong: 0 }, albums: new Set(), t }).get(id);
        g.trackCount++;
        g.duration += t.duration;
        g.albums.add(t.album);
    }
    return [...found.values()].sort((a, b) => compare(a.name, b.name)).map(({ albums, t, ...g }) =>
        kind === 'albums' ? { ...g, artist: t.albumArtist, date: t.date, index: t.album_index } : { ...g, albumCount: albums.size });
}

// --- Player ---

let nextId = 1;
const newPlaylist = (title, tracks = []) => ({ id: `p${nextId++}`, title, tracks });
const playlists = [newPlaylist('Rimokon', library.slice(0, 48)), newPlaylist('Sunday morning', library.slice(300, 412)), newPlaylist('Everything', library.slice())];
let queue = [{ playlist: playlists[1], index: 4 }, { playlist: playlists[1], index: 20 }, { playlist: playlists[2], index: 30 }];
let current = { playlist: playlists[0], index: 2, position: 34, since: Date.now() };
let state = 'playing';
let volume = { type: 'db', min: -100, max: 0, value: -12.8, isMuted: false };
if (process.argv[3]) volume = { type: 'upDown', min: 0, max: process.argv[3] === 'steps' ? 50 : 0, value: 20, isMuted: false };
let order = 0;
let device = 'speakers';
const listeners = new Set();

const notify = (...names) => { for (const res of listeners) res.write(`data: ${JSON.stringify(Object.fromEntries(names.map((n) => [n, true])))}\n\n`); };
const find_ = (ref) => playlists.find((p) => p.id === ref) ?? playlists[Number(ref)];
const time = (s) => `${Math.floor(s / 60)}:${String(Math.floor(s % 60)).padStart(2, '0')}`;
const format = (t, columns) => columns.map((c) => ({
    '%title%': t.title, '%artist%': t.artist, '%album%': t.album, '%date%': t.date, '%length%': time(t.duration), '%album artist%': t.albumArtist,
    '%tracknumber%': t.trackNumber, '%totaltracks%': 9, '%genre%': t.genre, '%codec%': 'FLAC', '%bitrate%': 901, '%samplerate%': 44100, '%__bitspersample%': 16, '%publisher%': t.label
}[c] ?? '?')).map(String);
const split = (text) => (text ?? '').split(/(?<!\\),/).filter(Boolean);
const now = () => current.position + (state === 'playing' ? (Date.now() - current.since) / 1000 : 0);

function start(playlist, index)
{
    if (!playlist?.tracks[index]) { state = 'stopped'; current = null; } else { current = { playlist, index, position: 0, since: Date.now() }; state = 'playing'; }
    notify('player');
}

function advance()
{
    const item = queue.shift();
    if (item) { start(item.playlist, item.index); return notify('playQueue'); }
    if (current) start(current.playlist, current.index + 1);
}
setInterval(() => { if (current && now() > current.playlist.tracks[current.index].duration) advance(); }, 500);

const playerJson = (columns) => ({
    info: { name: 'foobar2000', title: 'foobar2000', version: '2.24', pluginVersion: '1.1' }, playbackState: state,
    activeItem: current ? { playlistId: current.playlist.id, playlistIndex: playlists.indexOf(current.playlist), index: current.index, position: now(), duration: current.playlist.tracks[current.index].duration, columns: format(current.playlist.tracks[current.index], columns) }
        : { playlistId: '', playlistIndex: -1, index: -1, position: 0, duration: 0, columns: [] },
    volume, permissions: { changePlaylists: true, changeOutput: true, changeClientConfig: true },
    options: [{ id: 'playbackOrder', name: 'Playback order', type: 'enum', value: order, enumNames: ['Default', 'Repeat (playlist)', 'Repeat (track)', 'Random', 'Shuffle (tracks)', 'Shuffle (albums)', 'Shuffle (folders)'] },
        { id: 'stopAfterCurrentTrack', name: 'Stop after current track', type: 'bool', value: false }]
});
const playlistJson = (p, index) => ({ id: p.id, index, title: p.title, isCurrent: index === 0, itemCount: p.tracks.length, totalTime: p.tracks.reduce((s, t) => s + t.duration, 0) });
const queueJson = (columns) => queue.map((q) => ({ playlistId: q.playlist.id, playlistIndex: 0, itemIndex: q.index, columns: format(q.playlist.tracks[q.index], columns) }));

function add(playlist, tracks, { replace, play })
{
    // Like an autoplaylist, which can't be changed
    if (playlist.title === 'Locked') return;
    if (replace) { playlist.tracks.length = 0; queue = queue.filter((q) => q.playlist !== playlist); }
    const first = playlist.tracks.length;
    playlist.tracks.push(...tracks);
    notify('player', 'playlistItems', 'playQueue');
    if (play) start(playlist, first);
}

/** An abstract picture, which is always the same for the same text. Every ninth has none. */
function picture(text)
{
    let n = 7;
    for (const c of text) n = (n * 31 + c.charCodeAt(0)) % 1000003;
    if (n % 9 === 0) return null;
    const color = (k, l) => `hsl(${(n * k) % 360} ${30 + n % 40}% ${l}%)`;
    const shape = [`<circle cx="50" cy="50" r="${15 + n % 25}" fill="${color(3, 65)}"/>`, `<path d="M0 ${30 + n % 40}H100V100H0z" fill="${color(5, 30)}"/>`, `<path d="M10 90L50 ${10 + n % 40}L90 90z" fill="${color(7, 70)}"/>`][n % 3];
    return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" width="400" height="400"><rect width="100" height="100" fill="${color(1, 45)}"/>${shape}</svg>`;
}

function files(folder)
{
    const inside = library.filter((t) => t.path.startsWith(`file://${folder}\\`)).map((t) => t.path.slice(folder.length + 8).split('\\'));
    const names = new Map(inside.map((p) => [p[0], p.length > 1 ? 'D' : 'F']));
    return [...names].map(([name, type]) => ({ name, type, path: `${folder}\\${name}`, size: 1, timestamp: 0 }));
}

const page = (items, q) => ({ offset: Number(q.offset ?? 0), totalCount: items.length, items: items.slice(Number(q.offset ?? 0), Number(q.offset ?? 0) + Number(q.count ?? 100)) });

// With more than one, there is a list of them: node fake_server.mjs 8891 "" roots
const ROOTS = [{ name: 'Music', path: 'C:\\Music', type: 'D' }, ...process.argv[4] ? [{ name: 'Jazz', path: 'C:\\Music\\Jazz', type: 'D' }] : []];

// Files of the genre Rock can't be found by their path, like those which aren't in the library

// --- Requests ---

let pendingDates = 2;
function answer(method, parts, q, body)
{
    const [area, a, b, c] = parts;
    const ok = null;
    const image = (text) => ({ svg: picture(text) });
    if (method === 'GET') {
        if (area === 'query') return {
            ...(q.player && { player: playerJson(split(q.trcolumns)) }), ...(q.playlists && { playlists: playlists.map(playlistJson) }), ...(q.playQueue && { playQueue: queueJson(split(q.qcolumns)) })
        };
        if (area === 'player') return { player: playerJson(split(q.columns)) };
        if (area === 'outputs') return { outputs: { active: { typeId: 'default', deviceId: device }, types: [{ id: 'default', name: 'Default', devices: [{ id: 'speakers', name: 'Speakers' }, { id: 'headphones', name: 'Headphones' }] }] } };
        if (area === 'playlists' && b === 'items') {
            const [offset, count] = c.split(':');
            const result = page(find_(a).tracks, { offset, count });
            return { playlistItems: { ...result, items: result.items.map((t) => ({ columns: format(t, split(q.columns)) })) } };
        }
        if (area === 'artwork') { const t = a === 'current' ? current?.playlist.tracks[current.index] : find_(a).tracks[b]; return t ? image(t.album) : { svg: null }; }
        if (area === 'browser' && a === 'roots') return { pathSeparator: '\\', roots: ROOTS };
        if (area === 'browser' && a === 'entries') return { pathSeparator: '\\', entries: files(q.path) };
        if (area === 'browser' && a === 'artwork') return image(q.path);
        if (area === 'library') {
            if (!a) return { library: { isAvailable: true, isReady: true, revision: 1, features: ['artworkSize', 'folderArtwork', 'recentAlbums', 'labels', 'search'] } };
            if (a === 'artwork') return image(find(q)[0].album);
            if (a === 'tracks') return { tracks: page(find(q), q) };
            if (q.sort === 'added') {
                if (pendingDates-- > 0) return { groups: { offset: 0, totalCount: 0, items: [], pending: { done: 40, total: 312 } } };
                const ages = (i) => i < 3 ? 0 : i < 9 ? 3 : 20 + i;
                return { groups: page(groups('albums', q).sort((x, y) => x.index - y.index).map((g, i) => ({ ...g, added: Math.floor(Date.now() / 1000) - ages(i) * 86400 })), q) };
            }
            return { groups: page(groups(a, q), q) };
        }
    } else {
        if (area === 'player') {
            if (!a) {
                if (body.position !== undefined && current) Object.assign(current, { position: body.position, since: Date.now() });
                if (body.volume !== undefined) volume.value = body.volume;
                if (body.isMuted !== undefined) volume.isMuted = body.isMuted;
                for (const o of body.options ?? []) if (o.id === 'playbackOrder') order = o.value;
                notify('player');
            } else if (a === 'play-pause') {
                if (!current) return start(playlists[0], 0) ?? ok;
                current.position = now();
                current.since = Date.now();
                state = state === 'playing' ? 'paused' : 'playing';
                notify('player');
            } else if (a === 'volume') { setTimeout(() => { volume.value += b === 'up' ? 1 : -1; notify('player'); }, 60);
            } else if (a === 'next') advance();
            else if (a === 'previous' && current) start(current.playlist, Math.max(0, current.index - 1));
            else if (a === 'stop') { state = 'stopped'; current = null; notify('player'); }
            // Like foobar2000, which empties the queue then
            else if (a === 'play') { queue = []; notify('playQueue'); start(find_(b), Number(c)); }
            return ok;
        }
        if (area === 'playqueue') {
            if (a === 'add') queue.push({ playlist: find_(body.plref), index: body.itemIndex });
            if (a === 'remove') queue.splice(body.queueIndex, 1);
            if (a === 'clear') queue = [];
            return notify('playQueue') ?? ok;
        }
        if (area === 'library' && a === 'add') {
            const found = find(body);
            if (!found.length) return { status: 404 };
            return add(find_(body.plref), found, body) ?? ok;
        }
        if (area === 'outputs') { device = body.deviceId; return ok; }
        if (area === 'playlists') {
            if (a === 'add') { playlists.push(newPlaylist(body.title)); notify('playlists'); return playlistJson(playlists.at(-1), playlists.length - 1); }
            if (a === 'remove') { playlists.splice(playlists.indexOf(find_(b)), 1); return notify('playlists') ?? ok; }
            const p = find_(a);
            if (!b) p.title = body.title;
            else if (b === 'clear') p.tracks.length = 0;
            else if (c === 'add') return add(p, library.filter((t) => t.path === `file://${body.items[0]}` || t.path.startsWith(`file://${body.items[0]}\\`)), body) ?? ok;
            else if (c === 'move') {
                const moved = body.items.map((i) => p.tracks[i]);
                const rest = p.tracks.filter((_, i) => !body.items.includes(i));
                rest.splice(body.targetIndex - body.items.filter((i) => i < body.targetIndex).length, 0, ...moved);
                p.tracks = rest;
            } else if (c === 'remove') p.tracks = p.tracks.filter((_, i) => !body.items.includes(i));
            else if (c === 'sort') p.tracks.sort((x, y) => body.random ? Math.random() - .5 : compare(x[body.by.replaceAll('%', '')], y[body.by.replaceAll('%', '')]));
            return notify('player', 'playlistItems', 'playQueue') ?? ok;
        }
    }
    return { status: 404 };
}

const log = [];

const server = http.createServer(async (req, res) => {
    const url = new URL(req.url, 'http://localhost');
    const parts = url.pathname.split('/').slice(1).map(decodeURIComponent);
    if (parts[0] !== 'api') {
        const file = path.join(SOURCE, path.normalize(url.pathname === '/' ? '/index.html' : url.pathname));
        if (!file.startsWith(SOURCE) || !fs.existsSync(file)) return res.writeHead(404).end();
        res.writeHead(200, { 'Content-Type': TYPES[file.split('.').pop()] ?? 'text/plain', 'Cache-Control': 'no-cache' });
        return res.end(fs.readFileSync(file));
    }
    // For tests: every command which came in
    if (parts[1] === 'log') return res.end(JSON.stringify(log.splice(0)));
    if (parts[2] === 'events') {
        res.writeHead(200, { 'Content-Type': 'text/event-stream' });
        listeners.add(res);
        req.on('close', () => listeners.delete(res));
        return res.write('data: {"player":true,"playlists":true,"playlistItems":true,"playQueue":true}\n\n');
    }
    let text = '';
    for await (const chunk of req) text += chunk;
    if (req.method === 'POST') log.push(`${parts.slice(1).join('/')} ${text}`.trim());
    let result;
    // Such as a playlist which doesn't exist
    try { result = answer(req.method, parts.slice(1), Object.fromEntries(url.searchParams), text ? JSON.parse(text) : {}); } catch { result = { status: 404 }; }
    // Making a cover takes a while
    if (url.pathname.includes('artwork')) { log.push(req.url); await new Promise((done) => setTimeout(done, 150)); }
    if (result?.svg === null || result?.status) return res.writeHead(404, { 'Content-Type': 'application/json' }).end('{"error":{"message":"not found"}}');
    if (result?.svg) return res.writeHead(200, { 'Content-Type': 'image/svg+xml' }).end(result.svg);
    if (!result) return res.writeHead(204).end();
    res.writeHead(200, { 'Content-Type': 'application/json' }).end(JSON.stringify(result));
});
server.listen(Number(process.argv[2] ?? 8891), '127.0.0.1', () => console.log(`http://localhost:${server.address().port}`));
