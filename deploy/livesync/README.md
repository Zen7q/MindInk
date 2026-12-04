# MindInk LiveSync

The Pi runs CouchDB 3.5.0 and [LiveSync Bridge](https://github.com/vrtmrz/livesync-bridge)
at commit `1c252305bbddcacd200b8560d3bb786afe0906e9`. The Mac uses the official
[Self-hosted LiveSync](https://github.com/vrtmrz/obsidian-livesync) release 1.0.52.
Bridge connects the Markdown directory to CouchDB; CouchDB alone cannot watch files.

## Installed layout

- Pi stack: `/opt/mindink-livesync/compose.yml`.
- Existing backend vault: `/opt/mindink/data/vault` (read/write Bridge mount).
- CouchDB database: `mindink`, dedicated non-admin user, end-to-end content encryption.
- CouchDB is bound only to Pi Tailscale IP on port 5984, with authenticated access.
- Private runtime config/credentials and pre-sync vault archive: `/opt/mindink-livesync/runtime/`.
  Never commit or share these files. Keep a private backup of the encryption passphrase.
- Docker volumes: `mindink-livesync_couchdb-data`, `mindink-livesync_bridge-state`,
  `mindink-livesync_bridge-data`. Do not remove volumes during an update.
- Local Mac vault: `~/MindInk`, outside iCloud. Only this vault
  enables LiveSync. The existing «Моя дошка» vault is independent.
- Previous `dev.biniodev.mindink-vault-sync` LaunchAgent is unloaded and its plist
  renamed `.plist.disabled`. Existing iCloud copies remain; they are not active sync targets.

LiveSync is bidirectional: edits, renames and deletions can propagate. The Pi
backend watcher reindexes edited Markdown. Back up both Markdown and CouchDB.
Firmware's SD result cache is a snapshot; Obsidian edits do not currently refresh
already cached note bodies on the e-ink device. Empty directories do not replicate
as independent notes; category folders appear when they contain synced files.

## Operations

Run on Pi:

```sh
cd /opt/mindink-livesync
sudo docker compose -f compose.yml ps
sudo docker compose -f compose.yml up -d --wait --wait-timeout 90
sudo docker compose -f compose.yml stop
```

Both services have health checks and `restart: unless-stopped`. Bridge runs as
UID/GID1000 to match the backend vault. On initial provisioning, ensure the two
Bridge volumes are owned by that UID; do not change CouchDB volume ownership.
For the installed stack:

```sh
sudo docker exec --user 0 mindink-livesync-bridge-1 \
  chown -R 1000:1000 /deno-dir/location_data /app/data
```

Runtime credentials were generated locally, not placed in the repository. The
compose example needs `.env`, `runtime/couchdb.env`, `runtime/bridge/config.json`
and the pinned upstream checkout at `bridge-src` before a fresh installation.
The running stack is already provisioned; do not reset its database to configure
another device.

## iPhone

1. Install Tailscale, join the same account/tailnet and keep it connected.
   Exit Node mode is unnecessary for this connection.
2. Create a local **MindInk** vault in Obsidian; leave **Store in iCloud** off.
3. Install and enable **Self-hosted LiveSync** from Community plugins.
4. On the configured Mac: LiveSync settings → **Copy the current settings to a
   Setup URI** or **Show QR code**. Transfer privately, then import on iPhone.
   Setup data contains credentials: never post it in issues or commit it.
5. For iPhone HTTPS, first enable Serve/HTTPS in the Tailscale admin page shown
   by `tailscale serve`. The owner enabled this permission; the installed Serve endpoint is active.
   Then configure on Pi:

```sh
sudo tailscale serve --bg --https=8443 http://100.64.0.10:5984
```

Replace the example Tailscale IP and hostname with your own. The private client URL is
`https://raspberrypi.your-tailnet.ts.net:8443`. Update the Mac connection URL to this
verified endpoint before exporting a new Setup URI. A separate encrypted iPhone
   setup page with the HTTPS endpoint has already been generated locally. Do not use Funnel or expose
CouchDB publicly. The Mac currently uses private HTTP over the encrypted Tailscale
network; HTTPS certificate and authenticated database access were verified after the
owner enabled Serve. Physical iPhone import remains **TODO(verify)**.

## Verified 2026-11-26

A disposable Markdown probe traveled Pi → CouchDB → Mac; a Mac edit traveled back
to the Pi. Moving the probe to Mac `.trash` propagated deletion to Pi, while its
local recovery copy remains. Both Bridge peers reported healthy/watch active.
Logs in the MindInk workspace: `logs/livesync-roundtrip3.log` and
`logs/livesync-final-health.log`. The iPhone itself and cold-boot recovery remain
**TODO(verify)**.
