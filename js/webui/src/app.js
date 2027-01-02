// Puts the page together: navigation, player and live updates

import * as api from './api.js';
import { column, formatTime, isStepOnly, isStepped, orderIcon, volumeForPercent, volumePercent } from './core.js';
import { newPlaylist } from './actions.js';
import { activeItem, go, navigation, position, receive, store } from './store.js';
import { variables } from './themes.js';
import { attempt, cover, h, icon, iconButton, menu } from './ui.js';
import { MEDIA, VIEWS, link, sectionOf, trackKey, visibleQueue } from './views.js';

const $ = (id) => document.getElementById(id);
const content = $('content');
const searchInput = $('search').querySelector('input');

// --- Theme ---

const prefersLight = matchMedia('(prefers-color-scheme: light)');
const mode = () => store.settings.mode === 'system' ? (prefersLight.matches ? 'light' : 'dark') : store.settings.mode;

function applyTheme()
{
    const colors = variables(store.settings, mode());
    for (const [name, value] of Object.entries(colors)) document.documentElement.style.setProperty(`--${name}`, value);
    document.documentElement.style.colorScheme = mode();
    document.querySelector('meta[name=theme-color]').content = colors.background;
}

prefersLight.addEventListener('change', applyTheme);
applyTheme();

// --- Views ---

let view = null;
/** Where each page was scrolled to, for going back. */
const places = new Map();
let shownHash = null;

