import { describe, test, assert } from 'vitest';
import { client, setupPlayer } from './test_env.js';

// Players used in tests have no media library configured
describe('library api', () => {
    setupPlayer();

    test('get library info', async () => {
        const { library } = await client.get('api/library');

        assert.equal(library.isAvailable, false);
        assert.equal(library.isReady, false);
        assert.ok(typeof library.revision === 'number');
        assert.ok(library.features.includes('folderArtwork'));
        assert.ok(library.features.includes('labels'));
        assert.ok(library.features.includes('search'));
        assert.ok(library.features.includes('trackInfo'));
        assert.ok(library.features.includes('styles'));
        assert.ok(library.features.includes('rating'));
    });

    test.each(['albums', 'artists', 'genres', 'composers', 'labels', 'styles', 'tracks', 'track-info?path=x&columns=%25path%25'])('get %s when not available', async (name) => {
        let failed = false;

        try
        {
            await client.get(`api/library/${name}`);
        }
        catch (err)
        {
            failed = true;
        }

        assert.ok(failed);
        assert.ok((await client.getPlayerState()).info);
    });
});
