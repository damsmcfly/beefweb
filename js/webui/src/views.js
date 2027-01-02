// The views. Each gets a context and fills `root`. It may return functions: update(changes) and destroy().

import * as api from './api.js';
import * as actions from './actions.js';
import {
    DETAIL_COLUMNS, alphabet, column, fileKey, folderEntries, formatLength, formatTime, isSame, joined, periodOf,
    plural, titlesOf, trackDetails, trail, yearOf
} from './core.js';
import { countSaved, deleteSaved } from './covers.js';
import { activeItem, changeSettings, go, store } from './store.js';
import { TONES, accentOf, contrast, readable, themesFor } from './themes.js';
import { LongList, ask, attempt, button, confirm, cover, h, icon, iconButton, isBug, menu, popup } from './ui.js';

const KINDS = {
    albums: { title: 'Albums', icon: 'album' },
    artists: { title: 'Artists', icon: 'person', key: 'artist' },
    genres: { title: 'Genres', icon: 'genres', key: 'genre' },
    styles: { title: 'Styles', icon: 'style', key: 'style' },
    composers: { title: 'Composers', icon: 'composer', key: 'composer' },
    labels: { title: 'Labels', icon: 'label', key: 'label' }
};

/** What is in the menu of media, in the order of the app. */
export const MEDIA = [
    ['recent', 'Recently added', 'recent'],
    ...Object.entries(KINDS).map(([name, kind]) => [name, kind.title, kind.icon]),
    ['folders', 'Folders', 'folder']
];

export const link = (view, params) => {
    const query = new URLSearchParams(Object.entries(params ?? {}).filter(([, v]) => v !== undefined)).toString();
    return `#/${view}${query && '?' + query}`;
};

const filterOf = (params) => Object.fromEntries(['artist', 'album', 'genre', 'style', 'composer', 'label']
    .filter((name) => params.has(name)).map((name) => [name, params.get(name)]));

const nameOf = (text) => text || 'Unknown';

// --- Parts which several views use ---

function heading(title, { details, back, buttons = [] } = {})
{
    return h('div', { class: 'heading' },
        back && iconButton('back', 'Back', () => history.back()),
        h('div', { class: 'heading-text' }, h('h1', {}, title), details),
        ...buttons);
}

/** With `busy` there is the same wave as in the app, for anything that takes care of itself if the user waits. */
function message(text, { busy } = {})
{
    return h('div', { class: busy ? 'message busy' : 'message', role: 'status' },
        busy && h('span', { class: 'wave', 'aria-hidden': 'true' }, [0, 1, 2, 3, 4].map(() => h('i'))), text);
}

const details = (text) => h('div', { class: 'dim small one-line' }, text);

/** Moves like an equalizer while music is playing, on the cover of the current track. */
const bars = () => h('span', { class: 'bars', 'aria-hidden': 'true', style: `--since:-${Math.round(performance.now())}ms` }, h('i'), h('i'), h('i'));

/** A row with a picture, two lines of text and a button. */
function row({ picture, number, title, text, side, onclick, href, action, isActive, oncontextmenu })
{
    if (isActive) picture?.append(bars());
    const content = [
        number !== undefined && h('span', { class: 'number' }, String(number)), picture,
        h('span', { class: 'row-text' }, h('span', { class: 'one-line' }, title), text && h('span', { class: 'dim small one-line' }, text)),
        side && h('span', { class: 'dim small side' }, side)
    ];
    return h('div', { class: isActive ? 'row active' : 'row', oncontextmenu },
        href ? h('a', { class: 'row-main', href }, content) : h('button', { type: 'button', class: 'row-main', onclick }, content),
        action);
}

const contextMenu = (show) => (e) => { e.preventDefault(); show(e); };

function albumCard(album)
{
    const music = { artist: album.artist, album: album.name };
    const show = (e) => actions.musicMenu(e, album.name, music,
        album.artist ? [['Go to artist', () => go(link('artist', { artist: album.artist }))]] : []);
    return card({
        href: link('album', music), title: nameOf(album.name), text: joined(album.artist, yearOf(album.date)),
        src: api.albumCover(album), placeholder: 'album', show, play: () => actions.addAndPlay(music)
    });
}

function card({ href, title, text, src, placeholder, show, play })
{
    return h('div', { class: 'card', oncontextmenu: contextMenu(show) },
        h('a', { href, title }, cover(src, placeholder),
            h('span', { class: 'card-title one-line' }, title), h('span', { class: 'dim small one-line' }, text)),
        h('div', { class: 'card-buttons' },
            h('button', { type: 'button', class: 'round', 'aria-label': `Add ${title}`, title: 'Add', onclick: show }, icon('add')),
            h('button', { type: 'button', class: 'round primary', 'aria-label': `Play ${title}`, title: 'Add and play', onclick: play }, icon('play', 26))));
}

const cardWidth = (width) => width < 600 ? 140 : width > 1500 ? 190 : 160;

/** An artist, genre, style, composer or label. */
function groupItem(kind, group)
{
    const { key, icon: placeholder } = KINDS[kind];
    const music = { [key]: group.name };
    const href = link(group.albumCount ? kind.slice(0, -1) : 'tracks', music);
    const text = joined(group.albumCount && plural(group.albumCount, 'album'), plural(group.trackCount, 'track'));
    const title = nameOf(group.name);
    const show = (e) => actions.musicMenu(e, group.name, music, [['Show all tracks', () => go(link('tracks', music))]]);
    if (kind === 'artists') {
        return card({
            href, title, text, show, placeholder, play: () => actions.addAndPlay(music), src: api.artistCover(group)
        });
    }
    return row({
        picture: h('span', { class: 'cover' }, icon(placeholder)), title, text, href,
        action: iconButton('add', `Add ${title}`, show), oncontextmenu: contextMenu(show)
    });
}

