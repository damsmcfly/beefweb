// What is known about the player, and the settings of this browser

import { DEFAULTS } from './themes.js';

const SETTINGS = 'rimokon.settings';

function saved()
{
    try { return JSON.parse(localStorage.getItem(SETTINGS)) ?? {}; } catch { return {}; }
}

export const store = {
    player: null,
    playlists: [],
    playQueue: [],
    isConnected: false,
    settings: { ...DEFAULTS, ...saved() }
};

export function changeSettings(values)
{
    Object.assign(store.settings, values);
    try { localStorage.setItem(SETTINGS, JSON.stringify(store.settings)); } catch { /* They last until the page is closed */ }
}

/** The track which is playing or paused. */
export const activeItem = () => store.player?.playbackState !== 'stopped' && store.player?.activeItem || null;

let receivedAt = 0;

/** Takes over new values, and remembers when, for the position. */
export function receive(update)
{
    Object.assign(store, update);
    if (update.player) receivedAt = performance.now();
}

/** In seconds, without asking the player. */
export function position()
{
    const item = activeItem();
    if (!item) return 0;
    const passed = store.player.playbackState === 'playing' ? (performance.now() - receivedAt) / 1000 : 0;
    const now = item.position + passed;
    return item.duration > 0 ? Math.min(now, item.duration) : now;
}

/** Whether the next view is an earlier one, which goes back to where it was scrolled to. */
export const navigation = { isBack: false };

export function go(hash)
{
    navigation.isBack = false;
    location.hash = hash;
}
