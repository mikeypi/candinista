# Candinista Configurator v1.1 — user guide

The configurator is a single browser HTML application and an optional
loopback HTTP service. It works with the native Candinista CAN dashboard
on a Linux/Raspberry Pi system. The configurator does not transmit CAN
frames and does not automatically run, stop, or restart Candinista.

## 1. Installation

### Existing v1.0 checkout

Apply the v1.1 patch from the project root using `git apply --check` first.
This release adds a per-CAN-ID logging grid and extends the native YAML
loader and logger with enable flags. Rebuild the native executable using
the commands below before saving or validating YAML with the new fields.
Stop/restart the Python service and reload the browser. Existing YAML
files continue to work without modification.

### Requirements

| Component | Requirement |
| --- | --- |
| Local browser mode | Modern Firefox or Chromium-based browser; HTML file, local YAML and optional local CAN dump |
| Remote mode | Linux/Pi, Python 3.8 or later, SSH access; only Python standard library |
| Native validation / remote writes | Compatible built Candinista executable supporting `-p` and its configuration environment variables |
| Live monitoring | Configured Linux SocketCAN interface, permission to open it; classic CAN |
| DSEG7 preview font | Optional DSEG7 Classic Regular installed on the Pi, or explicit font path |
| Regression tests | Node.js 18+ for JS tests; Python standard library for HTTP/socket tests |

Build or rebuild the native application using the project's
normal CMake workflow with GTK4, libcyaml and their development headers:

```sh
cmake -S . -B build
cmake --build build
```

This guide assumes that the existing native program and CAN interface
already work. It does not change vehicle hardware or CAN bitrate.

### Start the remote service

On the Pi, from the checkout:

```sh
cd ~/candinista
python3 tools/candinista-server.py --quiet
```

By default the server uses the project-root `config.yaml`, the
`build/candinista` executable, and port 8080. To choose different paths:

```sh
python3 tools/candinista-server.py --quiet \
  --config /home/joe/candinista/config.yaml \
  --binary /home/joe/candinista/build/candinista \
  --browse-root /mnt/recordings
```

Change the example paths to existing paths on your Pi; omit
`--browse-root` if no additional directory is needed. You can repeat it
for multiple locations. `--port 8080` is optional. `--quiet` or
`-q` suppresses only successful live snapshot request logging; other
requests and errors remain visible. Stop an existing foreground server
with Ctrl-C before replacing it.

On your Mac or other computer, in a separate terminal:

```sh
ssh -N -o ExitOnForwardFailure=yes -L 127.0.0.1:8080:127.0.0.1:8080 sdcc2
```

Replace `sdcc2` with the Pi's SSH hostname/alias. Keep that connection
open, then visit <http://localhost:8080> in Firefox. If choosing
another server port, use the same port at both ends of the tunnel and
in the browser URL; the service checks Host and Origin.

The version is shown in the browser heading and the service's startup
message. The CLI and read-only endpoint are available for troubleshooting:

```sh
python3 tools/candinista-server.py --version
curl http://localhost:8080/api/version
```

The first command prints the version of the server source on disk; the
second reports the server currently running behind the tunnel. Both
should report 1.0 after the upgrade.

**Security:** the service listens on 127.0.0.1 and is intended for the
operator's SSH tunnel, not as a public web service. Run it as your
ordinary user, not root. The service has no separate user authentication;
local processes with access to the allowed loopback service may use it.
Do not add broad file-picker roots unnecessarily or expose the port
to the LAN/internet.

### Standalone and release archive

For local/offline use, open `tools/candinista-configurator.html` directly
in Firefox. Load a local YAML and/or candump from the Load menu. Local
editing, basic validation, export, comparison, dependencies, discovery
and playback are available without a Pi (discovery can use playback).
Native validation, remote save and the live monitor require the server.

The release archive contains the same browser file and Python service,
the existing browser log analyzer, tests, docs and license. Extract it
to a separate directory. It intentionally includes no native binary or
working YAML. To run it beside an existing Candinista installation,
explicitly supply `--config` and `--binary` pointing into the native
checkout. For the full native system and its data files, use the normal
Candinista checkout; the incremental patch is the preferred upgrade.

