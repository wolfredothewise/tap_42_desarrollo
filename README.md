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
make install        # installs Qt6, pkg-config and cppcheck in an isolated conda environment
make                # server_bin, cli_bin and gui_bin (if Qt6 is present)
make run-server     # ./server_bin data/world.json
make run-client     # CLI client
make run-client-gui # GUI client
make lint           # cppcheck on C and C++ sources
make test           # server protocol smoke test (uses port 4242)
make test-gui       # headless GUI smoke test (currently uses an outdated fixture)
make clean          # remove build artifacts
make re             # clean and rebuild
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
  locks). The pollfd list is updated on accept and disconnect; a separate
  player table is indexed by socket descriptor.
- **Framing**: every client has an input buffer; bytes are split on `\n`
  (fragmentation and coalescing are handled, `\r\n` is tolerated). Lines of
  input exceeding the 1023-byte buffer (including the line terminator) cause
  the connection to be closed; the server does not currently send an
  `ERR 102 LINE_TOO_LONG` response.
- **Output**: replies and events are sent with `send()` using `MSG_NOSIGNAL`.
  Broadcast helpers call the shared sender for each recipient, but currently
  ignore individual send failures.
- **Dispatcher**: `dispatch_command()` validates authentication, splits the
  command and argument, and looks up handlers in `game_commands.c`,
  `game_actions.c`, and `game_social.c`.
- **Disconnects**: player state is removed from the server first, then
  `LEAVE`/`STATS` events are broadcast. Carried items are discarded.
- **Items** are unique instances: `TAKE` unlinks from the room list, `DROP`
  links back. Items and NPCs are matched by id or exact display name
  (case-insensitive); partial names and short IDs are not supported.
- **GUI**: `TapConnection` (socket, framing, FIFO of pending requests so each
  `OK`/`ERR` is matched to the command that caused it, events routed apart),
  `protocol.*` (parsing), `MainWindow` (UI + handlers). Automatic refreshes
  are debounced (150 ms) to avoid command bursts.
- **CLI**: `poll()` on stdin and the socket; input is sent as a raw protocol
  line. It does not translate shortcuts or authenticate automatically: enter
  `CONNECT <username>` after connecting. The CLI accepts an IPv4 address, not
  a DNS hostname.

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
| Extra commands | `INV` is an alias for `INVENTORY`; no other extra commands are implemented. |
| Groups | Numeric server-side group id; `GROUP JOIN <leader>` requires an invitation |
| Chat | the sender also receives the `EVT` (as in the RFC example) |
| Quest status | `QUEST` returns `available` on acceptance and `completed` on completion; `QUESTS` reports `active` / `completed`. |
| Usernames | 1-31 bytes, no whitespace or control characters, unique ignoring ASCII case; UTF-8 validity is not checked |
| Limits | More than 15 commands in a one-second window returns `ERR 429` and disconnects the client; incomplete lines are buffered up to 1023 bytes |
| Connection rate | More than 5 connections from one IP within 3 seconds is logged, not blocked |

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

- `QUEST <npc>` accepts the NPC's quest (state is per player). Acceptance
  returns `quest_id`, `description`, `reward`, and `status`; completion returns
  `quest_id`, `reward`, and `status`. Progress is shown by `QUESTS`.
- `fetch` quests: progress starts at 0 when accepted and increases when the
  matching target item is taken. Calling `QUEST <npc>` again completes the
  quest once progress reaches the required count; the implementation does not
  currently remove the target items from inventory.
- `kill` quests: progress increases when the matching NPC is defeated by the
  player.
- Only one quest is tracked per player; accepting another quest replaces the
  current quest and its progress.
- A clone of the reward item is added to the player's inventory.
- A completed quest returns `ERR 406`. No dependencies between quests.
- `QUESTS` lists active (with progress) and completed quests.

## World Design

`data/world.json` contains 10 rooms and 24 directed exits (12 bidirectional
connections) forming interconnected circuits. The Nexus Plaza connects north
to the Archive, east to the Black Market, and south to the Foundry. 5 NPCs
cover dialogue (ZeroCool), quest-giver (Vesper and Commander Vance), and enemy
roles (Scrap Hound and Malakor). 7 item definitions include 6 obtainable items
and 1 unobtainable monolith. 2 quests cover one fetch objective and one kill
objective.
The loader validates exits, items, NPCs, quests and roles at start-up.

## Server Logging

One JSON object per line: `timestamp` (UTC, milliseconds), `level`, `event`,
and optional `ip`, `player`, and `detail` fields. INFO goes to stdout,
WARN/ERROR to stderr, so
`./server_bin w.json 2>warnings.log | tee full.log` splits them.
The current event names include `CLIENT_CONNECT`, `CLIENT_DISCONNECT`,
`PLAYER_AUTH`, `COMMAND_RECEIVED`, `SERVER_RESPONSE`, `WORLD_MOVE`,
`WORLD_ITEM_TAKE`, `WORLD_ITEM_DROP`, `WORLD_NPC_TALK`, `WORLD_COMBAT_WIN`,
`WORLD_PLAYER_RESPAWN`, `QUEST_ACCEPTED`, `QUEST_COMPLETED`,
`RAPID_CONNECTIONS`, and `COMMAND_FLOODING`. Per-IP rapid connections are
logged; the server does not block them.
Monitoring: `tail -f full.log | grep '"level":"WARN"'`.

## Group Contributions

- vhedo-ga: server, world parser, and game implementation.
- pmelo-cl: GUI client, project structuring, and README.

## Building and Running

Requirements: gcc, g++ (C++17), make, pkg-config, Qt6 Widgets+Network
(`qt6-base-dev`) for the GUI, cppcheck for `make lint`.
Start a server (`make run-server`), then as many clients as you want:
`./cli_bin [IPv4] [port]` and `./gui_bin [host] [port] [username]`.
The server listens on port 4242. The CLI defaults to `127.0.0.1:4242`; after
it connects, send `CONNECT <username>`. Without arguments the GUI shows a
connection dialog.

## Testing

- `make test`: starts the server on port 4242 and uses Bash `/dev/tcp` to check
  greeting, authentication, initial `LOOK`, movement, and `STATUS`.
- `make test-gui`: builds and starts the headless Qt smoke executable against
  the live server on port 4242. **This test currently fails**: its fixture
  expects a different game world (Spanish tavern, mug, goblin), not the world
  in `data/world.json`.
- Manual multiplayer: two terminals with `nc localhost 4242` (`CONNECT a`,
  `CONNECT b`, `CHAT GLOBAL hi`, `MOVE north`...) or a mix of CLI and GUI.
- Combat: move to the Cooling Tunnels, attack the Scrap Hound, and use
  `STATUS` to verify HP. A player defeated at 0 HP respawns at Nexus Plaza.
- Quests: `QUEST Vesper` in the Shattered Archive, go west to the Frozen Tape
  Vault, `TAKE Quantum Cipher Key`, and `QUEST Vesper` again to complete it.