function trackRow(track, { number, showAlbum = true } = {})
{
    const music = { path: track.path, subsong: track.subsong };
    const title = nameOf(track.title);
    const albumArtist = track.albumArtist || track.artist;
    const show = (e) => actions.musicMenu(e, title, music, showAlbum ? [
        track.album && ['Go to album', () => go(link('album', { artist: albumArtist, album: track.album }))],
        albumArtist && ['Go to artist', () => go(link('artist', { artist: albumArtist }))]
    ] : []);
    return row({
        number, picture: showAlbum && cover(api.libraryTrackCover(track), 'note'), title, onclick: show,
        text: showAlbum ? joined(track.artist, track.album) : track.artist === track.albumArtist ? '' : track.artist,
        side: track.duration > 0 ? formatTime(track.duration) : '',
        action: iconButton('add', `Add ${title}`, show), oncontextmenu: contextMenu(show)
    });
}

function grid(items, render)
{
    return h('div', { class: 'grid' }, items.map(render));
}

// --- Media library ---

/** Lists are kept until the library changes, so that going back is immediate. */
const cache = new Map();
let revision;

/** Waits until the media library is there. Returns false if it isn't, and says why. */
async function libraryReady(ctx, place)
{
    for (;;) {
        const info = await api.libraryInfo();
        if (!ctx.isCurrent()) return false;
        if (info.revision !== revision) cache.clear();
        revision = info.revision;
        if (info.isAvailable && info.isReady) return true;
        if (!info.isAvailable) {
            place.replaceChildren(message('foobar2000’s media library is empty. Add your music folders in its preferences, under Media Library.'));
            return false;
        }
        place.replaceChildren(message('foobar2000 is still loading its media library…', { busy: true }));
        await new Promise((done) => setTimeout(done, 2000));
        if (!ctx.isCurrent()) return false;
    }
}

/** All items of a list. Calls `show` with the first part as soon as it is there, and again when it is complete. */
async function loadAll(key, load, show)
{
    let items = cache.get(key);
    if (items) return show(items, true);
    items = [];
    const wasRevision = revision;
    for (;;) {
        const page = await load(items.length, items.length ? 5000 : 500);
        const isFirst = items.length === 0;
        items = items.concat(page.items);
        const isDone = page.items.length === 0 || items.length >= page.totalCount;
        if (isDone && wasRevision === revision) cache.set(key, items);
        if (isFirst || isDone) if (show(items, isDone) === false) return;
        if (isDone) return;
    }
}

/** Runs the asynchronous part of a view, and shows what went wrong. */
function load(ctx, place, action)
{
    place.replaceChildren(message('Loading…', { busy: true }));
    action().catch((e) => {
        if (!ctx.isCurrent()) return;
        if (isBug(e)) console.error(e);
        place.replaceChildren(message(e.status === 404 ? 'This view needs Rimokon Server on your computer.' : e.message),
            h('div', { class: 'center' }, button('Try again', () => load(ctx, place, action))));
    });
}

const randomButton = (filter) => button('Random', () => actions.playRandom(filter), { icon: 'dice' });

/** A long list with an alphabetical index. */
function indexedList(ctx, place, items, { render, name, card, height })
{
    const list = new LongList(ctx.scroller, { count: items.length, render, card, height });
    const index = h('div', { class: 'index', role: 'group', 'aria-label': 'Alphabetical index' });
    place.replaceChildren(h('div', { class: 'with-index' }, list.el, index));
    return {
        list,
        showIndex(all) {
            const letters = name ? alphabet(all.map(name)) : [];
            index.replaceChildren(...letters.map(([letter, i]) => h('button', { type: 'button', onclick: () => list.scrollTo(i) }, letter)));
            index.hidden = letters.length === 0;
            list.update();
        }
    };
}

/** Albums, artists and so on, or those which match a filter. */
function groups(kind, { title, filter = {}, isTop } = {})
{
    return (ctx) => {
        const count = details(' ');
        const place = h('div');
        let shown;
        const isGrid = kind === 'albums' || kind === 'artists';
        const show = (e) => actions.musicMenu(e, title, filter, [['Show all tracks', () => go(link('tracks', filter))]]);
        ctx.root.append(heading(title ?? KINDS[kind].title, {
            details: count, back: !isTop,
            buttons: [kind === 'albums' && randomButton(filter), !isTop && iconButton('add', 'Add', show)].filter(Boolean)
        }), place);
        load(ctx, place, async () => {
            if (!await libraryReady(ctx, place)) return;
            await loadAll(JSON.stringify([kind, filter]), (offset, n) => api.libraryGroups(kind, { ...filter, offset, count: n }), (items, isDone) => {
                if (!ctx.isCurrent()) return false;
                if (!items.length) {
                    place.replaceChildren(message({
                        labels: 'No labels found. They come from the tags PUBLISHER, LABEL or ORGANIZATION of your files.',
                        styles: 'No styles found. They come from the tag STYLE of your files.'
                    }[kind] ?? 'Nothing here'));
                    return;
                }
                count.textContent = isDone ? plural(items.length, kind.slice(0, -1)) : 'Loading…';
                shown?.list.destroy();
                shown = indexedList(ctx, place, items, {
                    render: (i) => kind === 'albums' ? albumCard(items[i]) : groupItem(kind, items[i]),
                    name: (item) => item.name, card: isGrid && cardWidth
                });
                shown.showIndex(isDone ? items : []);
                if (isDone) ctx.restore();
            });
        });
        return { destroy: () => shown?.list.destroy() };
    };
}