The older log analyzer's recording list is relative to the service's
project root (root dumps and its `datalogs/` directory). When running an
extracted release separately, that list therefore points to the extracted
directory, not the native checkout. The configurator's remote file picker
can still browse the allowed native directory.

## 2. File and configuration workflow

No configuration is loaded automatically. Use **Load**:

- **New configuration…** creates an untitled in-memory configuration,
  Classic style, amber theme and 100 ms default logging interval, with empty sensor
  and panel lists. It is an editing starting point, not a working
  vehicle dashboard.
- **Configuration · Remote…** opens a picker for the Pi. The Default
  configuration button selects the server's startup file; navigate to
  other directories or enter a full file path to select another YAML.
- **Configuration · Local…** opens a browser file picker on your computer.
- **CAN dump · Local… / Remote…** loads a recording independently of
  the configuration.

The status header shows the actual configuration, local/remote source and
modified/unmodified state. Edit **Undo / Redo** or use Cmd-Z /
Cmd-Shift-Z (Ctrl-Z / Ctrl-Y or Ctrl-Shift-Z on Linux/Windows) outside
input fields and modal dialogs. New edits after Undo discard the redo
branch. Loading or restoring resets history. Saving to Remote retains
history and updates the baseline. New files remain modified until saved
to Remote. Leaving a modified page invokes the browser's unsaved-changes
warning, subject to browser behavior.

Remote file selection is confined to visible regular files and directories
under the Pi user's home, server project directory, startup config
directory and explicitly supplied browse roots. Hidden entries, symlinks,
special files and parent traversal are excluded. The YAML picker accepts
.yaml/.yml (and the explicit default config); CAN dumps accept .out,
.dump, .candump, .txt, .log or the name candump. Browse lists are limited
to 2,000 entries; use the absolute path field for an eligible file not
listed. The server limits configs and JSON request bodies to 2 MiB and
remote dumps to 64 MiB. JSON escaping adds overhead to write requests.

## 3. Edit the dashboard

**Dashboard** is the panel layout editor. Choose a layer and select a
panel; use **Panel Properties**, **Panel Location**, or **Associated
Sensors**. Select a vacant grid cell or **Add panel…** to create one.
Panels at the same row/column anchor on alternate layers must have
identical spans and distinct layer numbers. Rectangles anchored at
different positions may not overlap, even across layers. The editor
supports a 32 x 32 grid and layer numbers 0–255.

Use the type-aware properties form for display settings and units. A
panel's type determines which properties and inputs are offered. Changing
type explicitly confirms removal of incompatible settings. **Copy inputs
from** can reuse compatible panel assignments without copying the layout.
Required roles must refer to a unique defined register; optional TPMS
leak roles may be unassigned. INFO does not require an input.

Configuration numbers use canonical register units. Gauge range and
warning thresholds are **Celsius** for temperature, **bar** for pressure,
**km/h** for speed and **meters** for altitude as applicable. The units
setting converts display values, not the stored calibration or thresholds.
Choose ranges and warnings using the actual sensor and vehicle
specifications; the configurator does not infer them. Equal warning
limits disable warnings.

**General** provides independent Startup gauge style and Color theme selectors.
Styles are classic, japanese_vfd and analog_1970s; palettes are amber,
green, red, white, ice_blue, teal and ivory. Preview uses the same
palette colors as the native gauges. Legacy style names in `theme`
default respectively to amber, teal and ivory. Individual panel color
fields in old files are ignored, and new panels do not contain them.
**Migrate appearance settings** normalizes legacy appearance keys and removes
legacy panel colors in one undoable edit. Loading an old file does not
automatically modify it.

The General tab also exposes `background_blend` (0 = black, 1 = full tint,
default 1). Reset removes the optional key. It controls background surfaces
independently of the VFD segment `glow` in both preview and native rendering.

**Configure styles separately** creates a `styles` mapping with independent
settings for all three renderers. The conversion initially preserves the
appearance of each renderer, so it is safe to undo or edit one profile at a
time. In files already using profiles, General shows a palette, blend and glow
for each renderer. Missing profile settings inherit explicit top-level values
or their defaults; without a top-level palette the renderer-specific palette
defaults are amber, teal and ivory. Empty style mappings keep the flat-file
behavior. The startup style selector does not change the profile settings.
**Preview style** in Preview selects a renderer and its profile temporarily
without changing the configuration.

