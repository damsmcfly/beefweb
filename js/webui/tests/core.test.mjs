// Run with: node --test js/webui/tests/*.test.mjs

import assert from 'node:assert/strict';
import test from 'node:test';
import * as core from '../src/core.js';
import { DEFAULTS, contrast, readable, themesFor, variables } from '../src/themes.js';

test('times', () => {
    assert.equal(core.formatTime(93.9), '1:33');
    assert.equal(core.formatTime(3661), '1:01:01');
    assert.equal(core.formatTime(NaN), '0:00');
    assert.equal(core.formatLength(59 * 60), '59 min');
    assert.equal(core.formatLength(3600 * 2 + 300), '2 h 5 min');
});

test('years and missing fields', () => {
    assert.equal(core.yearOf('07/05/2021'), '2021');
    assert.equal(core.yearOf(undefined), '');
    assert.equal(core.column(['?', ' a '], 0), '');
    assert.equal(core.column(['?', ' a '], 1), 'a');
});

test('volume in dB and back', () => {
    const volume = { type: 'db', min: -100, max: 0 };
    for (const percent of [0, 1, 41, 50, 100])
        assert.equal(core.volumePercent({ ...volume, value: core.volumeForPercent(volume, percent) }), percent);
    assert.equal(core.volumeForPercent(volume, 50), -10);
    assert.equal(core.volumePercent({ type: 'linear', min: 0, max: 200, value: 50 }), 25);
});

test('alphabetical index', () => {
    const names = ['99 Names', ...[...'ABCDEFGHIJKLMNOPQRSTUVWXYZ'].map((c) => `${c}x`), '山田', '東京'];
    const index = core.alphabet(names);
    assert.deepEqual(index[0], ['#', 0]);
    assert.deepEqual(index[1], ['A', 1]);
    assert.deepEqual(index.at(-1), ['漢', 27]);
    assert.deepEqual(core.alphabet(['A', 'B']), []);
});

test('folders', () => {
    const entries = core.folderEntries([
        { name: 'b.flac', path: 'b', type: 'F' }, { name: 'cover.jpg', path: 'c', type: 'F' }, { name: 'Z', path: 'z', type: 'D' },
        { name: '.git', path: 'g', type: 'D' }, { name: 'Émile', path: 'e', type: 'D' }
    ]);
    assert.deepEqual(entries.map((e) => e.name), ['Émile', 'Z', 'b.flac']);
    const roots = [{ name: 'Music', path: 'C:\\Music' }, { name: 'D', path: 'D:\\' }, { name: 'Jazz', path: 'C:\\Music\\Jazz' }];
    assert.deepEqual(core.trail('C:\\Music\\Jazz\\Keld', roots, '\\').map((s) => s.path), ['C:\\Music\\Jazz', 'C:\\Music\\Jazz\\Keld']);
    assert.deepEqual(core.trail('D:\\a\\b', roots, '\\').map((s) => s.path), ['D:\\', 'D:\\a', 'D:\\a\\b']);
    assert.deepEqual(core.trail('C:\\Music2', roots, '\\').map((s) => s.name), ['Music2']);
});

test('titles from names of files', () => {
    const titles = (...names) => core.titlesOf(names).map(({ number, title }) => [number, title]);
    assert.deepEqual(titles('01 - We Are.mp3', '11 - R.I.P..mp3'), [[1, 'We Are'], [11, 'R.I.P.']]);
    assert.deepEqual(titles('1-01. Salt.flac', '1-02 Fast.flac'), [[1, 'Salt'], [2, 'Fast']]);
    assert.deepEqual(titles('99 Luftballons.mp3', 'Nena.mp3'), [[undefined, '99 Luftballons'], [undefined, 'Nena']]);
    assert.deepEqual(titles('99 Luftballons.mp3'), [[undefined, '99 Luftballons']]);
    assert.equal(core.fileKey('file://N:\\Music\\A.mp3'), core.fileKey('n:\\music\\a.MP3'));
});