const onePage = (key) => (ctx) => {
    const name = ctx.params.get(key) ?? '';
    return groups('albums', { title: nameOf(name), filter: { [key]: name } })(ctx);
};

function tracks(ctx)
{
    const filter = filterOf(ctx.params);
    const title = nameOf(Object.values(filter).at(-1));
    const count = details(' ');
    const place = h('div');
    let shown;
    ctx.root.append(heading(title, {
        details: count, back: true, buttons: [iconButton('add', 'Add', (e) => actions.musicMenu(e, title, filter))]
    }), place);
    load(ctx, place, async () => {
        if (!await libraryReady(ctx, place)) return;
        await loadAll(JSON.stringify(['tracks', filter]), (offset, n) => api.libraryTracks({ ...filter, offset, count: n }), (items, isDone) => {
            if (!ctx.isCurrent()) return false;
            count.textContent = isDone ? plural(items.length, 'track') : 'Loading…';
            shown?.list.destroy();
            shown = indexedList(ctx, place, items, { render: (i) => trackRow(items[i]) });
            shown.showIndex([]);
            if (isDone) ctx.restore();
        });
    });
    return { destroy: () => shown?.list.destroy() };
}

/** The top of an album, or of a folder which looks like one. */
function albumHead({ source, title, artist, text, music })
{
    const addToCurrent = actions.addToCurrent();
    return h('div', { class: 'album-head' },
        cover(source),
        h('div', { class: 'album-text' },
            h('h1', {}, title),
            artist && h('a', { class: 'accent', href: link('artist', { artist }) }, artist),
            h('div', { class: 'dim' }, text),
            h('div', { class: 'buttons' },
                button('Play', () => actions.addAndPlay(music), { icon: 'play', primary: true }),
                button('Play next', () => actions.playNext(music)),
                addToCurrent && button('Add to current playlist', () => addToCurrent(music)),
                iconButton('more', 'More', (e) => actions.musicMenu(e, title, music)))));
}

const albumFacts = (tracks) => joined(yearOf(tracks[0].date), plural(tracks.length, 'track'),
    formatLength(tracks.reduce((sum, t) => sum + Math.max(0, t.duration), 0)));

function album(ctx)
{
    const music = filterOf(ctx.params);
    const place = h('div');
    ctx.root.append(place);
    load(ctx, place, async () => {
        if (!await libraryReady(ctx, place)) return;
        await loadAll(JSON.stringify(['tracks', music]), (offset, n) => api.libraryTracks({ ...music, offset, count: n }), (items, isDone) => {
            if (!ctx.isCurrent()) return false;
            if (!isDone) return;
            if (!items.length) return place.replaceChildren(heading(nameOf(music.album), { back: true }), message('Nothing here'));
            const discs = new Set(items.map((t) => t.discNumber)).size > 1;
            let disc;
            place.replaceChildren(
                albumHead({
                    source: api.albumCover({ artist: music.artist ?? '', name: music.album, firstTrack: items[0] }),
                    title: nameOf(music.album), artist: music.artist, text: albumFacts(items), music
                }),
                h('div', { class: 'rows compact' }, items.flatMap((track) => {
                    const isNew = discs && track.discNumber !== disc;
                    disc = track.discNumber;
                    return [isNew && h('h2', {}, `Disc ${disc || '?'}`), trackRow(track, { number: track.trackNumber || '', showAlbum: false })];
                }).filter(Boolean)));
            ctx.restore();
        });
    });
}

function recent(ctx)
{
    const place = h('div');
    ctx.root.append(heading('Recently added', { buttons: [randomButton({})] }), place);
    load(ctx, place, async () => {
        if (!await libraryReady(ctx, place)) return;
        let page;
        for (;;) {
            page = await api.libraryGroups('albums', { sort: 'added', offset: 0, count: 300 });
            if (!ctx.isCurrent()) return;
            if (!page.pending) break;
            const percent = Math.floor(100 * page.pending.done / Math.max(1, page.pending.total));
            place.replaceChildren(message(`Reading the dates of your albums: ${percent} %`, { busy: true }));
            await new Promise((done) => setTimeout(done, 1500));
            if (!ctx.isCurrent()) return;
        }
        const periods = new Map();
        for (const item of page.items) {
            const period = periodOf(item.added);
            periods.set(period, [...periods.get(period) ?? [], item]);
        }
        place.replaceChildren(...page.items.length
            ? [...periods].flatMap(([period, items]) => [h('h2', {}, period), grid(items, albumCard)])
            : [message('Nothing here')]);
        ctx.restore();
    });
}

function search(ctx)
{
    const text = (ctx.params.get('q') ?? '').trim();
    const place = h('div');
    ctx.root.append(heading('Search'), place);
    if (!text) return place.append(message('Search all tags in the whole library. The queries of foobar2000 work as well, such as %date% GREATER 2020.'));
    load(ctx, place, async () => {
        if (!await libraryReady(ctx, place)) return;
        const [artists, named, labels, songs] = await Promise.all([
            api.libraryGroups('artists', { query: text, offset: 0, count: 12 }),
            api.libraryGroups('albums', { query: text, offset: 0, count: 30 }),
            api.libraryGroups('labels', { query: text, offset: 0, count: 12 }),
            api.libraryTracks({ search: text, offset: 0, count: 200 })
        ]);
        // If none has this name, those of the tracks are the next best
        const albums = named.items.length || !songs.items.length ? named : await api.libraryGroups('albums', { search: text, offset: 0, count: 30 });
        if (!ctx.isCurrent()) return;
        const part = (title, items, show) => items.length ? [h('h2', {}, title), show(items)] : [];
        const found = [
            ...part('Artists', artists.items, (items) => grid(items, (item) => groupItem('artists', item))),
            ...part('Albums', albums.items, (items) => grid(items, albumCard)),
            ...part('Labels', labels.items, (items) => grid(items, (item) => groupItem('labels', item))),
            ...part('Tracks', songs.items, (items) => h('div', { class: 'rows' }, items.map((t) => trackRow(t))))
        ];
        place.replaceChildren(...found.length ? found : [message('No matching tracks')]);
        ctx.restore();
    });
}