## 4. Define sensors and logging

Open **Sensors**. Search by register, name or hexadecimal CAN ID, and
filter All / Used / Unused. Select **Add sensor…** or **Edit sensor
properties…** to use typed fields:

- Unique register/name and hexadecimal CAN ID.
- Zero-based CAN byte offset, 1–4 byte width, signedness and byte order.
- Optional mask, multiplexer selector offset and value.
- Scale, offset, optional raw minimum/maximum/invalid value and timeout
  (microseconds; zero disables the timeout).

Sensor decoding follows native order: raw validity check, interpolation
(if configured), scale, then offset. Interpolation data remains in the
Calibration editor; its graph shows the interpolated and final values
and highlights the bracket for a live, recorded or manually tested raw
value. Import a local two-column numeric CSV, optionally with a
`raw,calibrated` header. X values must be strictly ascending or descending.
At most 2,048 pairs and 512 KiB are accepted for CSV import. Applying
a form stores one undoable edit; Cancel/Escape discards the draft.

The **CAN map** shows configured frame fields, with creation available
for the selected ID. **Dependencies** shows register-to-panel roles,
CAN-frame usage, logging and missing or ambiguous inputs. Shared bits
are advisory: overlapping fields can represent legitimate alternative
interpretations. Renaming a uniquely defined register updates its panel
references. Deleting the sole definition still referenced by a panel
is blocked until the panel input is removed or reassigned. A register
unused by a panel may still be useful for other analysis. The native
register limit is 128.

**Logging** displays a grid with one row per numeric CAN ID, combining
configured sensors, explicit logging overrides, IDs in the loaded CAN
dump, and IDs in the most recent monitor snapshot. Use **Refresh observed
IDs** after receiving new traffic; the grid will not change while you are
editing unless you refresh it. Search by ID or sensor/register name, or
filter by On, Off or Overrides.

- Set the default logging state (On or Off) and minimum interval in
  milliseconds (100 ms if omitted). The default applies to all IDs
  without an explicit override, including unknown IDs.
- Set any row to On or Off and edit its interval. Zero means every
  received frame. Off excludes the entire numeric ID, without affecting
  decoding or display of its sensors. Multiplexed streams continue
  to be throttled separately under the same ID interval.
- **Use default** removes the row's explicit override. **Add frame
  override** lets you add a hexadecimal ID even if it has not been seen.
- Viewing or refreshing the grid does not modify your YAML. Edits are
  undoable. Save and restart the native program to apply them.

For example, to record only selected CAN IDs in normal logging:

```yaml
logging:
  default_enabled: false
  default_interval_ms: 100
  frames:
  - can_id: 0x123
    interval_ms: 20
  - can_id: 0x456
    interval_ms: 0
    enabled: false
```

Here 0x123 is logged at most once per 20 ms per stream, 0x456 is
explicitly excluded and all other IDs are excluded by the default.
Missing `default_enabled` and missing per-frame `enabled` fields both
mean true, preserving legacy configurations and making existing explicit
overrides independent of the default. To switch a row Off without losing
its interval, set `enabled: false`.

Launching native Candinista with `-d` honors these policies. The
existing `-D` full-capture mode intentionally bypasses both interval
and enable settings. The configurator's independent live monitor and
recorded playback are not filtered by logging policy. Editing logging
does not start or stop the native logger.

## 5. Live monitoring, recorded playback and preview

### Live CAN / Sensors / Discovery

Choose the Pi's interface (often can0), then **Start** in Live CAN, the
Sensor Inspector, Discovery or Preview. These share the same monitor.
Pause freezes the displayed snapshot; the Pi continues receiving frames.
Resume shows updated statistics. Stop preserves the last snapshot for
inspection. A browser that stops polling loses its monitor lease after
about ten seconds (provided the server can service requests). A new
multiplexer rule may require stopping and restarting the monitor.

The sensor inspector highlights bytes, displays raw and decoded readings,
sample age, rate, validity and a sampled min/max/rolling history. History
uses values from the periodic snapshots, approximately twice per second,
not every received frame. Stale data is distinguished using the diagnostic
**Stale after (ms)** threshold; it is not the native register timeout.

