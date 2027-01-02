// The menus for music, the same as in the app

import * as api from './api.js';
import { APP_PLAYLIST, QUEUED_PLAYLIST, plural } from './core.js';
import { activeItem, store } from './store.js';
import { ask, attempt, confirm, menu } from './ui.js';

const added = `Added to “${APP_PLAYLIST}”`;

export const addAndPlay = (music) => attempt(() => api.addToOwn(music, { play: true }), added);
export const enqueue = (music) => attempt(() => api.enqueueMusic(music, false),
    (count) => count === 1 ? 'Added to queue' : `${plural(count, 'track')} added to queue`);
export const playNext = (music) => attempt(() => api.playNext(music),
    ({ count, title }) => (count === 1 ? 'Plays next' : `${plural(count, 'track')} play next`) + (title ? `, in “${title}”` : ''));

/** Plays a random album which matches `filter`. */
export const playRandom = (filter) => attempt(async () => {
    const { artist, name } = await api.randomAlbum(filter);
    await api.addToOwn({ artist, album: name }, { play: true });
    return name;
}, (name) => `Playing “${name || 'Unknown'}”`);

export async function newPlaylist()
{
    const title = await ask('New playlist');
    return title ? attempt(() => api.addPlaylist(title)) : undefined;
}

/** The one which is playing, or goes on after the queue, or else is open in the player. */
function currentPlaylist()
{
    const own = (id) => store.playlists.find((p) => p.id === id && p.title !== QUEUED_PLAYLIST);
    return own(activeItem()?.playlistId) ?? own(api.knownReturn()?.playlistId) ?? own(store.playlists.find((p) => p.isCurrent)?.id);
}

/** A button for it, where there is one. */
export const addToCurrent = () => {
    const playlist = currentPlaylist();
    return playlist && ((music) => add(playlist, music));
};

const add = (playlist, music) => playlist && attempt(() => api.addTo(playlist.id, music),
    (count) => `${plural(count, 'track')} added at the end of “${playlist.title}”`);

export function choosePlaylist(at, music)
{
    // That one is emptied again and again
    const playlists = store.playlists.filter((p) => p.title !== QUEUED_PLAYLIST);
    menu(at, 'Add to playlist', [
        ...playlists.map((p) => [p.title, () => add(p, music)]),
        ['New playlist…', async () => add(await newPlaylist(), music)]
    ]);
}

async function replaceAndPlay(music)
{
    if (await confirm(`Replace everything in “${APP_PLAYLIST}”? The files stay on your computer.`, 'Replace'))
        attempt(() => api.addToOwn(music, { replace: true, play: true }), added);
}

/** The queue is easily taken for the end of the playlist. */
export const QUEUE_HINT = 'Plays once, before the playlist goes on';

/** What can be done with an album, artist, folder, track... `more` are additional items. */
export function musicMenu(at, title, music, more = [])
{
    const current = currentPlaylist();
    menu(at, title || 'Unknown', [
        ['Add and play', () => addAndPlay(music)],
        ['Play next', () => playNext(music)],
        current && ['Add to current playlist', () => add(current, music), undefined, `At the end of “${current.title}”`],
        ['Add to queue', () => enqueue(music), undefined, QUEUE_HINT],
        ['Add to playlist…', () => choosePlaylist(at, music)],
        [`Replace ${APP_PLAYLIST} playlist and play`, () => replaceAndPlay(music)],
        ...more
    ]);
}