// --- Folders ---

/** More files than this are rather a collection than an album. */
const MAX_ALBUM = 200;

/** What the media library knows about the files of a folder, by their keys. Empty if they aren't in there. */
async function tagsOf(songs)
{
    try {
        const { path } = songs[0];
        let [first] = (await api.libraryTracks({ path: `file://${path}`, count: 1 })).items;
        if (!first) [first] = (await api.libraryTracks({ path, count: 1 })).items;
        if (!first) return new Map();
        const found = first.album ? (await api.libraryTracks({ album: first.album, count: 1000 })).items : [first];
        const tags = new Map();
        // A file with several tracks inside has no title of its own
        for (const track of found) tags.set(fileKey(track.path), tags.has(fileKey(track.path)) ? null : track);
        return tags;
    } catch {
        return new Map();
    }
}

/** A folder with the songs of an album, which looks like the album. */
function folderAlbum(ctx, { name, path, folders, songs, renderFolder })
{
    const el = h('div');
    const music = { folder: path };
    const names = titlesOf(songs.map((s) => s.name));

    const show = (tags) => {
        const tracks = songs.map((s) => tags.get(fileKey(s.path)));
        const isAlbum = tracks.every((t) => t && t.album && t.album === tracks[0].album);
        const artists = new Set(tracks.map((t) => t && (t.albumArtist || t.artist)));
        const artist = isAlbum && artists.size === 1 ? [...artists][0] : '';
        el.replaceChildren(
            albumHead({
                source: isAlbum ? api.albumCover({ artist, name: tracks[0].album, firstTrack: tracks[0] }) : api.folderCover(path),
                title: isAlbum ? tracks[0].album : name, artist, text: isAlbum ? albumFacts(tracks) : plural(songs.length, 'track'), music
            }),
            ...folders.length ? [h('div', { class: 'rows' }, folders.map(renderFolder))] : [],
            h('div', { class: 'rows compact' }, songs.map((song, i) => {
                const track = tracks[i];
                const title = track?.title || names[i].title;
                const menuOf = (e) => actions.musicMenu(e, title, { folder: song.path });
                return row({
                    number: (track?.trackNumber || names[i].number) ?? '', title, text: track && track.artist !== artist ? track.artist : '',
                    side: track?.duration > 0 ? formatTime(track.duration) : '', onclick: menuOf,
                    action: iconButton('add', `Add ${title}`, menuOf), oncontextmenu: contextMenu(menuOf)
                });
            })));
    };

    // The library answers at once, unless it has to be read first. The names of the files are there in any case.
    const tags = tagsOf(songs);
    const late = new Promise((done) => setTimeout(done, 400));
    return Promise.race([tags, late]).then((found) => {
        show(found ?? new Map());
        if (!found) tags.then((t) => { if (ctx.isCurrent() && t.size) show(t); });
        return el;
    });
}

/** The way to the current folder, with a badge for each step. On phones, “…” stands for all but the last two. */
function breadcrumb(steps)
{
    const isLong = steps.length > 3;
    const separator = (name) => h('span', { class: name, 'aria-hidden': 'true' }, '›');
    const hidden = steps.slice(0, -2);
    return h('nav', { class: isLong ? 'trail long' : 'trail', 'aria-label': 'Folders' },
        isLong && h('button', {
            type: 'button', class: 'badge rest', 'aria-label': 'Folders above',
            onclick: (e) => menu(e, 'Folders above', hidden.map((s) => [s.name, () => go(s.href)]))
        }, '…'),
        steps.map((step, i) => {
            const name = isLong && i < hidden.length ? ' early' : '';
            return [
                i > 0 && separator(`dim${i < hidden.length ? name : ''}`),
                i < steps.length - 1 ? h('a', { class: `badge${name}`, href: step.href, title: step.name }, step.name)
                    : h('span', { class: 'badge', 'aria-current': 'page', title: step.name }, step.name)
            ];
        }));
}