**Discovery** works even without YAML. Inspect configured versus
unconfigured IDs, raw payloads, counts/rates, byte extrema and varying
bit masks. Counts and byte activity are accumulated for all received
tracked frames. Candidate field decoding lets you experiment with
offset/width/byte order and explicitly create a starting sensor
definition; it does not discover the actual physical meaning, calibration
or valid gauge thresholds automatically. Standard and extended CAN
frame formats are tracked separately; a YAML definition cannot
distinguish both formats sharing a numeric ID. The live source is classic
CAN only, bounded to 4,096 ID/format pairs.

### Recorded CAN playback

Load a dump, open **Playback**, select one recorded interface and Start
playback. Classic candump compact `ID#payload` and `ID [DLC] payload`
formats are accepted; unsupported lines are skipped. Recorded timing
requires nondecreasing absolute/elapsed timestamps in seconds. Use fixed
frame rate for untimed, unsorted or delta-timestamp captures. Playback
supports pause/resume, step, restart, seek and speed. Seeking reconstructs
the preceding frame state and may take time for a large file. Playback
accepts up to 1,000,000 parsed frames per selected interface and tracks
at most 4,096 ID/format pairs. The recording is never transmitted on CAN.

Stop live CAN before starting playback; Exit playback before restarting
live CAN. Preview, Discovery, sensor history and inspector share the
selected source, and are labeled as live/recorded/retained as applicable.
Unload under the Candump header removes the recording from browser
memory and exits playback, without deleting the disk file or stopping
an independent live monitor. The Summary button lists dump IDs and
counts, and sensors with no matching samples.

### Preview

Preview defaults to Dashboard mode: each occupied cell displays its
lowest configured layer; click an instrument or its layer button to
advance only that cell. **Reset layers** restores the initial choices.
**Single layer** displays one configured layer globally. Edit panel
opens its properties. Preview is read-only and reflects unsaved YAML
changes, live or recorded values and the configured theme.

The browser supports gauge and text panels, TPMS and GPS diagnostics /
driving displays. INFO is a placeholder. The browser rendering is an
approximation of the native GTK/Cairo drawing and timeout behavior;
readings, warning colors, stale limits and GPS availability should be
confirmed in the native dashboard before relying on them.

For Classic/Japanese VFD readouts, install DSEG7 Classic Regular on
the Pi (for example, where available, the Raspberry Pi OS package
`fonts-dseg`), or explicitly select a font:

```sh
python3 tools/candinista-server.py --quiet \
  --dseg-font /path/to/DSEG7Classic-Regular.ttf
```

