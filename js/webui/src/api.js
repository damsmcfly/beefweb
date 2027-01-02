// The HTTP API of the player. See docs/player-api.yml

import { APP_PLAYLIST, QUEUED_PLAYLIST, column, isSame, isStepped, playlistForNext, returnPoint } from './core.js';
import { COVER_SIZE } from './covers.js';

/** Each queued track takes a request of its own. */
const MAX_QUEUED = 200;
const KNOWN = 'rimokon.returnPoint';

export class ApiError extends Error
{
    constructor(status, message)
    {
        super(message);
        this.status = status;
    }
}

const sleep = (ms) => new Promise((done) => setTimeout(done, ms));
const columns = (list) => list.map((c) => c.replaceAll('\\', '\\\\').replaceAll(',', '\\,')).join(',');

export function url(path, params = {})
{
    const query = Object.entries(params).filter(([, v]) => v !== undefined && v !== null)
        .map(([k, v]) => `${k}=${encodeURIComponent(v)}`).join('&');
    return `/api/${path}${query && '?' + query}`;
}

async function request(path, params, options)
{
    let response;
    try {
        response = await fetch(url(path, params), options);
    } catch {
        throw new ApiError(0, 'Can’t reach foobar2000. Is it running?');
    }
    if (response.ok) return response;
    const body = await response.json().catch(() => null);
    throw new ApiError(response.status, body?.error?.message || `The player answered with error ${response.status}`);
}

const get = async (path, params) => (await request(path, params)).json();

const post = (path, body) => request(path, {}, {
    method: 'POST',
    ...(body && { headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) })
});

// --- State ---

const TRACK_COLUMNS = ['%title%', '%artist%', '%album%', '%length%', '%album artist%'];
/** The same places, but with the date instead of the length. */
const ACTIVE_COLUMNS = ['%title%', '%artist%', '%album%', '%date%', '%album artist%'];

export const query = (...names) => get('query', {
    ...(names.includes('player') && { player: true, trcolumns: columns(ACTIVE_COLUMNS) }),
    ...(names.includes('playlists') && { playlists: true }),
    ...(names.includes('playQueue') && { playQueue: true, qcolumns: columns(TRACK_COLUMNS) })
});

export const activeColumns = async (list) => (await get('player', { columns: columns(list) })).player.activeItem?.columns ?? [];

/** Tells which parts of the state have changed. Connects again by itself. */
export function listen(onOpen, onChange, onLost)
{
    let source;
    const connect = () => {
        source = new EventSource(url('query/events', { player: true, playlists: true, playlistItems: true, playQueue: true }));
        source.onopen = onOpen;
        source.onmessage = (e) => onChange(Object.entries(JSON.parse(e.data)).filter(([, v]) => v).map(([k]) => k));
        source.onerror = () => {
            onLost();
            source.close();
            setTimeout(connect, 2000);
        };
    };
    connect();
}

// --- Player ---

export const playPause = () => post('player/play-pause');
export const stop = () => post('player/stop');
export const next = () => post('player/next');
export const previous = () => post('player/previous');
export const volumeUp = () => post('player/volume/up');
export const volumeDown = () => post('player/volume/down');
export const setPlayer = (values) => post('player', values);

/**
 * Brings a stepped volume to the target with single steps, each confirmed before the next, so that a slow device never
 * ends up louder than asked. `target` may change on the way.
 */
export async function stepVolume(target)
{
    const read = async () => (await get('player')).player.volume;
    let volume = await read();
    let step = 0;
    for (let i = 0; i < 300; i++) {
        const before = volume.value;
        const distance = target() - before;
        if (!isStepped(volume) || Math.abs(distance) <= step / 2) return;
        await (distance > 0 ? volumeUp() : volumeDown());
        const deadline = performance.now() + 1500;
        for (;;) {
            volume = await read();
            if (volume.value !== before) break;
            if (performance.now() > deadline) return;
            await sleep(30);
        }
        step = Math.abs(volume.value - before);
    }
}

export const setOption = (id, value) => post('player', { options: [{ id, value }] });

