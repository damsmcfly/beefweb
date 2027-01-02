<img src="docs/logo.svg" alt="" width="96">

# Rimokon Server

Connects [foobar2000](https://www.foobar2000.org) to the
[Rimokon](https://github.com/damsmcfly/rimokon-for-foobar2000) app for Android.

Rimokon Server is a modified version of [Beefweb](https://github.com/hyperblast/beefweb) by Hyperblast
([MIT License](LICENSE)). It adds:

- the media library: albums, artists, genres, styles, composers, labels, search and recently added albums
- search in all tags, which also understands the queries of foobar2000
- covers of folders, without any setup
- small versions of covers, which load faster
- a web interface which looks like the app, for computers, phones and everything else with a browser

## How to install

For foobar2000 on Windows, 32-bit and 64-bit.

1. Download `foo_rimokon.fb2k-component` from the [releases](https://github.com/damsmcfly/rimokon-server/releases).
2. In foobar2000, open _File > Preferences > Components_, click _Install..._, choose the file, and let foobar2000 restart.
3. In _Preferences > Tools > Rimokon Server_, add your music directories. They are what the app shows as Folders.
4. If Windows asks, allow foobar2000 on private networks.
5. Open Rimokon on your phone and tap _Find on my network_.

### In the browser

Open `http://localhost:8890` on the computer with foobar2000. On other devices in your network, use the address of that computer
instead of `localhost`, for example `http://192.168.1.5:8890`. There is nothing to install.

<p>
  <img src="docs/screenshots/web-playing.png" alt="Playing, in the browser" width="49%">
  <img src="docs/screenshots/web-recently-added.png" alt="Recently added, in the browser" width="49%">
</p>

### If you have Beefweb already

Both can be installed at the same time. They have separate settings and ports: 8890 for Rimokon Server, 8880 for
Beefweb. Rimokon also works with Beefweb alone, but without the additions above.

## Security

The connection isn't encrypted. Don't make the port reachable from the internet. If others use your network,
set a password in the settings.

## For developers

The HTTP API is that of Beefweb, with additions. See its [definition](docs/player-api.yml), the
[advanced configuration](docs/advanced-config.md) and the [building instructions](docs/building.md).
The web interface is in `js/webui`, in plain JavaScript without any libraries.

The changes are on the branch `library`; `master` is the original.

If you like this, [Beefweb's author accepts donations](https://hyperblast.org/donate/) too.

## Disclaimer

Rimokon Server is unofficial, and not affiliated with the authors of foobar2000 or Beefweb. Please report problems with it
here, not to them.

## License

Copyright © 2026 Damien Gosset ([sweeep.fr](https://www.sweeep.fr/))\
Based on Beefweb, Copyright © 2015-2026 Hyperblast

Rimokon Server is free software under the [MIT License](https://github.com/damsmcfly/rimokon-server/blob/library/LICENSE).
You may use, change and share it, as long as you keep the
copyright notice and the license with it.
