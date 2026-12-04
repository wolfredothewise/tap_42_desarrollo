*This project has been created as part of the 42 curriculum by vhedo-ga and pmelo-cl.*

# TAP - The Answer Protocol

## Description

A small multiplayer text adventure (MUD). A TCP server written in C holds a
shared world (rooms, items, NPCs, quests, combat). Two clients talk to it
through the line-based protocol RFC 42TAP: a CLI client (C) and a GUI client
(C++17 / Qt6). Everything runs without persistence: the state resets when the
server restarts.

## Instructions

```
make install        # checks tools, explains how to get Qt6 and cppcheck
make                # server_bin, cli_bin and gui_bin (if Qt6 is present)
make run-server     # ./server_bin data/dummy_world.json 4242
make run-client     # CLI client
make run-client-gui # GUI client
make lint           # cppcheck on C and C++ sources
make test           # protocol smoke test (needs only bash)
make test-gui       # GUI smoke test, headless (QT_QPA_PLATFORM=offscreen)
make clean | re
```

## Resources

- RFC 42TAP (attached to the subject), RFC 2119, RFC 5234, RFC 3629.
- Beej's Guide to Network Programming; `poll(2)`, `send(2)`, `recv(2)` man pages.
- Qt 6 documentation (QTcpSocket, QWidget, moc).
- cJSON (https://github.com/DaveGamble/cJSON), bundled in `server/lib/cjson`.

AI usage: <FILL IN HONESTLY: which parts were generated with AI (protocol
layer of the server, CLI client, GUI client, Makefile, tests), how each was
reviewed, and what you rewrote or can explain line by line.>

## Architecture

- **Concurrency model**: single thread, single `poll()` loop (no threads, no
  locks). The pollfd array is rebuilt on every iteration from the player list,
  so adding or removing players never desynchronises it. One tick per second
  handles NPC respawn and HP regeneration.
- **Framing**: every client has an input buffer; bytes are split on `\n`
  (fragmentation and coalescing are handled, `\r\n` is tolerated). Lines of
  1024 bytes or more get `ERR 102 LINE_TOO_LONG` and are discarded.
- **Output**: each client has an output queue. `send()` is done with
  `MSG_DONTWAIT | MSG_NOSIGNAL`; the remainder waits for `POLLOUT`. A client
  whose queue exceeds 64 KiB is dropped. A failed send never interrupts a
  broadcast: the player is only flagged `closing` and swept after the loop.
- **Dispatcher**: `dispatch.c` validates (UTF-8, control characters, rate),
  splits the line and looks the command up in a table of handlers
  (`cmd_core.c`, `cmd_items.c`, `cmd_group.c`, `cmd_combat.c`, `cmd_quest.c`).
- **Disconnects**: player state is removed from the server first, then
  `LEAVE`/`STATS` events are broadcast. Carried items fall to the room.
- **Items** are unique instances: `TAKE` unlinks from the room list, `DROP`
  links back. Items and NPCs are matched by id, short id (`herbs`), display
  name (`Hierbas curativas`, multi-word) or a single word of the name.
- **GUI**: `TapConnection` (socket, framing, FIFO of pending requests so each
  `OK`/`ERR` is matched to the command that caused it, events routed apart),
  `protocol.*` (parsing), `MainWindow` (UI + handlers). Automatic refreshes
  are debounced (150 ms) to avoid command bursts.
- **CLI**: `poll()` on stdin and the socket, friendly commands translated to
  RFC syntax (`n`, `take herbs`, `say hi`...), `raw <line>` or any RFC command
  in capitals is sent verbatim.

## Protocol Implementation

Both clients accept the variations found between the RFC and the subject
(`WHO` as `players=N` or `{"room":[...],"server":N}`, `TALK` as plain text or
`{"npc":..., "dialogue":...}`), so they can talk to other groups' servers.

Server choices and extensions (clients ignore what they do not know):

| Item | Behaviour |
|---|---|
| `WHO` / `TALK` | RFC form: `OK players=N`, `OK <dialogue>` |
| `LOOK` | RFC keys plus `item_names`, `npc_names`, `npc_roles` |
| Extra error codes | 101 UNKNOWN_COMMAND, 102 invalid/missing argument, 103 NOT_AUTHENTICATED, 202 INVALID_NAME, 203 ALREADY_CONNECTED, 407 NOT_OBTAINABLE, 408 PLAYER_NOT_FOUND, 409 NOT_INVITED, 410 GROUP_NOT_FOUND, 411 NOT_IN_COMBAT, 412 INVENTORY_FULL, 902 RATE_LIMITED |
| Extra events | `EVT ROOM ITEM TAKEN/DROPPED <user> <item>`, `EVT ROOM NPC SPAWN <npc>`, `EVT ROOM COMBAT HIT/COUNTER/VICTORY/DEFEAT/FLEE ...`, `EVT QUEST PROGRESS <quest> <n>/<m>` |
| Extra commands | `DEFEND`, `FLEE` |
| Groups | group id = leader's name; `GROUP JOIN <leader>` requires an invitation |
| Chat | the sender also receives the `EVT` (as in the RFC example) |
| Quest status | `active` / `completed` (RFC example shows `available`) |
| Usernames | 1-32 bytes, valid UTF-8, no spaces or control characters, unique ignoring ASCII case |
| Limits | 12 items per player, 40 commands/s per client (`ERR 902`; 50 excess lines disconnect), 8 connections per IP in 10 s, 64 clients |

## Combat System

- Players have 100 HP. A "turn" is one command; the player always acts first
  and the NPC answers immediately (initiative: player, then NPC).
- `ATTACK`: damage `8..14`, 10 % critical (x2). Counter-attack:
  `npc.damage * (80..120) / 100`. Combat lasts 10 s after the last action.
- `DEFEND`: the counter-attack is halved and the player recovers 5 HP.
- `FLEE`: 50 % chance to escape through a random exit; otherwise a full counter.
- `STATUS`: `healthy`, `wounded`, `critical` or `combat`. Out of combat the
  player regenerates 1 HP per second.
- At 0 HP the player respawns in the spawn room with 50 HP. A dead NPC
  respawns after 30 s. Every combat step is logged and broadcast to the room.
- Reply of `ATTACK`/`DEFEND`/`FLEE`: `attacker_hp`, `target_hp`, `damage`,
  `counter`, `status` (`combat`, `defending`, `victory`, `defeated`, `fled`),
  `target`, `critical`, `room`.

## Quest System

- `QUEST <npc>` accepts the NPC's quest (state is per player) and returns
  `quest_id`, `description`, `reward`, `status`, `progress`.
- `fetch` quests: progress = how many target items the player holds; calling
  `QUEST <npc>` again with enough items completes it manually, consuming the
  items. `kill` quests: progress increases when the target NPC dies and the
  player is in combat in that room (cooperative credit).
- Reward: a clone of the reward item goes to the inventory (needs free space).
- A completed quest returns `ERR 406`. No dependencies between quests.
- `QUESTS` lists active (with progress) and completed quests.

## World Design

`data/dummy_world.json`: 8 rooms and 9 connections, so 2 independent loops:
Square - Market - Blacksmith - Tavern - Square, and Square - Alley - Gate -
Square. Branches: Tavern up to the Upstairs hallway, Alley north to the
Sewers. NPC roles: dialogue (guard, merchant), quest (innkeeper, smith,
captain), enemy (goblin in the Alley, giant rat in the Sewers). 11 items
(2+ obtainable in the world), 3 quests (2 fetch, 1 kill).
The loader validates exits, items, NPCs, quests and roles at start-up.

## Server Logging

One JSON object per line: `ts` (UTC, ms), `level`, `event`, `player`, plus
event fields. INFO goes to stdout, WARN/ERROR to stderr, so
`./server_bin w.json 2>warnings.log | tee full.log` splits them.
Events: `server_start/stop`, `connect`, `disconnect` (with IP), `player_join`,
`command` (player, command, arguments), `response` (every OK/ERR; ERR is
WARN), `world_change`, `combat_*`, `quest_*`, `group_*`, `npc_interaction`,
`connection_refused`, `command_flood`, `flood_disconnect`.
Abuse detection: per-client command rate and per-IP connection rate.
Monitoring: `tail -f full.log | grep '"level":"WARN"'`.

## Group Contributions

<FILL IN: who did the server, CLI, GUI, world design and README.>

## Building and Running

Requirements: gcc, g++ (C++17), make, pkg-config, Qt6 Widgets+Network
(`qt6-base-dev`) for the GUI, cppcheck for `make lint`.
Start a server (`make run-server`), then as many clients as you want:
`./cli_bin [host] [port] [username]` and `./gui_bin [host] [port] [username]`
(without arguments the GUI shows a connection dialog).

## Testing

- `make test`: connects with plain bash (`/dev/tcp`) and checks greeting,
  auth, LOOK/MOVE/TAKE/DROP/TALK/QUEST/STATUS/WHO/CHAT/GROUP/QUIT and errors.
- `make test-gui`: drives the real `MainWindow` headless against a live
  server (moves, takes, chat from a 2nd player, group, combat) and saves
  screenshots to `/tmp/gui_shot*.png`.
- Manual multiplayer: two terminals with `nc localhost 4242` (`CONNECT a`,
  `CONNECT b`, `CHAT GLOBAL hi`, `MOVE north`...) or a mix of CLI and GUI.
- Combat: go east from the Square to the Alley, `ATTACK goblin`, `DEFEND`,
  `FLEE`; with a 2nd player in the room check the `EVT ROOM COMBAT` events.
- Quests: `QUEST captain` (Gate), kill the goblin, `QUEST captain` again.
  Fetch: `QUEST innkeeper`, `TAKE herbs` in the Alley, `QUEST innkeeper`.
