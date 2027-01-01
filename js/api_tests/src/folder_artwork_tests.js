import path from 'path';
import fs from 'fs';
import { describe, test, assert, beforeAll, afterAll } from 'vitest';
import { client, config, tracks, setupPlayer } from './test_env.js';

const { mkdir, readFile, rm, writeFile } = fs.promises;

const root = path.join(config.musicDir, 'artwork_test');
const isFoobar2000 = process.platform === 'win32';

function request(url, params)
{
    return client.handler.axios.get(url, {
        params,
        responseType: 'arraybuffer',
        validateStatus: () => true,
    });
}

// 24-bit BMP with a gradient
function makeBitmap(width, height)
{
    const stride = (width * 3 + 3) & ~3;
    const data = Buffer.alloc(54 + stride * height);

    data.write('BM');
    data.writeUInt32LE(data.length, 2);
    data.writeUInt32LE(54, 10);
    data.writeUInt32LE(40, 14);
    data.writeUInt32LE(width, 18);
    data.writeUInt32LE(height, 22);
    data.writeUInt16LE(1, 26);
    data.writeUInt16LE(24, 28);
    data.writeUInt32LE(stride * height, 34);

    for (let y = 0; y < height; y++)
        for (let x = 0; x < width * 3; x++)
            data[54 + y * stride + x] = (x + y) & 255;

    return data;
}

// Puts a picture after the first metadata block of FLAC file, which is always stream info
function addPicture(flac, picture, width, height)
{
    const mime = Buffer.from('image/bmp');
    const fields = [3, mime.length, mime, 0, width, height, 24, 0, picture.length, picture];
    const body = Buffer.concat(fields.map(field => {
        if (Buffer.isBuffer(field))
            return field;

        const number = Buffer.alloc(4);
        number.writeUInt32BE(field);
        return number;
    }));

    const header = Buffer.alloc(4);
    header.writeUInt32BE(body.length);
    header[0] = 6;

    const end = 8 + flac.readUIntBE(5, 3);
    assert.equal(flac[4], 0, 'there are other metadata blocks');

    return Buffer.concat([flac.subarray(0, end), header, body, flac.subarray(end)]);
}

function assertJpeg(response)
{
    assert.equal(response.status, 200);
    assert.equal(response.headers['content-type'], 'image/jpeg');
    assert.equal(response.data.readUInt16BE(0), 0xFFD8);
    assert.ok(response.data.length < 20000);
}

describe.runIf(isFoobar2000)('folder artwork', () => {
    setupPlayer();

    beforeAll(async () => {
        const picture = makeBitmap(400, 300);

        await mkdir(path.join(root, 'picture', 'artist', 'album'), { recursive: true });
        await mkdir(path.join(root, 'tag'));
        await mkdir(path.join(root, 'nothing'));
        await writeFile(path.join(root, 'picture', 'artist', 'album', 'Folder.bmp'), picture);

        const flac = await readFile(path.join(config.musicDir, 'subdir', 'track3.flac'));
        await writeFile(path.join(root, 'tag', 'tagged.flac'), addPicture(flac, picture, 400, 300));
        await writeFile(path.join(root, 'nothing', 'readme.txt'), 'nothing');
    });

    afterAll(() => rm(root, { recursive: true, force: true }));

    test('from picture in subfolder', async () => {
        assertJpeg(await request('api/browser/artwork', { path: path.join(root, 'picture'), size: 100 }));
    });

    test('from tag', async () => {
        assertJpeg(await request('api/browser/artwork', { path: path.join(root, 'tag'), size: 100 }));
    });

    test('original size', async () => {
        const response = await request('api/browser/artwork', { path: path.join(root, 'picture') });
        assert.equal(response.status, 200);
        assert.ok(response.data.equals(makeBitmap(400, 300)));
    });

    test('missing', async () => {
        const response = await request('api/browser/artwork', { path: path.join(root, 'nothing'), size: 100 });
        assert.equal(response.status, 404);
    });

    test('outside of music directories', async () => {
        const response = await request('api/browser/artwork', { path: path.dirname(config.musicDir), size: 100 });
        assert.equal(response.status, 403);
    });

    test('scaled artwork of playlist item', async () => {
        await client.addPlaylistItems(0, [path.join(root, 'tag', 'tagged.flac'), tracks.t3]);
        await client.waitPlaybackMetadata();

        assertJpeg(await request('api/artwork/0/0', { size: 100 }));
        assert.equal((await request('api/artwork/0/1', { size: 100 })).status, 404);
        assert.equal((await request('api/artwork/0/0', { size: -1 })).status, 400);
    });
});
