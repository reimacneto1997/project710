# Brabexia 7.1

This repository contains the Brabexia 7.1 OpenTibia server source and data,
its matching Windows client, and the Tibia 7.1 MapEditor. The archive was
named `Tibia710`; the server/client/editor assets identify the project as
Tibia 7.1. This is a legacy community server, not a current official Tibia
service.

## What is included

- `brabexia/source/`: C++ server source and its GPL license.
- `brabexia/data/`: map, item definitions, spells, NPCs, and Lua scripts.
- `brabexia/Tibia.dat`: server-side item/client data.
- `brabexia/client/`: original 32-bit Windows client and matching assets.
- `brabexia/tools/map-editor/`: original 32-bit Windows MapEditor and assets.
- `brabexia/tools/create_account.py`: local account and character creator.
- `.github/workflows/release.yml`: Linux and Windows x64 build/release workflow.

The client, editor, and server use the same `Tibia.dat`; the client and editor
also use matching `Tibia.spr` files. The original Windows server executables
are included for compatibility, but they are 32-bit and are not builds of the
modified source.

## Linux x86_64

On Debian/Ubuntu, install the build dependencies:

```sh
sudo apt update
sudo apt install build-essential pkg-config libxml2-dev liblua5.1-0-dev libboost-dev
```

Build and run from the repository root:

```sh
make -C brabexia
./brabexia/start.sh
```

The build produces `brabexia/otserv`. The launcher starts it with
`brabexia/` as its working directory, which is required for the relative
paths to the configuration, map, item data, and scripts.

## Windows

On 64-bit Windows, the supplied `brabexia/otserv.exe` and
`brabexia/otserv-sse2.exe` are original 32-bit programs and require Windows'
32-bit compatibility support. Their bundled `libxml2.dll`, `iconv.dll`, and
`zlib1.dll` belong beside the executables. Start the server with
`brabexia/start-server.bat`.

The source also has a MinGW-w64 x64 target:

```sh
make -C brabexia WINDOWS=1
```

It requires the MSYS2 UCRT64 toolchain, LuaJIT (the Lua 5.1-compatible
runtime), libxml2, Boost headers, and `pkg-config`. GitHub Actions has
successfully compiled and packaged the Windows x64 source build. CI verifies
compilation and packaging, not an interactive game session on a Windows
desktop. Do not confuse that PE32+ build with the original 32-bit executables.

## Configuration and network access

The server reads `brabexia/config.lua`, content under `brabexia/data/`, and
`brabexia/Tibia.dat`. The default game port is TCP 7171. Before clients on
other machines connect, set `ip` to the server's reachable address and
configure the host firewall/router as appropriate. The default `127.0.0.1`
only accepts local client connections. Review `maxplayers`, `servername`,
`motd`, and the owner/contact fields before hosting.

## Client and map editor

Run the client from `brabexia/client/`. Start the editor with
`brabexia/tools/map-editor/start-map-editor.bat`; the launcher makes sure the
editor finds its local `Tibia.dat` and `Tibia.spr`.

The server's original map is `brabexia/data/world/mapnovo.xml`. A separate
`mapnovo-editor.xml` is provided for experiments. The editor accepts this XML
map format and the supplied client assets, but it cannot display 33 item IDs
present in the map and may discard them when saving. Keep the original map
untouched, inspect editor warnings, and compare the saved map before replacing
the server map.

## Accounts, passwords, and character saves

This server has no account-creation protocol or website. Create an account on
the server machine with:

```sh
python3 brabexia/tools/create_account.py
```

The interactive tool creates a numbered account and a level-1 Knight,
Paladin, or Mage in the server's XML format. Passwords are stored in plain
text because the legacy server expects them that way. **Do not expose the
account tool as a public web service and do not reuse an important password.**
The authentication format should be redesigned before operating a public
server.

Character attributes and inventory are written to XML on logout. The default
`allowclones = 0` prevents simultaneous sessions for the same character from
overwriting one another. A crash or forced shutdown can still lose changes
since the last save. Local account and character XML files are gitignored and
excluded from release artifacts; create accounts after extracting a release.

## CI builds and releases

In GitHub, run **Actions → Build and release Brabexia → Run workflow** to
build and download Linux/Windows artifacts without publishing a release.
Pushing a version tag matching `v*` (for example `v7.1.0`) runs the same
builds and publishes both artifacts as a GitHub Release. The release job
waits for both platform jobs to succeed.

The workflow builds Linux x86_64 on Ubuntu and Windows x64 with MinGW-w64 on
MSYS2. The Windows job bundles the required MinGW runtime DLLs discovered
from the newly built server. CI success is the validation gate for shipping
the Windows source build; the checked-in legacy Windows executables remain
separate.

## Repairs and remaining limitations

Repairs in this working copy include Lua 5.1 and 64-bit pointer compatibility,
portable Linux/Windows file-save handling, safer XML/item parsing, exact-case
player-file lookup, initialized server state, and character/inventory
persistence. Account creation is local and tested. The Linux x86_64 server
has been built and smoke-tested with the bundled map and data.

This remains a very old C++ server. Its protocol parsing and many XML/Lua
paths predate modern defensive practices; passwords are plaintext; saving is
logout-based; and the MapEditor cannot safely round-trip every item in the
map. Treat the server as an isolated hobby project, back up data before
editing, and do not expose it to untrusted networks without a substantial
security and authentication redesign.

Some entries in the uploaded RAR were corrupt or truncated. Unrecoverable
unrelated projects and zero-byte files were not retained.