Use an existing valid path to a TTF, OTF, WOFF or WOFF2 font, up to
2 MiB. The server reports the detected font or fallback at startup;
it serves the font locally through the same SSH tunnel. With standalone
HTML, a locally installed DSEG7 face may be used. Non-numeric glyphs
fall back; Analog 1970s uses its own readout styling.
DSEG by keshikan is licensed under the SIL Open Font License 1.1
(https://github.com/keshikan/DSEG); its binary is not bundled.

## 6. Validate, compare, save and recover

1. Choose **Validate → Locally** for browser checks, including dependency
   and geometry errors. A Local check is not authoritative.
2. Choose **Validate → On Remote** to invoke the installed native
   Candinista executable with the proposed YAML and `-p`. A Native check
   reflects that result. Unavailable validation is not a success.
3. **Tools → Compare configurations…** shows structured differences from
   the loaded/saved baseline, a local reference or a remote reference.
   New files have no saved baseline. The comparison is read-only.
4. **Save → Configuration · Local…** downloads YAML (loaded YAML filename
   or config.yaml for untitled). It does not update the remote baseline.
5. **Save → Configuration · Remote…** is for the loaded remote file.
   Inspect the unified YAML diff and expandable structured changes.
   Confirm **Validate and deploy**. Native validation and the reviewed
   revision must match before the file is replaced.
6. For a new file or a different destination, select **Configuration ·
   Save As on Remote…**, navigate to an existing directory, type a new
   YAML filename or choose an existing destination and review. New files
   are created without overwriting existing entries, mode 0600. Existing
   destinations require a matching reviewed revision and a backup when
   their content changes. On success the destination is selected as
   the working file. Save As does not change which YAML a running native
   application uses.

Existing-file changes retain a timestamped UTC backup beside the
destination (`filename.yaml.YYYYMMDDTHHMMSSffffffZ.bak`); identical files
do not get unnecessary backups. For rollback choose **Save → Backups and
restore…**, select a backup, preview and confirm Validate and restore.
The native validator checks the backup and the version being replaced
is itself backed up. The most recent 200 eligible backups are shown;
older backups are not automatically deleted. Stop editing the file
through other editors while reviewing/deploying; the revision check
guards ordinary competing edits but is not an exclusive cross-process
lock. If a diff is truncated, review the complete file separately before
confirming. If a response or write outcome is uncertain, reconnect and
reload the actual file to verify rather than resubmitting the same preview.

**The configurator never restarts the running native program.** After a
successful save or restore, ensure the native application is configured
to use that selected YAML, then restart it manually when safe (with the
vehicle stationary). Keep the previous working configuration available.

## 7. Troubleshooting

| Symptom | Check |
| --- | --- |
| Remote unavailable | Start/restart the Python service on the Pi; inspect its terminal; confirm the SSH forward and identical ports; choose Retry connection or Tools → Reconnect to Remote. No editor reload is needed for a reconnect. |
| Browser still shows v1.0 | Verify files in the checkout, restart the server, reload the page, check the heading and /api/version. |
| Requested remote file is absent | Use the correct Pi path, not the Mac path; navigate Up or supply an existing allowed browse root when restarting. Hidden and linked paths are intentionally excluded. |
| Native validation unavailable | Check the server's --binary path, executable permissions, native build, and error details; browser validation alone cannot authorize a remote write. |
| Native validation fails | Read the validation detail, check register definitions, values, units and panel spans; correct the working YAML and validate again. |
| Save reports revision conflict | The destination was changed since review. Keep a local export if necessary, inspect/reload Remote and compare before trying again. |
| Live monitor cannot start | Check the SocketCAN interface exists and is up, the Pi user can open the socket, and another monitor/playback is not active. A lost browser monitor expires after its lease. |
| No data / stale / invalid | Check the actual bus and signal, CAN ID, DLC, selector, offsets, timeout/raw validity and scale/offset. Restart monitor after adding a mux rule. Do not treat missing data as a zero measurement. |
| DSEG7 not visible | Inspect startup font output; install the correct Classic Regular face or specify --dseg-font and restart the server. |
| YAML cannot be parsed locally | The browser implements a restricted YAML subset matching the native emitted configuration. Anchors, aliases, multiline syntax and other general YAML constructs are not supported. Preserve the original; the native loader is authoritative. |

## 8. Regression checks and packaging

From the project root (no CAN hardware required):

```sh
ctest --test-dir build --output-on-failure
node --test tools/test_candinista_configurator.js
python3 -m unittest discover -s tools -p 'test_candinista_*.py'
```

The JavaScript tests use a small simulated DOM and HTTP responses; Python
tests use isolated temporary files, test sockets and stub native validators.
They do not replace an on-target browser, real native C build, or CAN
hardware acceptance test.

Recommended on-Pi release acceptance: load the known working config,
compare the baseline, validate both locally and natively, start/stop live
CAN and inspect Preview, load/play a recorded capture, and Save As a
disposable new YAML to an allowed directory. Review the resulting file
and its subsequent backup/restore behavior without modifying the
known-good vehicle configuration.

To build a configurator source archive:

```sh
python3 tools/candinista-release.py
```

The default output is `dist/candinista-configurator-1.1.tar.gz`. An
alternate destination is available via `--output PATH`. The tool only
includes explicitly listed release files and refuses to overwrite an
existing archive. It uses normalized archive metadata for reproducibility
with the same source bytes and Python/zlib implementation. Extract and
verify the included SHA256SUMS from inside the top-level extracted
directory (on Linux, `sha256sum -c SHA256SUMS`; on macOS,
`shasum -a 256 -c SHA256SUMS`). These are integrity checks, not signatures.
No vehicle YAML, logs, captures, native binaries, private data or fonts
are included in the archive. Apply the v1.1 source patch and rebuild the
native executable separately before using the new logging fields.