function folders(ctx)
{
    const asked = ctx.params.get('path');
    const place = h('div');
    const head = h('div');
    ctx.root.append(head, place);
    head.append(heading('Folders'));
    let list;
    load(ctx, place, async () => {
        const { roots, pathSeparator } = await api.roots();
        // A list with a single music folder would only be in the way
        const only = roots.length === 1 ? roots[0].path : null;
        const path = asked ?? only;
        const isTop = path === only;
        const entries = folderEntries(path === null ? roots : await api.entries(path));
        if (!ctx.isCurrent()) return;
        const songs = entries.filter((e) => !e.isFolder);
        const isAlbum = !isTop && songs.length > 0 && songs.length <= MAX_ALBUM;
        let name;
        if (!isTop) {
            const steps = trail(path, roots, pathSeparator).filter((s) => s.path !== only);
            name = steps.at(-1).name;
            const music = { folder: path };
            head.replaceChildren(
                breadcrumb([{ name: 'Folders', href: '#/folders' }, ...steps.map((s) => ({ name: s.name, href: link('folders', { path: s.path }) }))]),
                ...isAlbum ? [] : [heading(name, { back: true, buttons: [iconButton('add', 'Add', (e) => actions.musicMenu(e, name, music))] })]);
        }
        if (!entries.length) {
            return place.replaceChildren(message(path === null
                ? 'No music folders are shared. Add them in foobar2000’s preferences, under Tools > Rimokon Server.'
                : 'Nothing to play in this folder'));
        }
        const renderEntry = (entry) => {
            const show = (e) => actions.musicMenu(e, entry.name, { folder: entry.path });
            return row({
                picture: cover(entry.isFolder && path !== null ? api.folderCover(entry.path) : null, entry.isFolder ? 'folder' : 'note'),
                title: entry.name, oncontextmenu: contextMenu(show), action: iconButton('add', `Add ${entry.name}`, show),
                ...(entry.isFolder ? { href: link('folders', { path: entry.path }) } : { onclick: show })
            });
        };
        if (isAlbum) {
            const el = await folderAlbum(ctx, { name, path, songs, folders: entries.filter((e) => e.isFolder), renderFolder: renderEntry });
            if (!ctx.isCurrent()) return;
            place.replaceChildren(el);
            return ctx.restore();
        }
        const render = (i) => renderEntry(entries[i]);
        // Folders and files are sorted separately, so the index is for folders if there are more of them
        const isMostlyFolders = entries.filter((e) => e.isFolder).length > entries.length / 2;
        const shown = indexedList(ctx, place, entries, { render, name: isMostlyFolders && ((e) => e.isFolder ? e.name : '') });
        list = shown.list;
        shown.showIndex(entries);
        ctx.restore();
    });
    return { destroy: () => list?.destroy() };
}

// --- Playlists ---

const SORTS = [['By title', '%title%'], ['By artist', '%artist%'], ['By album', '%album%'], ['Randomly', null]];

function playlistMenu(e, playlist)
{
    const { id, title } = playlist;
    menu(e, title, [
        ['Rename', async () => { const name = await ask('Playlist name', title); if (name) attempt(() => api.renamePlaylist(id, name)); }],
        ...SORTS.map(([name, by]) => [`Sort ${name.toLowerCase()}`, () => attempt(() => api.sortPlaylist(id, by))]),
        ['Clear', async () => {
            if (await confirm(`Remove all tracks from “${title}”? The files stay on your computer.`, 'Clear')) attempt(() => api.clearPlaylist(id));
        }],
        ['Delete', async () => {
            if (!await confirm(`Delete the playlist “${title}”? The files stay on your computer.`, 'Delete')) return;
            attempt(async () => {
                await api.removePlaylist(id);
                // The news from the player comes later
                store.playlists = store.playlists.filter((p) => p.id !== id);
                go('#/playlists');
            });
        }]
    ]);
}

const PAGE = 200;

/** The tracks of a playlist, in `place`, which is inside of `scroller`. They are loaded as far as they can be seen. */
function trackList(ctx, id, scroller, place)
{
    const current = () => store.playlists.find((p) => p.id === id);
    let pages = new Map();
    let generation = 0;
    let total = current()?.itemCount ?? 0;
    let isOver = false;

    const isPlaying = (i) => activeItem()?.playlistId === id && activeItem().index === i;

    function render(i)
    {
        const page = Math.floor(i / PAGE);
        const columns = pages.get(page)?.[i % PAGE]?.columns;
        if (!columns) {
            loadPage(page);
            return h('div', { class: 'row' });
        }
        const c = (n) => column(columns, n);
        const name = nameOf(c(0));
        const artist = c(4) || c(1);
        const play = () => attempt(() => api.playItem(id, i));
        const show = (e) => menu(e, name, [
            ['Play', play],
            ['Play next', () => attempt(() => api.enqueueItems(id, i, true), 'Plays next')],
            ['Add to queue', () => attempt(() => api.enqueueItems(id, i, false), 'Added to queue'), undefined, actions.QUEUE_HINT],
            c(2) && ['Go to album', () => go(link('album', { artist, album: c(2) }))],
            artist && ['Go to artist', () => go(link('artist', { artist }))],
            ['Remove from playlist', () => attempt(() => api.removeTracks(id, [i]))]
        ]);
        return row({
            picture: cover(api.trackCover(id, i, columns), 'note'), title: name, text: joined(c(1), c(2)), side: c(3), onclick: play,
            isActive: isPlaying(i), action: iconButton('more', `More about ${name}`, show), oncontextmenu: contextMenu(show)
        });
    }

    const list = new LongList(scroller, { count: total, render });

    async function loadPage(page)
    {
        if (pages.has(page)) return;
        pages.set(page, null);
        const g = generation;
        const isLate = () => isOver || !ctx.isCurrent() || g !== generation;
        try {
            const result = await api.playlistItems(id, page * PAGE, PAGE);
            if (isLate()) return;
            pages.set(page, result.items);
            total = result.totalCount;
            showPlace();
            list.refresh(total);
        } catch (e) {
            if (!isLate()) place.replaceChildren(message(e.message));
        }
    }

    function showPlace()
    {
        const p = current();
        if (!p && store.playlists.length) place.replaceChildren(message('This playlist no longer exists.'));
        else if (p && p.itemCount === 0) place.replaceChildren(message('This playlist is empty. Add music from Folders, Albums or another view of your media.'));
        else if (list.el.parentNode !== place) place.replaceChildren(list.el);
    }

    showPlace();
    list.update();
    let shown = trackKey(activeItem());
    return {
        showPlaying: (isSmooth) => { if (activeItem()?.playlistId === id && activeItem().index < total) list.scrollTo(activeItem().index, true, isSmooth); },
        destroy() { isOver = true; list.destroy(); },
        update(changes) {
            if (changes.includes('playlists')) {
                showPlace();
                if (current() && current().itemCount !== total) changes = [...changes, 'playlistItems'];
            }
            if (changes.includes('playlistItems')) {
                generation++;
                pages = new Map();
                total = current()?.itemCount ?? 0;
                // The old rows stay until the new ones are there
                const first = Math.floor(Math.max(0, scroller.scrollTop - list.top) / list.height / PAGE);
                if (total) loadPage(first); else list.refresh(0);
            } else if (changes.includes('player') && shown !== trackKey(activeItem())) {
                list.refresh();
            }
            shown = trackKey(activeItem());
        }
    };
}