const parse = (hash) => {
    const [name, query] = hash.replace(/^#\/?/, '').split(/\?(.*)/s);
    return { name, params: new URLSearchParams(query ?? '') };
};

function showView()
{
    const { name, params } = parse(location.hash);
    if (!Object.hasOwn(VIEWS, name)) return location.replace('#/playing');
    if (shownHash !== null) places.set(shownHash, content.scrollTop);
    view?.destroy?.();
    shownHash = location.hash;
    const place = navigation.isBack ? places.get(shownHash) ?? 0 : 0;
    navigation.isBack = true;

    const root = h('div', { class: 'view' });
    const own = {};
    view = own;
    content.replaceChildren(root);
    content.scrollTop = 0;
    document.body.dataset.view = name;
    if (name === 'search') {
        if (document.activeElement !== searchInput) searchInput.value = params.get('q') ?? '';
    } else {
        searchInput.value = '';
    }
    Object.assign(own, VIEWS[name]({
        root, params, scroller: content, mode, applyTheme,
        isCurrent: () => view === own,
        hasPlace: place > 0,
        restore: () => { if (place) content.scrollTop = place; }
    }) ?? {});
    showNavigation();
}

// Anything but the buttons of the browser starts at the top
document.addEventListener('click', (e) => { if (e.target.closest?.('a[href^="#"]')) navigation.isBack = false; });
addEventListener('hashchange', showView);

// --- Search ---

let searchTimer;
function searchNow()
{
    clearTimeout(searchTimer);
    const isOpen = document.body.dataset.view === 'search';
    const q = searchInput.value.trim();
    if (!q && !isOpen) return;
    const hash = link('search', q ? { q } : {});
    if (hash === location.hash) return;
    if (!isOpen) return go(hash);
    // One step back leaves the search, however much was typed
    navigation.isBack = false;
    history.replaceState(null, '', hash);
    showView();
}
searchInput.addEventListener('input', () => { clearTimeout(searchTimer); searchTimer = setTimeout(searchNow, 350); });
searchInput.addEventListener('keydown', (e) => { if (e.key === 'Enter') { searchNow(); searchInput.blur(); } });
$('search').prepend(icon('search', 22));
$('top').append(h('a', { class: 'icon-button', href: '#/settings', 'aria-label': 'Settings', title: 'Settings' }, icon('settings', 26)));

// --- Navigation ---

const TABS = [['playing', 'Playing', 'note'], ['playlists', 'Playlists', 'list'], ['queue', 'Queue', 'queue'], ['media', 'Media', 'library']];

function showNavigation()
{
    const { name, params } = parse(location.hash);
    const section = sectionOf(name, params);
    const item = (id, title, iconName, count, href = `#/${id}`) => h('a', { href, 'aria-current': id === section && 'page' },
        icon(iconName, 22), h('span', { class: 'one-line' }, title), count ? h('span', { class: 'dim small' }, count.toLocaleString('en')) : '');
    const sidebar = $('sidebar');
    const scrolled = sidebar.scrollTop;
    const focused = [...sidebar.querySelectorAll('a, button')].indexOf(document.activeElement);
    sidebar.replaceChildren(
        h('a', { class: 'brand', href: '#/playing' }, h('img', { src: 'logo.svg', alt: '', width: 32, height: 32 }), 'Rimokon'),
        item('playing', 'Playing', 'note'), item('queue', 'Queue', 'queue', visibleQueue().length),
        h('h2', {}, 'Media'), ...MEDIA.map(([id, title, iconName]) => item(id, title, iconName)),
        h('div', { class: 'nav-heading' }, h('h2', {}, 'Playlists'), iconButton('add', 'New playlist', newPlaylist, 20)),
        ...store.playlists.map((p) => item(`playlist:${p.id}`, p.title, 'list', p.itemCount, link('playlist', { id: p.id }))));
    sidebar.scrollTop = scrolled;
    if (focused >= 0) sidebar.querySelectorAll('a, button')[focused]?.focus({ preventScroll: true });

    const isMedia = !['playing', 'queue', 'playlists', 'settings'].includes(name) && !section.startsWith('playlist:');
    const tab = isMedia ? 'media' : section.startsWith('playlist:') ? 'playlists' : section;
    $('tabs').replaceChildren(...TABS.map(([id, title, iconName]) =>
        h('a', { href: `#/${id}`, 'aria-current': id === tab && 'page' }, icon(iconName), title)));
}

// --- Player ---

const slider = (label, max) => h('input', { type: 'range', min: 0, max, step: max === 100 ? 1 : 'any', value: 0, 'aria-label': label });
const playerCover = h('a', { class: 'player-cover', href: '#/playing', 'aria-label': 'Playing' });
const playerText = h('a', { class: 'player-text', href: '#/playing' });
const order = iconButton('order', 'Shuffle and repeat', showOrder);
const playPause = iconButton('play', 'Play', () => attempt(api.playPause), 26);
const elapsed = h('span', { class: 'time' }, '0:00');
const duration = h('span', { class: 'time' }, '0:00');
const seek = slider('Position', 1000);
const mute = iconButton('speaker', 'Mute', toggleMute);
const volume = slider('Volume', 100);
const volumeText = h('span', { class: 'time' });
const steps = h('span', { class: 'steps' },
    iconButton('minus', 'Quieter', () => attempt(api.volumeDown)), iconButton('add', 'Louder', () => attempt(api.volumeUp)));
const output = iconButton('speaker', 'Output device', showOutputs);

playPause.classList.add('play-pause');
order.classList.add('order');
$('player').append(
    playerCover, playerText,
    h('div', { class: 'controls' }, order, iconButton('previous', 'Previous', () => attempt(api.previous), 26), playPause,
        iconButton('next', 'Next', () => attempt(api.next), 26), iconButton('stop', 'Stop', () => attempt(api.stop))),
    h('div', { class: 'seek' }, elapsed, seek, duration),
    h('div', { class: 'volume' }, output, mute, volume, steps, volumeText));
$('player').querySelector('[aria-label=Stop]').classList.add('stop');

function showOrder(e)
{
    const options = store.player?.options ?? [];
    menu(e, 'Shuffle and repeat', options.flatMap((option) => option.type === 'bool'
        ? [[option.name, () => attempt(() => api.setOption(option.id, !option.value)), option.value]]
        : [options.length > 1 && option.name, ...option.enumNames.map((name, i) => [name, () => attempt(() => api.setOption(option.id, i)), option.value === i])]));
}

async function showOutputs(e)
{
    const at = e.currentTarget;
    const result = await attempt(api.outputs);
    if (!result) return;
    const { active, types } = result;
    menu(at, 'Output device', types.flatMap((type) => [types.length > 1 && type.name, ...type.devices.map((d) =>
        [d.name, () => attempt(() => api.setOutput(type.id, d.id)), type.id === active.typeId && d.id === active.deviceId])]));
}

function toggleMute()
{
    const { volume: v } = store.player ?? {};
    if (!v) return;
    v.isMuted = !v.isMuted;
    showVolume();
    attempt(() => api.setPlayer({ isMuted: v.isMuted }));
}

const fill = (input) => input.style.setProperty('--fill', `${100 * input.value / input.max}%`);

function showPosition()
{
    const item = activeItem();
    const isMoving = seek.classList.contains('dragging');
    const length = item?.duration ?? 0;
    if (!isMoving) seek.value = length > 0 ? 1000 * position() / length : 0;
    const shown = isMoving ? seek.value / 1000 * length : position();
    elapsed.textContent = formatTime(shown);
    duration.textContent = length > 0 ? formatTime(length) : '';
    seek.disabled = !(length > 0);
    seek.setAttribute('aria-valuetext', formatTime(shown));
    fill(seek);
}

seek.addEventListener('input', () => { seek.classList.add('dragging'); showPosition(); });
seek.addEventListener('change', () => {
    const item = activeItem();
    seek.classList.remove('dragging');
    if (!item) return;
    const target = seek.value / 1000 * item.duration;
    receive({ player: { ...store.player, activeItem: { ...item, position: target } } });
    showPosition();
    attempt(() => api.setPlayer({ position: target }));
});

/** Where a stepped volume is heading. */
let steppingTo = null;
let volumeUntil = 0;
function showVolume()
{
    const { volume: v } = store.player ?? {};
    if (!v) return;
    const hasSteps = isStepOnly(v);
    steps.hidden = !hasSteps;
    volume.hidden = hasSteps;
    // Not while it is being moved, as the answers of the player come later
    if (performance.now() > volumeUntil) volume.value = volumePercent(steppingTo === null ? v : { ...v, value: steppingTo });
    volumeText.textContent = hasSteps ? '' : `${volume.value} %`;
    mute.replaceChildren(icon('mute'));
    mute.classList.toggle('on', v.isMuted);
    mute.setAttribute('aria-pressed', String(v.isMuted));
    $('player').classList.toggle('muted', v.isMuted);
    fill(volume);
}

let volumeWanted = null;
let isSendingVolume = false;
volume.addEventListener('input', async () => {
    const { volume: v } = store.player ?? {};
    if (!v) return;
    volumeUntil = performance.now() + 1000;
    if (isStepped(v)) return stepVolumeTo(volumeForPercent(v, Number(volume.value)));
    v.value = volumeForPercent(v, Number(volume.value));
    volumeWanted = { volume: v.value, ...(v.isMuted && { isMuted: false }) };
    v.isMuted = false;
    showVolume();
    // One request at a time, always with the latest value
    if (isSendingVolume) return;
    isSendingVolume = true;
    while (volumeWanted) {
        const values = volumeWanted;
        volumeWanted = null;
        await attempt(() => api.setPlayer(values));
    }
    isSendingVolume = false;
});
async function stepVolumeTo(value)
{
    const isIdle = steppingTo === null;
    steppingTo = value;
    if (store.player.volume.isMuted) toggleMute();
    showVolume();
    if (!isIdle) return;
    let aimed;
    do {
        aimed = steppingTo;
        if (await attempt(async () => { await api.stepVolume(() => aimed = steppingTo); return true; }) === undefined) break;
        // Moved again just as the last step was done
    } while (aimed !== steppingTo);
    steppingTo = null;
    await refresh(['player']);
}
volume.addEventListener('change', () => setTimeout(showVolume, 1100));

let shownTrack;
function showPlayer()
{
    const { player } = store;
    const item = activeItem();
    const isPlaying = player?.playbackState === 'playing';
    const title = item ? column(item.columns, 0) || 'Unknown' : 'Nothing playing';
    const artist = column(item?.columns, 1);
    if (trackKey(item) !== shownTrack) {
        shownTrack = trackKey(item);
        playerCover.replaceChildren(cover(item && (item.index >= 0 ? api.trackCover(item.playlistId, item.index, item.columns)
            : { key: `playing\n${shownTrack}`, url: api.currentArtwork(shownTrack) }), 'note', { now: true }));
        playerText.replaceChildren(h('span', { class: 'one-line' }, title), h('span', { class: 'dim small one-line' }, artist));
    }
    document.title = item ? [title, artist].filter(Boolean).join(' · ') + ' – Rimokon' : 'Rimokon';
    document.body.classList.toggle('is-playing', isPlaying);
    playPause.replaceChildren(icon(isPlaying ? 'pause' : 'play', 26));
    playPause.setAttribute('aria-label', isPlaying ? 'Pause' : 'Play');
    playPause.title = isPlaying ? 'Pause' : 'Play';
    order.replaceChildren(icon(orderIcon(player?.options ?? [])));
    order.disabled = !player?.options?.length;
    showVolume();
    showPosition();
}

setInterval(() => { if (!document.hidden && store.player?.playbackState === 'playing') showPosition(); }, 500);

// The space bar, unless something on the page uses it
document.addEventListener('keydown', (e) => {
    if (e.key !== ' ' || e.ctrlKey || e.altKey || e.metaKey || e.repeat) return;
    if (e.target.closest?.('button, a, input, select, dialog')) return;
    e.preventDefault();
    attempt(api.playPause);
});

// --- Live updates ---

const ALL = ['player', 'playlists', 'playQueue'];
let waiting = new Set();
let isRefreshing = false;

/** Asks for everything that has changed. Changes come in groups, and one request is enough for all of them. */
async function refresh(changes)
{
    for (const name of changes) waiting.add(name);
    // foobar2000 doesn't mention that the number of tracks is another one then
    if (waiting.has('playlistItems')) waiting.add('playlists');
    if (isRefreshing) return;
    isRefreshing = true;
    try {
        while (waiting.size) {
            const names = [...waiting];
            waiting = new Set();
            const wanted = names.filter((name) => ALL.includes(name));
            if (wanted.length) receive(await api.query(...wanted));
            if (wanted.includes('player')) showPlayer();
            if (wanted.includes('playlists') || wanted.includes('playQueue')) showNavigation();
            view?.update?.(names);
        }
    } catch (e) {
        showConnection(false);
        console.warn(e.message);
        setTimeout(() => refresh(ALL), 2000);
    } finally {
        isRefreshing = false;
    }
}

function showConnection(isConnected)
{
    store.isConnected = isConnected;
    $('offline').hidden = isConnected;
}

showPlayer();
if (!location.hash) history.replaceState(null, '', '#/playing');
showView();
api.listen(
    () => { showConnection(true); refresh(ALL); },
    (changes) => refresh(changes),
    () => showConnection(false));
// Phones stop pages in the background
document.addEventListener('visibilitychange', () => { if (!document.hidden) refresh(ALL); });
