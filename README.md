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
make run-server     # ./server_bin data/world.json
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

AI usage: AI assistance was used to review protocol compliance, identify build
and documentation inconsistencies, and suggest focused Makefile and README
changes. The team reviewed the resulting code and documentation and retained
responsibility for understanding and validating the implementation.

## Architecture

- **Concurrency model**: single thread, single `poll()` loop (no threads, no
  locks). The pollfd array is rebuilt on every iteration from the player list,
  so adding or removing players never desynchronises it.
- **Framing**: every client has an input buffer; bytes are split on `\n`
  (fragmentation and coalescing are handled, `\r\n` is tolerated). Lines of
  1024 bytes or more get `ERR 102 LINE_TOO_LONG` and are discarded.
- **Output**: replies and events are sent with `send()` using `MSG_NOSIGNAL`.
  Broadcast helpers call the shared sender for each recipient. A failed send
  causes the receive loop to close the affected client.
- **Dispatcher**: `dispatch_command()` validates authentication, splits the
  command and argument, and looks up handlers in `game_commands.c`,
  `game_actions.c`, and `game_social.c`.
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
| `LOOK` | The RFC room/player/item/NPC structure is returned. |
| Extra error codes | `400 UNKNOWN_COMMAND`, `400 INVALID_CHAT`, `400 INVALID_GROUP_CMD`, `429 RATE_LIMIT_EXCEEDED`, and other argument-specific errors documented by server responses |
| Extra events | Standard ROOM, GLOBAL, GROUP, and STATS events. Combat and quest state are primarily returned in command JSON. |
| Extra commands | No additional commands are implemented by the server. |
| Groups | Numeric server-side group id; `GROUP JOIN <leader>` requires an invitation |
| Chat | the sender also receives the `EVT` (as in the RFC example) |
| Quest status | `active` / `completed` (RFC example shows `available`) |
| Usernames | 1-32 bytes, valid UTF-8, no spaces or control characters, unique ignoring ASCII case |
| Limits | 15 commands/s per client (`ERR 429` after the limit); incomplete lines are buffered up to 1023 bytes |

## Combat System

- Players start with 100 HP and have fixed base attack damage of 15.
- `ATTACK`: the player deals base damage plus 10 if the player has at least
  one inventory item, then the enemy immediately counter-attacks for fixed
  damage. The player acts first.
- `STATUS`: reports `healthy` above 50 HP and `wounded` at or below 50 HP.
- At 0 HP the player respawns in the spawn room with 50 HP.
- A dead NPC remains at 0 HP; automatic NPC respawn is not implemented.
- `ATTACK` returns attacker HP, target HP, damage, and `combat`, `defeated`,
  or `respawned` status. Combat and respawn events are written to the log.

## Quest System

- `QUEST <npc>` accepts the NPC's quest (state is per player) and returns
  `quest_id`, `description`, `reward`, `status`, and quest progress.
- `fetch` quests: progress starts at 0 when accepted and increases when the
  matching target item is taken. Calling `QUEST <npc>` again completes the
  quest once progress reaches the required count; the implementation does not
  currently remove the target items from inventory.
- `kill` quests: progress increases when the matching NPC is defeated by the
  player.
- A clone of the reward item is added to the player's inventory.
- A completed quest returns `ERR 406`. No dependencies between quests.
- `QUESTS` lists active (with progress) and completed quests.

## World Design

`data/world.json` contains 10 rooms and 13 directed connections forming
interconnected circuits. The Nexus Plaza connects north to the Archive, east
to the Black Market, and south to the Foundry. 5 NPCs cover dialogue
(ZeroCool), quest-giver (Vesper and Commander Vance), and enemy roles
(Scrap Hound and Malakor). 7 item definitions include 6 obtainable items and
1 unobtainable monolith. 2 quests cover one fetch objective and one kill
objective.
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

- vhedo-ga: server, world parser, and game implementation.
- pmelo-cl: GUI client, project structuring, and README.

## Building and Running

Requirements: gcc, g++ (C++17), make, pkg-config, Qt6 Widgets+Network
(`qt6-base-dev`) for the GUI, cppcheck for `make lint`.
Start a server (`make run-server`), then as many clients as you want:
`./cli_bin [host] [port] [username]` and `./gui_bin [host] [port] [username]`
(without arguments the GUI shows a connection dialog).

## Testing

- `make test`: starts the server on port 4242 and uses Bash `/dev/tcp` to check
  greeting, authentication, initial `LOOK`, movement, and `STATUS`.
- `make test-gui`: builds and starts the headless Qt smoke executable against
  the live server on port 4242. The executable checks GUI state and interactions.
- Manual multiplayer: two terminals with `nc localhost 4242` (`CONNECT a`,
  `CONNECT b`, `CHAT GLOBAL hi`, `MOVE north`...) or a mix of CLI and GUI.
- Combat: move to the Cooling Tunnels, attack the Scrap Hound, and use
  `STATUS` to verify HP. A player defeated at 0 HP respawns at Nexus Plaza.
- Quests: `QUEST Vesper` in the Shattered Archive, go west to the Frozen Tape
  Vault, `TAKE Quantum Cipher Key`, and `QUEST Vesper` again to complete it.