const playlistFacts = (p) => p ? joined(plural(p.itemCount, 'track'), p.totalTime > 0 && formatLength(p.totalTime)) : '';

/** The one the user looked at last. It counts until the player goes on with another playlist. */
let chosen = { id: null, playing: null };
let isFromTab = false;

/** What the tab opens: the playlist which is playing, unless another one was chosen since. */
function playlistForTab()
{
    const find = (id) => store.playlists.find((p) => p.id === id);
    const playing = activeItem()?.playlistId;
    return (chosen.playing === playing && find(chosen.id)) || find(playing) || find(chosen.id)
        || store.playlists.find((p) => p.isCurrent) || store.playlists[0];
}

/** Leaves no trace in the history, so that one step back leaves the playlists. */
const replaceView = (hash) => location.replace(hash);

function playlists(ctx)
{
    const open = () => {
        const playlist = playlistForTab();
        if (playlist) { isFromTab = true; replaceView(link('playlist', { id: playlist.id })); return; }
        ctx.root.replaceChildren(heading('Playlists', { buttons: [button('New', actions.newPlaylist, { icon: 'add' })] }),
            message(store.player ? 'There are no playlists yet.' : 'Loading…', { busy: !store.player }));
    };
    open();
    return { update: (changes) => { if (changes.includes('playlists')) open(); } };
}

const choosePlaylist = (at, id) => menu(at, 'Playlists', [
    ...store.playlists.map((p) => [p.title, () => replaceView(link('playlist', { id: p.id })), p.id === id]),
    ['New playlist…', async () => { const added = await actions.newPlaylist(); if (added) replaceView(link('playlist', { id: added.id })); }, false]
]);

function playlist(ctx)
{
    const id = ctx.params.get('id');
    const current = () => store.playlists.find((p) => p.id === id);
    const title = h('span', { class: 'one-line' });
    const count = details('');
    const place = h('div');
    const showTexts = () => {
        title.textContent = current()?.title ?? 'Playlist';
        count.textContent = playlistFacts(current());
    };
    chosen = { id, playing: activeItem()?.playlistId };
    ctx.root.append(h('div', { class: 'heading sticky' },
        h('div', { class: 'heading-text' },
            h('h1', {}, h('button', { type: 'button', class: 'choice', title: 'Choose a playlist', 'aria-haspopup': 'dialog', onclick: (e) => choosePlaylist(e.currentTarget, id) },
                title, icon('expand'))), count),
        iconButton('target', 'Show playing track', () => tracks.showPlaying()),
        iconButton('more', 'More', (e) => current() && playlistMenu(e, current()))), place);
    const tracks = trackList(ctx, id, ctx.scroller, place);
    showTexts();
    ctx.restore();
    if (isFromTab && !ctx.hasPlace) tracks.showPlaying();
    isFromTab = false;
    return {
        destroy: tracks.destroy,
        update(changes) {
            if (changes.includes('playlists')) showTexts();
            tracks.update(changes);
        }
    };
}

// --- Queue ---

/** Without the track which only leads back to the playlist. */
export function visibleQueue()
{
    return isSame(api.knownReturn(), store.playQueue.at(-1)) ? store.playQueue.slice(0, -1) : store.playQueue;
}

const queueRows = (items) => h('div', { class: 'rows' }, items.map((item, i) => {
    const c = (n) => column(item.columns, n);
    const title = nameOf(c(0));
    return row({
        picture: cover(item.itemIndex >= 0 && item.playlistId ? api.trackCover(item.playlistId, item.itemIndex, item.columns) : null, 'note'),
        title, text: joined(c(1), c(2)), side: c(3), onclick: () => attempt(() => api.playFromQueue(i, item)),
        action: iconButton('close', `Remove ${title} from queue`, () => attempt(() => api.removeFromQueue(i, item)), 22)
    });
}));

async function clearQueue()
{
    if (await confirm('Remove everything from the queue?', 'Clear')) attempt(api.clearQueue);
}

function queue(ctx)
{
    const place = h('div');
    const clear = button('Clear', clearQueue);
    const show = () => {
        const items = visibleQueue();
        clear.hidden = !items.length;
        place.replaceChildren(...items.length ? [h('h2', {}, 'Plays next'), queueRows(items)]
            : [message('The queue is empty. Use “Play next” or “Add to queue” in the menu of a track, album or folder.')]);
    };
    ctx.root.append(heading('Queue', { buttons: [clear] }), place);
    show();
    ctx.restore();
    return { update: (changes) => { if (changes.includes('playQueue')) show(); } };
}

// --- Playing ---

export const trackKey = (item) => item ? `${item.playlistId}/${item.index}/${item.columns.join('/')}` : '';

