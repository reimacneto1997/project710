# Brabexia 7.1

This repository keeps the Brabexia 7.1 server, its matching client assets,
the original Windows server executables, and the bundled Tibia 7.1 MapEditor.

## Run the server

### Linux x86_64

Install dependencies on Debian/Ubuntu:

```sh
sudo apt install build-essential pkg-config libxml2-dev liblua5.1-0-dev libboost-dev
```

Build and run:

```sh
make -C brabexia
./brabexia/start.sh
```

### Windows 64-bit

`brabexia/otserv.exe` and `otserv-sse2.exe` are the original 32-bit Windows
builds, which run on 64-bit Windows through its 32-bit compatibility layer.
The matching `libxml2.dll`, `iconv.dll`, and `zlib1.dll` are included beside
them. Launch `brabexia/start-server.bat` from Windows.

The source Makefile has an experimental MinGW x64 target:

```sh
make -C brabexia WINDOWS=1
```

It requires a MinGW-w64 environment with Lua 5.1, libxml2, Boost headers, and
pkg-config installed. A newly built Windows x64 executable has not been
produced or tested in this environment; the supplied Windows executables are
the original x86 builds, not outputs from the modified source.

The server reads `brabexia/config.lua`, its data under `brabexia/data/`, and
`brabexia/Tibia.dat`. The default port is 7171/TCP. Set `ip` to the address
clients should use before hosting remotely, then allow that TCP port through
the firewall.

## Client and map editor

- Client: `brabexia/client/`
- MapEditor: `brabexia/tools/map-editor/`

Both are the original 32-bit Windows programs and work on 64-bit Windows.
Run `brabexia/tools/map-editor/start-map-editor.bat` so the editor finds its
matching `Tibia.dat` and `Tibia.spr`.

The server's original map is `brabexia/data/world/mapnovo.xml`. Edit the
separate `mapnovo-editor.xml` copy and keep the original as a backup. The
editor supports this XML map format and the supplied client assets match
Brabexia, but the editor warns that it cannot display 33 item IDs in this
map; saving may discard those entries. Review the saved copy before replacing
the server map.

## Creating accounts

There is no account-creation protocol or website in this 7.1 server. Create
accounts locally on the server with:

```sh
python3 brabexia/tools/create_account.py
```

The tool creates an account number, password, and level-1 character in the
server's XML format. Passwords must be stored as plain text because that is
what this old server expects, so this tool is intentionally local-only; do
not expose it as a public website. Use a unique password and change/remove
the sample accounts before opening the server to the internet.

Character data is now written to XML on logout. The `allowclones` setting is
disabled by default to avoid simultaneous sessions overwriting the same
character file. Local account and character XML files are gitignored and
excluded from release artifacts because they contain plaintext passwords and
player data; create accounts on the server after extracting a release.

## Source and archive notes

The original C++ source and its GPL license are in `brabexia/source/`.
Linux fixes include current Lua 5.1 APIs, 64-bit-safe Lua pointers, exact-case
player-file loading, and persistence for player state/inventory. Some files
in the uploaded RAR were corrupt; unrecoverable unrelated projects and
zero-byte entries were not retained.