export const outputs = async () => (await get('outputs')).outputs;
export const setOutput = (typeId, deviceId) => post('outputs/active', { typeId, deviceId });

/** In full size. `key` makes the browser load it again when the track changes. */
export const currentArtwork = (key) => url('artwork/current', { track: key });

// Small covers, for showCover. The key is the same for all tracks of an album, wherever they are found.

const coverKey = (artist, album, title) => album ? `album\n${artist}\n${album}` : `track\n${artist}\n${title}`;

/** `columns` are those of TRACK_COLUMNS. */
export function trackCover(playlistId, index, columns)
{
    const c = (i) => column(columns, i);
    return { key: coverKey(c(4) || c(1), c(2), c(0)), url: url(`artwork/${encodeURIComponent(playlistId)}/${index}`, { size: COVER_SIZE }) };
}

const libraryUrl = ({ path, subsong }) => url('library/artwork', { path, subsong, size: COVER_SIZE });
export const libraryTrackCover = (track) => ({ key: coverKey(track.albumArtist || track.artist, track.album, track.title), url: libraryUrl(track) });
export const albumCover = (album) => ({ key: coverKey(album.artist, album.name, album.firstTrack.path), url: libraryUrl(album.firstTrack) });
export const artistCover = (artist) => ({ key: `artist\n${artist.name}`, url: libraryUrl(artist.firstTrack) });
export const folderCover = (path) => ({ key: `folder\n${path}`, url: url('browser/artwork', { path, size: COVER_SIZE }) });

// --- Playlists ---

const playlistPath = (id) => `playlists/${encodeURIComponent(id)}`;

export const playlistItems = async (id, offset, count) => (await get(`${playlistPath(id)}/items/${offset}:${count}`, {
    columns: columns(TRACK_COLUMNS)
})).playlistItems;

export const addPlaylist = async (title) => (await post('playlists/add', { title })).json();
export const renamePlaylist = (id, title) => post(playlistPath(id), { title });
export const removePlaylist = (id) => post(`playlists/remove/${encodeURIComponent(id)}`);
export const clearPlaylist = (id) => post(`${playlistPath(id)}/clear`);
export const sortPlaylist = (id, by) => post(`${playlistPath(id)}/items/sort`, by ? { by } : { random: true });
export const removeTracks = (id, items) => post(`${playlistPath(id)}/items/remove`, { items });

const start = (id, index) => post(`player/play/${encodeURIComponent(id)}/${index}`);

/** Plays a track the user picked, which makes a return to the previous one pointless. */
export const playItem = (id, index) => alone(async () => {
    await start(id, index);
    await dropReturn();
});

async function playlistNamed(title)
{
    const { playlists } = await query('playlists');
    return playlists.find((p) => p.title === title) ?? addPlaylist(title);
}

// --- Media library and folders ---

export const libraryInfo = async () => (await get('library')).library;
export const libraryGroups = async (kind, params) => (await get(`library/${kind}`, params)).groups;
export const libraryTracks = async (params) => (await get('library/tracks', params)).tracks;

export const roots = () => get('browser/roots');
export const entries = async (path) => (await get('browser/entries', { path })).entries;

// --- Adding music ---
// `music` is either { folder } for a folder or file, or a filter for the media library

const addMusic = (plref, music, { replace = false, play = false, wait = false }) => music.folder
    // A big folder takes a while: let the player finish in the background, unless we have to wait for it
    ? post(`${playlistPath(plref)}/items/add`, { items: [music.folder], replace, play, async: !wait })
    : post('library/add', { plref, replace, play, ...music });

/** Adds music to the end of a playlist. Returns the number of tracks. */
export const addTo = (id, music) => alone(async () => {
    const count = async () => (await query('playlists')).playlists.find((p) => p.id === id)?.itemCount ?? 0;
    const before = await count();
    await addMusic(id, music, { wait: true });
    const added = await count() - before;
    // The player doesn't say why, for example if it is an autoplaylist
    if (added <= 0) throw new Error('Nothing was added. Maybe this playlist can’t be changed, or there is no music in here.');
    return added;
});

