# pi-lobby

The lobby and relay server for network play between Pis (GoldenEye deathmatch first). It runs on the droplet behind
`pi.munden.org`, TCP port 27007. It keeps the list of open games and passes the players' button presses to each other
during a match. It stores nothing: no accounts, no files, no logs of who played. Protocol: `PROTOCOL.md`.

## Install or update (DigitalOcean web console, as root)

```sh
curl -fsSL https://raw.githubusercontent.com/munden/pi-games/claude/great-franklin-wi51lr/server/pi-lobby/install.sh | sh
```

That builds `pilobby.c` (one C file, no libraries) and runs it as the service `pilobby`, as its own unprivileged user,
restarted automatically and at boot. If the droplet has a DigitalOcean cloud firewall, allow inbound TCP 27007 there.

```sh
systemctl status pilobby          # is it running
journalctl -u pilobby -n 50       # what it said
systemctl restart pilobby         # restart (running matches end)
```

A healthy server says `pilobby: listening on port 27007 (protocol versions 1 and 2)` in the journal. If that line does
not mention both versions, an older copy is running: run the install line again.

**Two protocol versions, one server.** GoldenEye and Super Mario 64 speak version 1 (every machine simulates the match
and sends its buttons to every other). The copy of this server in the PiDen repository was moved on to version 2 (the
host is the authority) and no longer answered version 1 games: they got "UPDATE THE GAME" and could not connect. This
copy is that version 2 server with version 1 added back, so both kinds of game work against the same droplet. Players
of different versions never see each other's games.

Limits built in: 128 connections, 8 per address, 32 games, 4 players a game, 1400 bytes a message, HELLO within 5 s,
silent connections closed after 30 s (version 1: 90 s, its games send nothing while a level loads), flood limits per
connection. Only players with the same game and game build see each other's games.

Status: on a development machine it passes the 72 scripted checks written for the version 2 server (wrong-version
check adapted) and 15 for version 1, under AddressSanitizer, and real GoldenEye clients played 2- and 3-player matches
through it for about 1,900 frames with equal checksums. Not run on the droplet from here: the build machine cannot
reach port 27007 on `pi.munden.org`.
