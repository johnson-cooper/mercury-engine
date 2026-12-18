# Dedicated server configuration

First [export a dedicated server folder](host-game.html). Use the generated `server.cfg` for
the selected game and keep `GAME.PAK` beside the server.

## 1. Edit and launch

Set one `key=value` per line. The file can contain blank lines and comments starting with
`#`. The parser accepts up to 4096 bytes. Save and launch with the command in the generated
README. In loopback tests, check the server says it is listening before opening clients.

## 2. Set the seats and match rules

| Setting | Meaning and accepted values |
|---|---|
| `address`, `port` | IPv4 interface and UDP port from 0 to 65535. The default is loopback on 47800. |
| `pak` | Package path, fewer than 256 characters. |
| `players`, `min_players` | Seat count and minimum required to start, each 1 to 4 in the shared parser. The minimum cannot exceed the seat count. |
| `rotation` | Up to eight comma-separated cooked scene numbers, each 1 to 64. |
| `score_limit`, `time_limit` | Arena score from 1 to 99 and time from 0 to 3600 seconds. |
| `ready` | Arena ready check. Accepts `yes`, `on`, `1`, `no`, `off`, `0`. |
| `countdown`, `results` | Time in each phase, 1 to 3600 seconds. |
| `join_wait`, `stats` | Join wait and statistics intervals, 0 to 3600 seconds. |
| `rejoin` | Seat reservation window, 3 to 3600 seconds. |
| `log`, `log_bytes` | Log path under 256 characters and size from 4096 to 67108864 bytes. |
| `ai` | Racing computer cars, 0 to 3. Total human seats and computer cars cannot exceed four. |
| `grace` | Racing time after the first finish, 1 to 600 seconds. |

## Common mistakes

The shared parser knows all keys. Use settings shown by your game's generated configuration
because each host uses a subset. An unknown or repeated key is a configuration error. For RPG
co-op, the supported keys are `pak`, `address`, `port` and `stats`.

## Next

[Multiplayer game types and config examples](networking.html).