/** Adds music to the playlist called Rimokon. */
export const addToOwn = (music, { replace = false, play = false } = {}) => alone(async () => {
    const playlist = await playlistNamed(APP_PLAYLIST);
    if (play) await dropReturn();
    await addMusic(playlist.id, music, { replace, play });
});

/** Any album that matches `filter`. */
export async function randomAlbum(filter)
{
    const { totalCount } = await libraryGroups('albums', { ...filter, offset: 0, count: 1 });
    const offset = Math.floor(Math.random() * totalCount);
    const { items } = await libraryGroups('albums', { ...filter, offset, count: 1 });
    if (!items.length) throw new Error('No album found');
    return items[0];
}

// --- Queue ---
// Players can only add to the end of the queue, and go on from its last track. What is different here works as in the app.

/** Longer operations on the queue must not get mixed up. */
let last = Promise.resolve();
function alone(action)
{
    const result = last.then(action);
    last = result.catch(() => {});
    return result;
}

/** The track at the end of the queue which leads back to the playlist, if we have put one there. */
export function knownReturn()
{
    try { return JSON.parse(localStorage.getItem(KNOWN)); } catch { return null; }
}

function rememberReturn(point)
{
    try { localStorage.setItem(KNOWN, JSON.stringify(point)); } catch { /* It is only shown as a part of the queue then */ }
}

const queue = async () => (await query('playQueue')).playQueue;
const enqueueItem = ({ playlistId, itemIndex }) => post('playqueue/add', { plref: playlistId, itemIndex });
const removeAt = (queueIndex) => post('playqueue/remove', { queueIndex });

async function dropReturn()
{
    const known = knownReturn();
    if (!known) return;
    const items = await queue();
    if (items.length === 1 && isSame(items[0], known)) await removeAt(0);
}

function checkQueue(items)
{
    if (items.some((q) => !q.playlistId || q.itemIndex < 0)) throw new Error('The queue contains a track which is no longer in a playlist');
}

/** Both have to be the same before position `first`. */
async function replaceQueue(before, wanted, first)
{
    const changed = wanted.slice(first);
    checkQueue(changed);
    for (let i = before.length - 1; i >= first; i--) await removeAt(i);
    for (const item of changed) await enqueueItem(item);
}

/** Queues tracks, and makes the playlist go on afterwards where the queue interrupted it. */
async function enqueueAndReturn(tracks, { next, isElsewhere })
{
    const now = await query('player', 'playlists', 'playQueue');
    const old = isSame(knownReturn(), now.playQueue.at(-1)) ? knownReturn() : null;
    const waiting = old ? now.playQueue.slice(0, -1) : now.playQueue;
    const real = next ? [...tracks, ...waiting] : [...waiting, ...tracks];
    const isFirst = next && waiting.length > 0;
    if (isFirst) checkQueue(real);
    const point = returnPoint(now, old, real, isElsewhere);
    rememberReturn(point);
    if (isFirst) return replaceQueue(now.playQueue, point ? [...real, point] : real, 0);
    if (old) await removeAt(now.playQueue.length - 1);
    for (const track of tracks) await enqueueItem(track);
    if (point) await enqueueItem(point);
}

export const enqueueItems = (playlistId, itemIndex, next) =>
    alone(() => enqueueAndReturn([{ playlistId, itemIndex }], { next, isElsewhere: false }));

/** Queues music which isn't in any playlist yet, which the player needs. Returns the number of tracks. */
export const enqueueMusic = (music, next) => alone(() => enqueueNow(music, next));

