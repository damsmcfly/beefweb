// Everything that needs neither the page nor the player. Covered by tests/core.test.mjs.

export const APP_PLAYLIST = 'Rimokon';
export const QUEUED_PLAYLIST = 'Rimokon queue';

const clamp = (value, min, max) => Math.min(max, Math.max(min, value));

// --- Texts ---

/** foobar2000 formats missing fields as "?". */
export const column = (columns, i) => {
    const value = (columns?.[i] ?? '').trim();
    return value === '?' ? '' : value;
};

/** Dates come as "2021", "2021-05-07" or "07/05/2021". */
export const yearOf = (date) => /\d{4}/.exec(date ?? '')?.[0] ?? '';

export const joined = (...parts) => parts.filter(Boolean).join(' · ');

export const plural = (count, word) => `${count.toLocaleString('en')} ${word}${count === 1 ? '' : 's'}`;

export function formatTime(seconds)
{
    if (!(seconds >= 0)) return '0:00';
    const s = Math.floor(seconds);
    const two = (n) => String(n).padStart(2, '0');
    const minutes = Math.floor(s / 60) % 60;
    return s >= 3600 ? `${Math.floor(s / 3600)}:${two(minutes)}:${two(s % 60)}` : `${minutes}:${two(s % 60)}`;
}

/** For albums and playlists, where seconds don't matter. */
export function formatLength(seconds)
{
    const minutes = Math.round(seconds / 60);
    if (minutes < 60) return `${Math.max(1, minutes)} min`;
    return `${Math.floor(minutes / 60).toLocaleString('en')} h ${minutes % 60} min`;
}

// --- Sorting and the alphabetical index ---

/** Lower case and without accents, so that "Émile" comes right after "Eels". */
export const sortKey = (text) => text.normalize('NFD').replace(/\p{Mn}/gu, '').toLowerCase();

const SCRIPTS = [
    [/\p{Script=Greek}/u, 'Ω'], [/\p{Script=Cyrillic}/u, 'Я'], [/[\p{Script=Hiragana}\p{Script=Katakana}]/u, 'あ'],
    [/\p{Script=Han}/u, '漢'], [/\p{Script=Hangul}/u, '한'], [/\p{Script=Arabic}/u, 'ع'],
    [/\p{Script=Hebrew}/u, 'א'], [/\p{Script=Thai}/u, 'ก']
];

/** The first letters of a sorted list, each with the position of its first name. Empty if the list is too short. */
export function alphabet(names)
{
    if (names.length < 25) return [];
    const result = new Map();
    names.forEach((name, i) => {
        const first = [...sortKey(name.slice(0, 2))][0] ?? ' ';
        let sign;
        if (first >= 'a' && first <= 'z') sign = first.toUpperCase();
        // Some symbols come after the letters, but the entry for symbols is at the top
        else if (!/\p{L}/u.test(first)) sign = result.size === 0 ? '#' : undefined;
        else sign = SCRIPTS.find(([script]) => script.test(first))?.[1];
        if (sign && !result.has(sign)) result.set(sign, i);
    });
    return result.size < 4 ? [] : [...result];
}

const NOT_AUDIO = new Set(('jpg jpeg png gif webp bmp pdf txt log nfo ini db md5 sfv accurip htm html url lnk ' +
    'doc docx zip rar 7z exe lrc').split(' '));

/** Folders first, both groups sorted by name, hidden and obviously non-audio files left out. */
export function folderEntries(entries)
{
    return (entries ?? [])
        .map((e) => ({ name: e.name, path: e.path, isFolder: e.type === 'D', key: sortKey(e.name) }))
        .filter((e) => !e.name.startsWith('.'))
        .filter((e) => e.isFolder || !NOT_AUDIO.has(e.name.split('.').pop().toLowerCase()))
        .sort((a, b) => b.isFolder - a.isFolder || (a.key < b.key ? -1 : a.key > b.key ? 1 : 0));
}