test('when albums were added', () => {
    const now = new Date(2027, 0, 2, 12);
    const at = (...date) => core.periodOf(new Date(...date).getTime() / 1000, now);
    assert.equal(at(2027, 0, 2, 1), 'Today');
    assert.equal(at(2026, 11, 27), 'Last 7 days');
    assert.equal(at(2026, 11, 26), 'December 2026');
    assert.equal(core.periodOf(0, now), 'Unknown');
});

test('return to the playlist', () => {
    const state = (index, value = 0) => ({
        player: { options: [{ id: 'playbackOrder', value }], activeItem: { playlistId: 'a', index } },
        playlists: [{ id: 'a', itemCount: 10 }, { id: 'b', itemCount: 5 }]
    });
    const other = [{ playlistId: 'b', itemIndex: 1 }];
    assert.deepEqual(core.returnPoint(state(2), null, other, true), { playlistId: 'a', itemIndex: 3 });
    // A track which was queued from the same playlist isn't played twice
    assert.deepEqual(core.returnPoint(state(2), null, [{ playlistId: 'a', itemIndex: 3 }, ...other], false), { playlistId: 'a', itemIndex: 4 });
    // The player goes on there by itself
    assert.equal(core.returnPoint(state(2), null, [{ playlistId: 'a', itemIndex: 3 }], false), null);
    // At the end, unless the playlist is repeated
    assert.equal(core.returnPoint(state(9), null, other, true), null);
    assert.deepEqual(core.returnPoint(state(9, 1), null, other, true), { playlistId: 'a', itemIndex: 0 });
    // Shuffle
    assert.equal(core.returnPoint(state(2, 4), null, other, false), null);
    assert.deepEqual(core.returnPoint(state(2, 4), null, other, true, () => 0.5), { playlistId: 'a', itemIndex: 5 });
    // What was decided before stays
    assert.deepEqual(core.returnPoint(state(0), { playlistId: 'a', itemIndex: 7 }, other, true), { playlistId: 'a', itemIndex: 7 });
});

test('where music goes which plays next', () => {
    const state = (value, playlistId, playQueue = []) => ({
        player: { options: [{ id: 'playbackOrder', value }], activeItem: { playlistId, index: 1 } }, playQueue,
        playlists: [{ id: 'a', title: 'Mine' }, { id: 'q', title: core.QUEUED_PLAYLIST }]
    });
    assert.equal(core.playlistForNext(state(0, 'a')).id, 'a');
    assert.equal(core.playlistForNext(state(1, 'a')).id, 'a');
    // Shuffle, tracks in the queue, the playlist behind the queue, and nothing playing
    assert.equal(core.playlistForNext(state(4, 'a')), undefined);
    assert.equal(core.playlistForNext(state(0, 'a', [{}])), undefined);
    assert.equal(core.playlistForNext(state(0, 'q')), undefined);
    assert.equal(core.playlistForNext({ ...state(0, 'a'), player: { options: [], activeItem: null } }), undefined);
});

test('texts are readable in all themes', () => {
    for (const mode of ['dark', 'light']) {
        for (const accent of ['Red', 'Yellow', 'Pink', '#123456', '#FFFFEE']) {
            for (const { id } of themesFor(mode, accent)) {
                const v = variables({ ...DEFAULTS, accent, [mode]: id }, mode);
                assert.ok(contrast(v.text, v.surface) >= 4.5, `${id} text`);
                assert.ok(contrast(v.dim, v.surface) >= 4.5, `${id} dim`);
                assert.ok(contrast(v.accent, v.background) >= 4.5, `${id} ${accent}`);
                assert.ok(contrast(v['on-accent'], v.accent) >= 3, `${id} ${accent} on accent`);
            }
        }
    }
    assert.equal(readable('#FF6188', '#2D2A2E'), '#FF6188');
});