async function enqueueNow(music, next)
{
    const tooMany = (count) => new Error(`${count} tracks are too many for the queue. It takes up to ${MAX_QUEUED} at once.`);
    if (!music.folder && !music.path) {
        const { totalCount } = await libraryTracks({ ...music, offset: 0, count: 1 });
        if (totalCount > MAX_QUEUED) throw tooMany(totalCount);
    }
    const helper = await playlistNamed(QUEUED_PLAYLIST);
    const now = await query('player', 'playQueue');
    // Otherwise what is in there isn't needed anymore
    const isBusy = now.player.activeItem?.playlistId === helper.id || now.playQueue.some((q) => q.playlistId === helper.id);
    const before = isBusy ? helper.itemCount : 0;
    await addMusic(helper.id, music, { replace: !isBusy, wait: true });
    const after = (await query('playlists')).playlists.find((p) => p.id === helper.id)?.itemCount ?? 0;
    const count = after - before;
    if (count <= 0) throw new Error('No music found here');
    const added = Array.from({ length: count }, (_, i) => before + i);
    if (count > MAX_QUEUED) {
        await removeTracks(helper.id, added);
        throw tooMany(count);
    }
    await enqueueAndReturn(added.map((itemIndex) => ({ playlistId: helper.id, itemIndex })), { next, isElsewhere: true });
    return count;
}

/**
 * Puts music into the playlist which is playing, after the current track, or into the queue where that isn't possible.
 * Returns the number of tracks, and the title of the playlist if it was the playlist.
 */
export const playNext = (music) => alone(async () => {
    const playlist = playlistForNext(await query('player', 'playlists', 'playQueue'));
    if (!playlist) return { count: await enqueueNow(music, true) };
    const before = playlist.itemCount;
    await addMusic(playlist.id, music, { wait: true });
    const { player, playlists } = await query('player', 'playlists');
    const after = playlists.find((p) => p.id === playlist.id)?.itemCount ?? 0;
    // Some playlists can't be changed, such as autoplaylists, and the player doesn't say so
    if (after <= before) return { count: await enqueueNow(music, true) };
    const items = Array.from({ length: after - before }, (_, i) => before + i);
    // The player may be at another track by now
    const item = player.activeItem;
    const targetIndex = item?.playlistId === playlist.id && item.index >= 0 ? item.index + 1 : before;
    if (targetIndex < before) await post(`${playlistPath(playlist.id)}/items/move`, { items, targetIndex });
    return { count: items.length, title: playlist.title };
});

/** Makes the queue contain `wanted`. Returns false if there was nothing to do. */
async function correctQueue(wanted)
{
    const now = await queue();
    let found = 0;
    const extra = [];
    now.forEach((item, i) => { if (isSame(item, wanted[found])) found++; else extra.push(i); });
    if (found === wanted.length) {
        for (const i of extra.reverse()) await removeAt(i);
        return extra.length > 0;
    }
    await post('playqueue/clear');
    for (const item of wanted) if (item.playlistId && item.itemIndex >= 0) await enqueueItem(item);
    return true;
}

const changed = () => new Error('The queue has just changed. Please try again.');

/**
 * Plays a track of the queue and takes it out, together with the ones before it. Starting a track may empty the queue or
 * leave it alone, depending on the player. So this looks at the outcome and corrects it. `expected` is what the user saw.
 */
export const playFromQueue = (position, expected) => alone(async () => {
    const before = await queue();
    const item = before[position];
    if (!isSame(item, expected)) throw changed();
    if (!item.playlistId || item.itemIndex < 0) throw new Error('This track is no longer in a playlist');
    await start(item.playlistId, item.itemIndex);
    for (let i = 0; i < 4; i++) {
        await sleep(250);
        if (!await correctQueue(before.slice(position + 1))) return;
    }
});

export const removeFromQueue = (position, expected) => alone(async () => {
    if (!isSame((await queue())[position], expected)) throw changed();
    await removeAt(position);
});

/** Empties the queue, but still returns to the playlist if a queued track is playing right now. */
export const clearQueue = () => alone(async () => {
    const known = knownReturn();
    const { player, playQueue } = await query('player', 'playQueue');
    const item = player.activeItem;
    await post('playqueue/clear');
    const isNext = item?.playlistId === known?.playlistId && item?.index === known?.itemIndex - 1;
    if (isSame(known, playQueue.at(-1)) && item?.index >= 0 && !isNext) await enqueueItem(known);
});