const NUMBER = /^(?:\d{1,2}-)?(\d{1,3})(?:\s*[-._)]+\s*|\s+)(?=\S)/;

/** Numbers and titles from the names of the files of an album, such as "01 - Salt.flac". */
export function titlesOf(names)
{
    const titles = names.map((name) => name.replace(/\.[^.\s]{2,5}$/, ''));
    // Otherwise it is more likely a part of the title, such as "99 Luftballons"
    if (names.length < 2 || !titles.every((title) => NUMBER.test(title))) return titles.map((title) => ({ title }));
    return titles.map((title) => ({ number: Number(NUMBER.exec(title)[1]), title: title.replace(NUMBER, '') }));
}

/** The same for a file in Folders and in the media library, which writes "file://" before it. */
export const fileKey = (path) => path.replace(/^file:\/\//i, '').toLowerCase();

/** The folders on the way to `path`, starting with the root it belongs to. */
export function trail(path, roots, separator)
{
    const inside = (root) => path === root.path || path.startsWith(root.path.endsWith(separator) ? root.path : root.path + separator);
    const root = roots.filter(inside).sort((a, b) => b.path.length - a.path.length)[0];
    if (!root) return [{ name: path.split(separator).filter(Boolean).pop() ?? path, path }];
    const result = [{ name: root.name, path: root.path }];
    let current = root.path;
    for (const name of path.slice(root.path.length).split(separator).filter(Boolean)) {
        current += (current.endsWith(separator) ? '' : separator) + name;
        result.push({ name, path: current });
    }
    return result;
}

/** Heading for the time an album was added, in seconds since 1970. */
export function periodOf(seconds, now = new Date())
{
    if (!(seconds > 0)) return 'Unknown';
    const date = new Date(seconds * 1000);
    const day = (back) => new Date(now.getFullYear(), now.getMonth(), now.getDate() - back);
    if (date >= day(0)) return 'Today';
    if (date >= day(6)) return 'Last 7 days';
    return date.toLocaleDateString('en', { month: 'long', year: 'numeric' });
}

// --- Volume ---

/** The device behind the output (UPnP for example) has its own volume, which only goes up and down in steps. */
export const isStepped = (volume) => volume.type === 'upDown';

/** Some of these don't tell their range either, so there is no level to show. */
export const isStepOnly = (volume) => isStepped(volume) && volume.max <= volume.min;

/** Percentages use the same dB curve as the Rimokon app. */
export function volumePercent({ type, min, max, value })
{
    if (type === 'db') return value <= min ? 0 : clamp(Math.round(100 * 2 ** (value / 10)), 0, 100);
    return max <= min ? 0 : clamp(Math.round(100 * (value - min) / (max - min)), 0, 100);
}

export function volumeForPercent({ type, min, max }, percent)
{
    const p = clamp(percent, 0, 100);
    // These devices count in whole numbers
    if (type === 'upDown') return Math.round(min + (max - min) * p / 100);
    if (type !== 'db') return min + (max - min) * p / 100;
    return p === 0 ? min : clamp(10 * Math.log2(p / 100), min, max);
}

// --- Shuffle and repeat ---
// Which ids and values there are depends on the player: foobar2000 has "playbackOrder", DeaDBeeF the others

/** False if this makes the player choose tracks in another order than that of the playlist. */
export const isInOrder = ({ id, value }) =>
    id === 'playbackOrder' ? value <= 1 : id === 'playbackMode' ? value <= 2 : id === 'shuffle' ? value === 0 : true;

export const repeatsPlaylist = ({ id, value }) =>
    id === 'playbackOrder' ? value === 1 : id === 'playbackMode' || id === 'repeat' ? value === 2 : false;

export const repeatsTrack = ({ id, value }) =>
    id === 'playbackOrder' ? value === 2 : id === 'playbackMode' || id === 'repeat' ? value === 1 : false;

/** The icon which sums up all options. */
export function orderIcon(options)
{
    if (options.some(repeatsTrack)) return 'repeat_one';
    if (!options.every(isInOrder)) return 'shuffle';
    return options.some(repeatsPlaylist) ? 'repeat' : 'order';
}

// --- Playing something next ---

/**
 * The playlist into which music can be put to play after the current track, or undefined if only the queue makes that happen:
 * with shuffle, or if there are tracks in the queue, which come before those of the playlist.
 */
export function playlistForNext({ player, playlists, playQueue })
{
    const item = player.activeItem;
    if (!item || item.index < 0 || playQueue.length || !player.options.every(isInOrder)) return undefined;
    return playlists.find((p) => p.id === item.playlistId && p.title !== QUEUED_PLAYLIST);
}

// --- Returning to the playlist after the queue ---

export const isSame = (a, b) => !!a && !!b && a.playlistId === b.playlistId && a.itemIndex === b.itemIndex;

/**
 * Where the playlist goes on once `queue` has been played, or null if the player gets there by itself.
 * Players carry on from the last queued track instead, so this one is queued as the last. `old` is the previous result,
 * if it still waits in the queue. With `isElsewhere` the tracks are in a playlist which should never go on by itself.
 */
export function returnPoint({ player, playlists }, old, queue, isElsewhere, random = Math.random)
{
    const options = player?.options ?? [];
    const item = player?.activeItem;
    const sizeOf = (id) => playlists.find((p) => p.id === id)?.itemCount ?? 0;

    // With shuffle there is no particular track to go back to, but it has to be the right playlist
    if (!old && !options.every(isInOrder)) {
        const size = sizeOf(item?.playlistId);
        if (!isElsewhere || !item || item.index < 0 || size === 0 || queue.some((q) => q.playlistId === item.playlistId)) return null;
        return { playlistId: item.playlistId, itemIndex: options.some(repeatsTrack) ? item.index : Math.floor(random() * size) };
    }

    const start = old ?? (item && item.index >= 0 ? { playlistId: item.playlistId, itemIndex: item.index + 1 } : null);
    if (!start) return null;
    const count = sizeOf(start.playlistId);
    let itemIndex = start.itemIndex;
    // What was queued on purpose doesn't need to be played twice
    while (queue.some((q) => isSame(q, { playlistId: start.playlistId, itemIndex }))) itemIndex++;
    if (itemIndex >= count) {
        if (count === 0 || !options.some(repeatsPlaylist)) return null;
        itemIndex = 0;
    }
    // The player gets there by itself
    if (isSame(queue.at(-1), { playlistId: start.playlistId, itemIndex: itemIndex - 1 })) return null;
    return { playlistId: start.playlistId, itemIndex };
}

// --- Track details ---

export const DETAIL_COLUMNS = [
    '%title%', '%artist%', '%album artist%', '%album%', '%tracknumber%', '%totaltracks%', '%discnumber%', '%totaldiscs%',
    '%date%', '%genre%', '%codec%', '%bitrate%', '%samplerate%', '%__bitspersample%',
    // The same thing, depending on the file format and the tagger
    '%publisher%', '%label%', '%organization%'
];

/** Pairs of name and value; unknown ones are left out. */
export function trackDetails(columns)
{
    const c = (i) => column(columns, i);
    const number = (value, total) => value && total ? `${value} / ${total}` : value;
    const positive = (text, unit) => Number(text) > 0 ? `${Number(text)} ${unit}` : '';
    return [
        ['Title', c(0)], ['Artist', c(1)], ['Album artist', c(2) === c(1) ? '' : c(2)], ['Album', c(3)],
        ['Track', number(c(4), c(5))], ['Disc', number(c(6), c(7))], ['Year', yearOf(c(8))], ['Genre', c(9)],
        ['Publisher', c(14) || c(15) || c(16)],
        ['Specs', joined(c(10), positive(c(11), 'kbps'), positive(Number(c(12)) / 1000, 'kHz'), positive(c(13), 'bit'))]
    ].filter(([, value]) => value);
}
