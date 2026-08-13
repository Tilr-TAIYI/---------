# Opponent game archive

This directory contains two deliberately separate datasets:

- `map_1/`, `map_2/`, `map_3/`: every parsed replay exposed by account 319's normal
  authenticated game-history UI at the freeze time in `index.json`.
- `public/`: the organizer-published `/share/data.tar.gz`, fetched over the provided
  development SSH account. The original archive and per-file SHA-256 values are retained.

No unlisted or privileged endpoint is used. Credentials are read from process environment
variables and are never written by these tools.

## Reproduce

```powershell
python tools/calibrate_maps.py
$env:GOLDRUSH_KEY = '<session credential>'
python tools/archive_games.py
$env:GOLDRUSH_SSH_PASSWORD = '<development-host credential>'
python tools/fetch_public_data.py --known-hosts '<verified OpenSSH known_hosts file>'
python tools/import_public_data.py
python tools/analyze_games.py
python tools/extract_rounds.py opponent_games/map_1/game_244808.ndjson --output opponent_games/sample_rounds.ndjson
```

`extract_rounds.py` reports observable start/end positions, attempted actions, net
displacement, pickup, decision time, VP spend, trample events and unattributed bomb loss.
It does not invent intermediate positions when collision resolution or fog makes the exact
executed path unobservable.

The authenticated API archiver accepts only an HTTPS base URL and leaves certificate
verification enabled. The SSH fetch requires a pre-populated `known_hosts` file; it never
disables host-key verification.

The organizer's published UI address is plain HTTP. Do not send a login key to it with
`archive_games.py`; use the preserved archive for offline work unless the organizer provides
an authenticated HTTPS endpoint.