async function showDetails()
{
    const columns = await attempt(() => api.activeColumns(DETAIL_COLUMNS));
    if (!columns) return;
    const list = trackDetails(columns);
    popup('Track details', list.length
        ? h('dl', { class: 'facts' }, list.flatMap(([name, value]) => [h('dt', {}, name), h('dd', {}, value)]))
        : message('Nothing playing'));
}

/** The small cover is there at once, and the full one covers it as soon as it is loaded. */
function bigCover(item, key)
{
    const el = cover(item?.index >= 0 && api.trackCover(item.playlistId, item.index, item.columns), 'note', { now: true });
    if (item) {
        const img = h('img', { src: api.currentArtwork(key), alt: '', class: 'full', draggable: 'false' });
        img.addEventListener('load', () => el.classList.add('loaded'));
        img.addEventListener('error', () => img.remove());
        el.append(img);
    }
    return el;
}

/** How many tracks of the queue are shown there. The others are in its own view. */
const NEXT = 3;
/** In milliseconds. Whoever has just used the list doesn't want it to move. */
const PATIENCE = 5000;

/** Beside the cover: the first tracks of the queue, if there are any, and the playlist which is playing. */
function playingPlaylist(ctx)
{
    const next = h('section', { class: 'next' });
    const head = h('div', { class: 'heading' });
    const scroller = h('div', { class: 'scroller' });
    const el = h('div', { class: 'beside' }, next, head, scroller);
    let id;
    let tracks;
    let shown;
    let usedAt = -PATIENCE;
    for (const name of ['wheel', 'pointerdown', 'keydown']) scroller.addEventListener(name, () => { usedAt = performance.now(); }, { passive: true });

    function showNext()
    {
        const items = visibleQueue();
        next.hidden = !items.length;
        next.replaceChildren(
            h('div', { class: 'next-heading' }, h('h2', {}, 'Queue: plays first'),
                items.length > NEXT && h('a', { class: 'dim small', href: '#/queue' }, `Show all ${items.length}`)),
            queueRows(items.slice(0, NEXT)));
    }

    function showPlaylist(changes)
    {
        // When nothing is playing, the one which is open in the player
        const playlist = store.playlists.find((p) => p.id === activeItem()?.playlistId) ?? store.playlists.find((p) => p.isCurrent);
        head.replaceChildren(...playlist ? [h('div', { class: 'heading-text' }, visibleQueue().length > 0 && h('div', { class: 'accent then' }, 'Then'),
            h('h2', { class: 'title one-line' }, h('a', { href: link('playlist', { id: playlist.id }) }, playlist.title)), details(playlistFacts(playlist)))] : []);
        const isOther = playlist?.id !== id;
        if (isOther) {
            tracks?.destroy();
            id = playlist?.id;
            scroller.replaceChildren();
            tracks = playlist && trackList(ctx, id, scroller, scroller);
        } else {
            tracks?.update(changes);
        }
        const key = trackKey(activeItem());
        if (isOther || (key !== shown && performance.now() - usedAt > PATIENCE)) tracks?.showPlaying(!isOther);
        shown = key;
    }

    return {
        el,
        destroy: () => tracks?.destroy(),
        update(changes) {
            if (changes.includes('playQueue')) showNext();
            showPlaylist(changes);
        }
    };
}

function playing(ctx)
{
    const now = h('div', { class: 'now' });
    const beside = playingPlaylist(ctx);
    ctx.root.classList.add('playing');
    ctx.root.append(now, beside.el);
    let key;
    const show = () => {
        const item = activeItem();
        if (trackKey(item) === key) return;
        key = trackKey(item);
        const c = (n) => column(item?.columns, n);
        const artist = c(4) || c(1);
        const year = yearOf(c(3));
        now.replaceChildren(
            h('div', { class: 'cover-box' }, bigCover(item, key)),
            h('div', { class: 'now-text' },
                h('div', {},
                    h('h1', { class: 'one-line' }, item ? nameOf(c(0)) : 'Nothing playing'),
                    c(1) && h('a', { class: 'accent one-line', href: link('artist', { artist }) }, c(1)),
                    c(2) && h('a', { class: 'dim one-line', href: link('album', { artist, album: c(2) }) }, c(2) + (year && ` (${year})`))),
                item && iconButton('info', 'Track details', showDetails, 28)));
    };
    show();
    beside.update(['player', 'playQueue']);
    return {
        destroy: beside.destroy,
        update(changes) {
            if (changes.includes('player')) show();
            beside.update(changes);
        }
    };
}

// --- Media menu, for small screens ---

function media(ctx)
{
    ctx.root.append(heading('Media'), h('div', { class: 'rows' }, [...MEDIA, ['search', 'Search', 'search']].map(([view, title, name]) =>
        row({ picture: icon(name), title, href: `#/${view}` }))));
}

// --- Settings ---

