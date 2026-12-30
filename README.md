# Raw Poker for OBS

Shows a live [Raw Poker](https://rawpoker.app) game in [OBS](https://obsproject.com): community cards, pot and players, each as a source of its own. Written in plain C.

Needs OBS 33 or newer. Runs on Windows and on macOS 13 or newer.

## Use it

1. Install it and restart OBS.
2. Under **Sources**, click **+**. Choose **Raw Poker**, then **Add a new Raw Poker**.
3. Paste your stream key from Raw Poker.

The stream key is a secret: anyone who has it can see everyone's cards.

To show several games, add one Raw Poker source for each. To show the same game in another scene, pick it from the list and click **Add existing** instead.

## Build it

On a Mac. Needs Xcode's command line tools, and OBS in `/Applications`.

| Command | What it does |
| --- | --- |
| `make deps` | Fetches OBS's header files. Once. |
| `make dev` | Builds, installs and reopens OBS. |
| `make test` | Checks everything that works without OBS. |
| `make pkg` | Builds the installer. |
| `qa/qa.sh` | Runs a second OBS for testing, apart from your own. |

GitHub builds both installers on every push, and tests the Windows one in the real OBS. Find them under Actions, at the bottom of a run. The Windows parts are in `windows/`.

## Find your way

- `plugin.c` is where OBS starts.
- `table.c` is the source people add. `pieces.c` has the pot and the players, and `arrange.c` puts them in the scene.
- `connection.c` talks to the server, through `websocket.c`. `feed.c` and `decode.c` turn what it says into a `struct game`.
- `board.c`, `pot.c`, `seat.c`, `card.c` and `chips.c` draw the game, with `shapes.effect` on the graphics card.

## License

GPL-2.0, like OBS. The parts by others are in `licenses/`.