function settings(ctx)
{
    const appearance = h('div');
    const devices = h('div');
    const change = (values) => { changeSettings(values); ctx.applyTheme(); show(); };

    const choice = (name, isChosen, onclick, attributes = {}, ...content) =>
        h('button', { type: 'button', 'aria-pressed': String(isChosen), onclick, ...attributes }, ...content, name);

    const themes = (mode) => {
        const { accent } = store.settings;
        return h('div', { class: 'themes' }, themesFor(mode, accent).map((t) => {
            const dots = t.accents.length ? t.accents.slice(0, 6) : [t.surface, readable(accentOf(t, mode, accent), t.background)];
            return choice(t.name, store.settings[mode] === t.id, () => change({ [mode]: t.id }), {
                class: 'theme', style: `background:${t.background};color:${t.text};border-color:${t.faint}`
            }, h('span', { class: 'dots' }, dots.map((c) => h('i', { style: `background:${c}` }))));
        }));
    };

    function accents()
    {
        const { accent } = store.settings;
        const mode = ctx.mode();
        const look = themesFor(mode, accent).find((t) => t.id === store.settings[mode]);
        const color = (name) => readable(accentOf(look, mode, name), look.background);
        const custom = accent.startsWith('#');
        const input = h('input', { type: 'color', value: custom ? accent : color(accent), 'aria-label': 'Custom accent color' });
        input.addEventListener('change', () => change({ accent: input.value.toUpperCase() }));
        // Some themes have no teal or pink
        const offered = TONES.filter((_, i) => !look.accents.length || i < look.accents.length);
        return h('div', { class: 'accents' },
            offered.map((name) => choice(name, accent === name, () => change({ accent: name }), { class: 'accent-choice' },
                h('i', { style: `background:${color(name)};color:${contrast('#FFFFFF', color(name)) > 4 ? '#FFFFFF' : '#1E1E1E'}` }, accent === name && icon('check', 22)))),
            h('label', { class: custom ? 'accent-choice chosen' : 'accent-choice' }, input, 'Custom'));
    }

    function show()
    {
        const { mode } = store.settings;
        // Keeps the place for the keyboard
        const focused = [...appearance.querySelectorAll('button')].indexOf(document.activeElement);
        appearance.replaceChildren(
            h('h2', {}, 'Theme'),
            h('div', { class: 'segments' }, ['System', 'Dark', 'Light'].map((name) => {
                const value = name.toLowerCase();
                return choice(name, mode === value, () => change({ mode: value }));
            })),
            h('h2', {}, 'In dark mode'), themes('dark'),
            h('h2', {}, 'In light mode'), themes('light'),
            h('h2', {}, 'Accent color'), accents());
        appearance.querySelectorAll('button')[focused]?.focus({ preventScroll: true });
    }

    const covers = h('div', { class: 'heading' });
    const showCovers = async () => covers.replaceChildren(
        h('div', { class: 'heading-text dim' }, `${plural(await countSaved(), 'cover')} saved in this browser`),
        button('Delete and load again', async () => { await attempt(deleteSaved); showCovers(); }));
    showCovers();

    const version = h('p');
    const showVersion = () => {
        const { info } = store.player ?? {};
        version.textContent = info ? joined(`Rimokon Server ${info.pluginVersion}`, `${info.title} ${info.version}`) : '';
    };
    showVersion();
    const external = (href, name) => h('a', { class: 'accent', href, target: '_blank', rel: 'noreferrer' }, name);
    ctx.root.append(heading('Settings'), h('h2', {}, 'Output device'), devices, appearance,
        h('h2', {}, 'Album artwork'), covers,
        h('h2', {}, 'About'),
        h('div', { class: 'about' },
            h('p', {}, 'A remote control for foobar2000. Rimokon (リモコン) is Japanese for just that.'),
            version,
            h('p', {}, '© 2026 Damien Gosset, MIT License', h('br'), external('https://www.sweeep.fr', 'www.sweeep.fr')),
            h('p', {}, external('https://github.com/damsmcfly/rimokon-server', 'github.com/damsmcfly/rimokon-server'), h('br'),
                external('https://github.com/damsmcfly/rimokon-for-foobar2000', 'github.com/damsmcfly/rimokon-for-foobar2000'), ' (the app for Android)'),
            h('p', {}, external('https://github.com/hyperblast/beefweb', 'Beefweb'), ' by Hyperblast, MIT License. Rimokon Server is based on it.', h('br'),
                external('https://www.foobar2000.org', 'foobar2000'), ' by Peter Pawłowski.'),
            h('p', {}, 'Color themes: ', external('https://monokai.pro', 'Monokai Pro'), ' by Wimer Hazenberg, ',
                external('https://github.com/morhetz/gruvbox', 'Gruvbox'), ' by Pavel Pertsev.'),
            h('p', {}, external('third-party-licenses.txt', 'Licenses of the libraries in Rimokon Server'))));
    show();
    ctx.restore();

    attempt(async () => {
        const { active, types } = await api.outputs();
        if (!ctx.isCurrent()) return;
        const select = h('select', { class: 'field', 'aria-label': 'Output device' }, types.flatMap((type) => type.devices.map((device) =>
            h('option', {
                value: JSON.stringify([type.id, device.id]), selected: type.id === active.typeId && device.id === active.deviceId
            }, types.length > 1 ? `${type.name}: ${device.name}` : device.name))));
        select.addEventListener('change', () => attempt(() => api.setOutput(...JSON.parse(select.value)), 'Output device changed'));
        devices.append(select);
    });
    return { update: (changes) => { if (changes.includes('player')) showVersion(); } };
}

// --- All of them ---

export const VIEWS = {
    playing, queue, playlists, playlist, media, recent, folders, tracks, album, search, settings,
    ...Object.fromEntries(Object.keys(KINDS).map((kind) => [kind, groups(kind, { isTop: true })])),
    ...Object.fromEntries(['artist', 'genre', 'style', 'composer', 'label'].map((key) => [key, onePage(key)]))
};

/** The item of the menu a view belongs to. */
export function sectionOf(view, params)
{
    if (view === 'album') return 'albums';
    if (view === 'playlist') return `playlist:${params.get('id')}`;
    if (view === 'tracks') return `${['genre', 'style', 'composer', 'label', 'artist'].find((key) => params.has(key)) ?? 'artist'}s`;
    return KINDS[`${view}s`] ? `${view}s` : view;
}
