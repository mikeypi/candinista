# Configurator development history

Historical notes for v0.11–v1.1. The upgrade directions in individual entries apply to those versions; for the current release, see the [v1.1 user guide](configurator.md).

### Configurator v0.11 — live sensor inspector

Load a configuration, open **Sensors**, select a sensor, and click **Start**
(or click a register in the **Live CAN** sensor table). The inspector shows
the most recent matching CAN payload, highlights the field and multiplexer
bytes, and shows raw, interpolated, scaled and final native-unit values.
The conversion order is raw validity check, interpolation (if configured),
scale, then offset. Config edits are evaluated on the current in-memory
configuration; incoming frames do not modify it.

The monitor keeps running across tabs until **Stop** is clicked or the
server lease expires. **Pause** freezes the displayed snapshot, not capture.
A stopped or disconnected inspector labels its retained data as a last
snapshot. The stale threshold is a diagnostic setting, not a sensor timeout.
If a new multiplexing rule is introduced during capture, stop and start
the monitor to register that rule. No C rebuild or server changes are needed
when upgrading from v0.10.

Optional regression tests (no CAN hardware required):

```sh
node --test tools/test_candinista_configurator.js
python3 -m unittest discover -s tools -p 'test_candinista_live.py'
```

The JavaScript tests exercise decoding, inspector rendering and monitor
lifecycle with DOM and HTTP test doubles; they do not replace browser and
SocketCAN hardware testing.

### Configurator v0.12 — live sensor history

The live inspector now shows the matching frame count and rate, sampled
minimum/maximum, valid sample count and a rolling 60-second graph of the
final value in native sensor units. The Python monitor counts all received
matching frames independently for each CAN ID and configured multiplexer
rule. The rate is calculated over the previous server snapshot interval.

The browser samples the latest matching frame once per poll (approximately
twice per second). Sampled statistics and the graph are therefore not
all-frame extrema or a high-rate recording. Stale, invalid and repeated
samples do not enter the statistics; invalid/stale periods and Pause break
the graph line. Pause freezes browser sampling while the CAN monitor
continues receiving frames. Stop retains the last snapshot and history.

Reset statistics clears only the selected sensor's sampled history and
min/max/count; underlying frame counters are capture-session totals. A
new capture, loading/undoing a configuration, or changing a sensor's
decoding/calibration settings discards the affected sampled statistics.
No configuration data is modified by monitoring or resetting statistics.

Restart the Python server after installing v0.12 to enable the new
multiplexer counters and monotonic graph time. No C rebuild is needed.

### Configurator v0.13 — live calibration editor

The Calibration section plots the interpolation table (teal) and the final
value after scale and offset (dashed blue). When the curves are identical,
only one is drawn. The marker and highlighted table rows show the latest
valid decoded raw reading, the bracketing pair(s), an exact calibration
point, or the lower/upper X endpoint used for clamping. A retained, stale
or paused reading is labeled as such. The manual raw tester remains
available and supplies the plot marker when there is no valid live sample.

Import CSV accepts a local two-column, comma-separated numeric file with
an optional header ('raw,calibrated', 'x,y', or 'Raw X,Calibrated Y'). For example:

    raw,calibrated
    45303,-40
    26108,-30
    15458,-20

These values are illustrative only. X values must be strictly increasing or
strictly decreasing; the import preserves the file's order. Blank lines,
quoted numeric cells, and scientific notation are accepted. Invalid rows,
duplicate or unordered X values, and fewer than two pairs are rejected
without changing the configuration. Imports are limited to 2048 pairs and
512 KiB. Confirm replacement of an existing table; Undo restores the previous
table. Import modifies the in-memory configuration only, not the saved
remote file.

Reload the browser after upgrading from v0.12. No Python server restart or
C rebuild is necessary for this patch.

### Configurator v0.14 — remote deployment and rollback

Load a configuration from Remote, edit it, then choose **Save →
Configuration · Remote…**. The review dialog displays a unified diff of
the current remote file and the proposed YAML. The server has not written
anything at this point. Choose **Validate and deploy** to run the native
Candinista validator, back up the current file, and atomically replace it.
If the file changed since it was loaded or while validation was running,
deployment refuses to overwrite it. Reload and review the configuration
again. An unchanged file is not replaced or backed up again.

To roll back, choose **Save → Backups and restore…**, select a timestamped
backup, and preview it against the current remote configuration. Choose
**Validate and restore** to validate the backup with the currently installed
Candinista binary and replace the remote file. The file being replaced is
itself backed up, so a restoration can be reversed. Existing timestamped
backups created by previous configurator versions are recognized. The
newest 200 regular backup files are shown; older files are never deleted.
A backup's stored bytes and the remote file revision must match the review.
Unsaved editor changes are discarded only after confirmation and success.

A diff can be truncated for very large files; a warning and additional
confirmation are shown. If a write result is uncertain, reload Remote
rather than retrying the same preview. Revision checking protects against
ordinary concurrent edits, but independent editors that ignore the service
cannot be locked out completely. Do not edit the file concurrently with
deployment.

The previous configuration is saved next to the configured file as
`config.yaml.YYYYMMDDTHHMMSSffffffZ.bak` (UTC). The backup and replacement
are synced and the existing file permissions are preserved. Candinista
itself is not restarted or controlled by the HTTP server; restart it
manually after successful deployment or restoration. Restart the Python
server when upgrading from v0.13. No C rebuild is necessary.

Optional tests (the deployment tests use isolated temporary configurations
and a stub native validator; they never touch the project's real config.yaml):

```sh
node --test tools/test_candinista_configurator.js
python3 -m unittest discover -s tools -p 'test_candinista_*.py'
```

### Configurator v0.15 — live panel preview

Load the configuration from Local or Remote, then choose **Preview** (or
**Dashboard → Live preview**). Choose a layer to see the configured panel
positions and row/column spans without editing the configuration. The grid
dimensions cover all configured layers, but only the selected layer is
shown; empty positions stay empty. Unlike the native application's per-cell
panel rotation, the browser preview selects a single layer at a time.

The preview shares the receive-only Live CAN monitor. Start, Pause, Resume,
and Stop are the same controls as the Live CAN and Sensor Inspector views.
The preview uses the in-memory configuration, including unsaved changes.
Choose **Edit panel** to return directly to that panel's properties.
Monitoring and switching layers never modify or deploy the configuration.

Radial, horizontal and vertical linear gauges, and text panels decode the
assigned value register, apply calibration, scale and offset, and convert
the final reading and gauge endpoints to the configured display units.
Gauge progress and low/high warnings are evaluated in the original metric
units, before display conversion. Equal warning limits disable warnings.
Out-of-range readings retain their numerical value but saturate the gauge
indicator at the endpoint. The common `%.nf` numeric formats are supported;
other C printf formats fall back to a simple decimal representation.

GPS and GPS-driving panels show their assigned fields (the driving view
hides speed without a valid GPS fix), and TPMS shows the four tires'
pressure, temperature, battery voltage and optional leak status. Each
missing, invalid or stale reading is marked rather than replaced with a
fabricated value. Info panels are placeholders because system information
is not part of the live CAN snapshot API.

The browser preview is intentionally an approximation of the native
Classic, Japanese VFD and Analog 1970s themes, not the actual GTK/Cairo
rendering. It uses individual latest samples and the browser monitor's
**Stale after (ms)** limit, not the native application's group timeout
semantics or exact typography. Paused and stopped snapshots are clearly
labeled; they do not represent current readings. Refreshes occur at the
existing monitor poll interval (about twice per second).

Reload the browser after installing this patch. No Python server restart
or C rebuild is needed.

### Configurator v0.16 — preview visual refinement

The Preview tab now uses larger, proportionally scaled instruments with
the readout inside the radial dial, scale labels positioned at the actual
tick marks, and a bottom-to-top scale for vertical linear gauges. The
Japanese VFD theme uses rectangular illuminated segments, Classic uses
segmented arcs, and Analog 1970s uses dial bezels, needles and recessed
digital readouts. TPMS presents the four wheel readings around a top-down
RX-7 silhouette, with the tire corresponding to an indicated leak
highlighted independently of the other tires. Missing and stale readings
remain explicitly identified.

These are browser renderings inspired by the native panel designs, not
pixel-identical GTK/Cairo output. The decoder, display-unit conversion,
warning evaluation, selected-layer behavior and server API are unchanged.
Reload the browser after applying the patch; no server restart or C rebuild
is required.

### Configurator v0.17 — dashboard preview mode

The Preview tab defaults to **Dashboard** mode. Each occupied cell displays
its lowest configured layer, regardless of gaps in layer numbering.
Click the instrument or its layer button to advance that cell only.
Each cell wraps to its first available layer. **Reset layers** returns all
cells to their initial layers. Changing the preview does not change YAML,
transmit CAN frames, or restart the live monitor. The **Edit panel** button
opens the properties of the currently visible panel.

Choose **Single layer** to inspect one global layer as in earlier versions;
returning to Dashboard restores each cell's selected layer. Loading a new
configuration resets the dashboard choices. Dashboard mode follows the
native rotation-group constraints: alternate layers at one cell must have
identical spans and different layer numbers, and rectangles at different
origins cannot overlap on any layer. Conflicting entries in an invalid
configuration are skipped and reported in the preview; native validation
remains authoritative.

Standalone text readings now scale to fill their panel, radial tick labels
have additional clearance, and the GPS driving panel has a larger speed
readout and a heading tape. The tape displays bearings only with a valid
GPS fix and course at speeds of at least 5 km/h (in the canonical sensor
units); at lower speeds the tape is dimmed without a bearing. GPS
diagnostics use a compact paired-column layout on wider panels.

Reload the browser after applying the patch. No server restart or C rebuild
is needed.

### Configurator v0.18 — DSEG7 web font and quiet server

Classic and Japanese VFD preview readouts use DSEG7 Classic Regular as
a browser web font. The server discovers the installed font on Remote
using fontconfig and serves its bytes at a fixed same-origin URL over
the existing SSH tunnel. No internet requests or browser-side font
installation are required. Analog 1970s retains its monospace readouts,
and non-numeric glyphs use the fallback font. Standalone HTML uses a
locally installed DSEG7 face if available.

Restart the server to enable the new web font and quiet mode:

```sh
python3 tools/candinista-server.py --quiet
```

The startup output reports the detected font path or explains that the
font is unavailable. If DSEG7 isn't installed on the Pi, install it
with `sudo apt install fonts-dseg` and restart the server. If you use a
custom font installation and fontconfig cannot locate it, specify the
path explicitly (TTF, OTF, WOFF or WOFF2; up to 2 MiB):

```sh
python3 tools/candinista-server.py --quiet --dseg-font /path/to/DSEG7Classic-Regular.ttf
```

DSEG is by keshikan and is released under SIL Open Font License 1.1:
https://github.com/keshikan/DSEG. The configurator does not bundle the
font binary; it uses the existing copy installed by the system operator.

With `--quiet` (or `-q`), only successful live CAN snapshot GET requests
are suppressed. Startup output, failed HTTP requests, monitor start/stop,
and configuration validation, deployment and restoration requests are
still logged. Omitting the option retains normal request logging.

Reload the browser after restarting the server. No C rebuild is required.

### Configurator v0.19 — TPMS preview layout

The TPMS preview more closely follows the native panel: larger whole-number
pressure and temperature readings, smaller units on their baseline, no
visible wheel-position headings, and a combined battery voltage/leak
status footer. Wheel names remain available to assistive technology and
on hover; the pressure and temperature tooltips expose finer precision.
Invalid and stale fields still have visible status messages, and battery
voltage availability no longer changes the outline of a tire with valid
pressure and temperature. Leak warnings still identify the affected tire
individually.

Reload the browser after applying the patch. No server restart or C rebuild
is required.

### Configurator v0.20 — CAN discovery

Open **Discovery** and start the existing Live CAN monitor (or leave it
running if already started). Discovery is available even without a loaded
configuration. With a configuration loaded, select **Unconfigured** to
find received IDs that have no configured sensors; **Configured** shows
IDs already in use. The comparison uses the current working configuration,
including unsaved changes, and matches the numeric CAN ID. Standard and
extended frames are tracked separately. The list shows latest DLC, cumulative
frame count, most recent polling interval's frequency, age and changing
byte offsets. Select an ID to inspect its payload.

Each byte offset has its latest hexadecimal/decimal value, minimum and maximum
(decimal), number of observations, number of value transitions, varying-bit
mask and the current eight bits. Highlighted bits have changed at least once
since Start, even if the intermediate values were never displayed in the
browser. Statistics are collected on every tracked classic CAN frame received
by the remote server, not on periodic browser samples. Missing bytes in
shorter payloads do not count as zeros; their accumulated statistics are
retained, and their current value is shown as unavailable. Changing bits
are cumulative, not just changes since the last poll. Multiplexed frames
contribute to the ID-wide byte statistics, regardless of multiplexer value.

In **Candidate field**, choose the zero-based byte offset, 1–4 byte width,
signed/unsigned interpretation and big/little endian; the latest payload is
decoded immediately using the same field decoder as the Sensor Inspector.
A field extending beyond the latest DLC is rejected. The raw hexadecimal
readout represents the selected interpretation's bit pattern, including
two's-complement representation for negative signed values.

Enter a unique register symbol and descriptive name, then click
**Create sensor**. This adds one undoable sensor to the working YAML and
opens its Sensor editor. It assumes identity calibration (scale 1,
offset 0), no mask, no multiplexer and no timeout; these are editable
starting values, not inferred properties of the CAN signal. The configurator
does not infer units, thresholds or meaning from changing bytes. Configure
calibration, masks, multiplexing and timeout as appropriate, validate with
the native loader, and explicitly save/deploy when ready. Creation is
blocked when both standard and extended frames with the same numeric ID
are observed, because the current YAML sensor definition cannot distinguish
them.

Start resets all activity. Pause freezes the browser view while the Pi
continues capturing; Resume shows fresh cumulative statistics. Stop retains
the last snapshot for investigation. The monitor still tracks at most 4096
ID/format pairs and eight byte positions per pair; captures beyond that limit
are reported, and the browser limits its ID table to 250 matching rows.
Only classic CAN data received by the monitor is measured; no CAN frames
are transmitted. The snapshot API adds a compact `byte_stats` array to each
frame row, with entries in offset order:
`[samples, minimum, maximum, transitions, varying_mask]`.

Restart the remote Python server after applying this patch, then reload
the browser. No C rebuild or configuration migration is required.

### Configurator v0.21 — recorded CAN playback

Load a CAN dump from Local or Remote (the existing Load menu or the new
**Playback** tab). Playback works even with no remote connection when a
local file is loaded. Select the recorded interface and click **Start
playback**. Only one recorded interface is replayed at a time to avoid
combining distinct buses. The existing dump statistics still analyze the
loaded file, as before.

Playback uses monotonically increasing absolute or elapsed timestamps
(in seconds, as in candump -L / -t a / -t z) when every selected frame has
one. Equal timestamps are processed together in recording order. If
timestamps are absent or go backwards, choose a fixed frame rate (default
100 frames/s, editable from 1 to 10000). Fixed timing is also selectable
for timestamped captures. Delta timestamps (candump -t d) are not supported
as a distinct timing format; use Fixed frame rate for these recordings.
The parser accepts the existing compact ID#payload and ID [DLC] payload
classic CAN formats, retains the recorded interface and treats eight-digit
IDs (or IDs above 0x7ff) as extended. Unsupported lines are still skipped.

The controls are shared across Playback, Preview, the Sensor Inspector,
Live CAN and Discovery. Pause/Resume, Step (advance to the next recorded
timestamp), Restart, Exit playback, speed (0.25x to 8x) and the timeline
slider operate independently of the configuration editor. Seeking pauses
playback and reconstructs frame and mux state up to the chosen time from
the start of the selected recording. Time runs only during playback,
independently of wall-clock sample age; stale age and frequency are always
in recorded time rather than scaled by the playback speed. A seek clears
sampled history, and frequency is unavailable until a positive amount of
recorded time advances. Editing multiplexing rules reconstructs the
matching frames at the current position.

All processed frames contribute to exact counts and byte activity, just
as in Discovery. Gauge values and the sensor history use the latest
recorded samples at the displayed position (approximately two browser
updates per wall-clock second). A recorded source is explicitly labeled
in the inspector, preview and shared controls. At the end, the final
snapshot remains available for inspection until Exit playback, seek, or
Replay. Loading a different dump exits playback and preserves any running
live monitor. The user must stop live CAN before starting recorded playback,
and Exit playback before starting live CAN again. No CAN frames are sent
and no playback-related remote requests are made. Configuration edits
are never saved automatically.

To bound browser work, playback accepts up to 1,000,000 parsed classic
CAN frames per selected interface and tracks at most 4096 ID/format
pairs, like the live monitor. Seeking through a long file processes the
prefix synchronously and may take a moment. For larger recordings, load
a shorter segment. This does not change the existing dump analysis limits.

Reload the browser after applying the patch (the Python server reads the
HTML on each request). No server restart, C rebuild or configuration
migration is required.

### Configurator v0.22 — remote file pickers and structured comparison

**Load → Configuration · Remote…** and **Load → CAN dump · Remote…** now
open a remote file picker. The same dump picker is available from Playback.
Choose a location, navigate into folders, go Up, type an absolute remote
directory and click Go, filter the directory listing, or enter an absolute
file path directly. Select a file and click Open (or double-click the file).
The configuration picker initially opens the directory of the server's
`--config` file, or the currently loaded remote configuration; the dump
picker starts in the project directory and remembers its last directory.
The Default configuration button selects the configured startup path.

The picker includes the server user's home directory, Candinista project
directory and the startup configuration's directory. To browse a directory
outside those locations, explicitly add an allowed root when starting the
loopback server:

```bash
python3 tools/candinista-server.py --quiet --browse-root /mnt/recordings
```

Repeat `--browse-root` for additional directories. The picker is deliberately
not an unrestricted filesystem browser: non-hidden regular files and
directories within the allowed roots are accessible, but hidden entries,
symbolic links, special files and parent traversal are excluded. Configurations
are filtered to `.yaml` and `.yml` (plus the explicitly configured default);
dumps to `.out`, `.dump`, `.candump`, `.txt`, `.log`, or the filename
`candump`. Directory listings are limited to 2,000 entries; the direct path
field can reach files not shown in a large listing. Configurations retain the
2 MiB limit, and remote CAN dumps the 64 MiB limit. The existing analyzer
recordings API is unchanged. Continue using the server on loopback through
SSH as the ordinary Pi user; do not expose it as a public web service.

Once a remote YAML is loaded, its actual absolute path and revision identify
the working configuration. Validation, Save to Remote, diff preview,
backup history and restore all operate on that selected file, not silently
on the startup configuration. Backups remain alongside the selected file.
Saving still requires explicit review, native validation and a matching
revision; choosing a file never writes it. You can edit existing remote
configurations, but this patch does not add a remote Save As or create-file
operation. Selecting a different YAML in the configurator does not itself
change which file the running Candinista application uses.

**Tools → Compare configurations…** shows a read-only structured comparison
from a reference to the working configuration. Choose the last loaded or
saved baseline, another local YAML, or a remote YAML through the new picker.
Changes are grouped by general settings, sensors (register symbol), panels
(row/column/layer), logging settings and logging frames (numeric CAN ID).
Reordering these identified entries or reordering mapping keys does not
create false differences. Calibration arrays retain their order; scalar
spellings are compared as parsed strings, so for example `1` and `1.0`
can appear as differences. If identities are missing or duplicated, the
complete ordered sequence is compared instead, with a warning. Added,
Removed and Changed filters narrow the results. The browser shows up to
500 matching differences and truncates very long individual values.
The reference never replaces the editor or changes its undo history.
The existing deployment and backup-restoration review also includes
expandable structured changes, with the original unified YAML diff retained.

Restart the Python server after applying this patch, then reload the
browser. No C rebuild or configuration migration is required.

### Configurator v0.23 — sensor dependency analysis

Open **Dependencies** after loading a configuration. Registers, Panels,
CAN frames and Issues provide searchable, filterable views of the working
configuration (including unsaved edits). The overview counts sensors,
panels, CAN IDs, sensors unused by panels, issues and shared-bit pairs.
Click a row to inspect its relationships, then follow links to another
dependency or to the relevant Sensor, Panel Properties, CAN map or Logging
editor.

Registers show the panel roles that consume each symbol and the source CAN
field. Panels show the resolution of their configured inputs, including
undefined and ambiguous registers and missing required inputs. Optional
TPMS leak inputs may be omitted. CAN frames show sensor fields, dependent
panels and raw logging overrides, with the configured default interval
(100 ms if omitted; zero means every frame). A register unused by panels
may still describe a useful signal; an independently configured raw logging
frame does not require a sensor or panel. The analyzer does not infer that
an unused sensor can safely be discarded.

Shared-bit analysis compares byte offsets, widths, masks and byte order.
Fields selected by unequal values at the same multiplexer byte are mutually
exclusive; other fields may coexist. Shared bits are advisory, not proof of
an error: multiple decoders can legitimately interpret the same data. The
analysis describes configured CAN fields, not observed wire traffic. It
examines up to 256 eligible sensors per CAN frame and displays the first
500 overlapping pairs per frame; the inspector identifies truncated
analysis. Tables display up to 500 matching rows; use search or filters to
narrow the view.

Deleting a sensor now opens a dependency review. Deletion of the sole
definition of a register referenced by panels is blocked until those panel
inputs are reassigned or removed. Unused registers and duplicate definitions
with another definition remaining may be deleted after review. Raw logging
overrides are not changed by sensor deletion. Renaming a uniquely defined
register updates dependent panel inputs; if the original symbol has multiple
definitions, the editor asks for confirmation and leaves those references
on the original symbol. These edits remain undoable and do not save or
deploy anything automatically.

The browser's basic validation now checks dependency errors; the native
configuration validator remains authoritative for saving and deployment.
The restricted YAML parser also recognizes empty flow sequences and
mappings (such as `sensors: []`); this is not general flow-style YAML
support.

Reload the browser after applying the patch. No Python server restart,
C rebuild or configuration migration is required.

### Configurator v0.24 — interactive sensor and panel creation

In **Sensors**, click **Add sensor…** (also available when the sensor list
is empty). In **CAN map**, **Add sensor to this frame…** opens the same form
with the CAN ID prefilled. Set the name, unique register symbol, hexadecimal
CAN ID, zero-based byte offset, width, signedness, byte order, mask,
optional multiplexer selector, scale, offset, optional raw limits and
timeout. The timeout is in microseconds, matching the native register
implementation; zero disables the timeout. The defaults are an unsigned,
one-byte big-endian field with identity conversion and no multiplexing or
timeout. Mask and selector value accept decimal or hexadecimal numbers.
Add interpolation pairs or import calibration CSV in the existing sensor
editor after creation.

The form validates the candidate field and checks for duplicate register
symbols and the native limit of 128 sensor registers. Shared CAN bits with
existing sensors are advisory, accounting for byte order, masks and
mutually exclusive selectors. No CAN signal or vehicle-specific calibration
is inferred from those defaults. Discovery and sensor duplication also
respect the native register limit.

In **Dashboard**, select a layer and click **Add panel…** in an available
grid cell (or use the toolbar button, which selects a free location).
Choose any of the eleven supported panel types. Position, spans, border,
display units, RGB colors and the applicable scalar settings are editable.
Gauge ranges have no guessed defaults: enter the minimum and maximum in
the decoded sensor's canonical units. Warning thresholds also use
canonical units (Celsius for temperature and bar for pressure); leave both
blank to disable warnings, or supply both. Choose the number of decimal
places instead of writing a printf format. The form offers only applicable
fields and requires each mandatory register assignment to resolve uniquely.
Optional TPMS leak inputs can be left unassigned. For GPS, GPS driving,
TPMS and single-register panels, **Copy inputs from** can copy assignments
from compatible existing panels without copying their geometry or
appearance. Type changes retain draft settings for each type but do not
export irrelevant fields.

The creation form, position editor and browser basic validation enforce
native rotation-group layout rules: panels anchored at the same row and
column must have identical spans and distinct layer numbers; rectangles
with different anchors cannot overlap even across different layers.
The editor continues to support a 32 x 32 grid and layers 0–255.
An available anchor on another layer starts with the rotation group's
existing spans.

Creation changes remain isolated in a draft until **Create sensor** or
**Create panel** is clicked. Cancel or Escape discards the draft. A changed
working configuration invalidates a previously opened creation form.
Each successful creation adds exactly one undo step and opens the new
entry in its existing editor. The live/recorded capture, previously loaded
files and raw logging overrides remain unchanged. No file is saved or
deployed automatically. The browser's checks do not replace the native
validator.

Reload the browser after applying the patch. No Python server restart,
C rebuild or configuration migration is required.

### Configurator v0.25 — typed editing of existing sensors and panels

Select a sensor and click **Edit sensor properties…** to open the same
structured fields used for new sensors. Register/name, CAN payload,
multiplexing, scale/offset, raw limits and timeout are editable even if an
optional field was absent from the loaded YAML. Clear a raw limit to
remove it. Calibration arrays remain in the existing calibration editor.
Field and mask boundaries, unique register names, raw limits and numeric
values are checked before applying. The shared-bit advisory excludes the
sensor being edited. A newly selected multiplexer rule not tracked by the
current live monitor requires stopping and starting that monitor; the form
shows a reminder rather than restarting the capture automatically.

On the Dashboard, select a panel, expand **Panel Properties** and click
**Edit panel properties…**. The form shows type-specific fields, display
units and colors. Existing valid printf formats can be retained or
edited (one floating-point conversion or literal text), with shortcuts
for zero through six decimal places. Gauge range and warning values
remain in the decoded sensor's canonical units. Use **Panel Location**
for grid position, spans and layer; the properties form does not move
or resize an existing panel. Changing the panel type explicitly requires
confirmation. Compatible assignments and same-dimension gauge ranges are
carried forward; incompatible type-specific fields and roles are replaced.
The old panel's location and unchanged colors are retained.

In **Associated Sensors**, **Edit register assignments…** opens a separate
role-based editor. Required inputs must resolve to a unique sensor.
Optional TPMS leak inputs may be assigned or cleared without editing the
other panel properties. Undefined and ambiguous current assignments are
identified instead of guessed. The editor warns before removing roles
unsupported by the current type, and can copy compatible inputs from an
existing panel. For INFO panels, which have no inputs, the properties
editor is sufficient.

Existing-entry forms preserve unchanged scalar spellings, unit aliases,
custom formatting, omitted native defaults and other unrelated fields.
For example, merely opening and applying a valid panel or sensor does not
add defaults or mark the configuration modified. All form changes are
drafts until Apply; Cancel/Escape discards them, and an intervening change
to the working configuration invalidates a stale draft. An applied edit
is one undo step, including automatic panel-reference updates when
renaming a uniquely defined sensor. The existing confirmation for
renaming an ambiguous symbol still applies. Sensor name-only edits
retain rolling live history; changing decoding fields resets that
sensor's sample statistics through the existing signature check.
Neither applying an edit nor changing an assignment writes a remote file.

Reload the browser after applying. No server restart, C rebuild or
configuration migration is required. Native validation remains
authoritative.

### Configurator v0.26 — configuration management

**Load → New configuration…** starts an untitled, modified working
configuration with empty sensor and panel lists, the classic theme,
glow 0.15 and the standard 100 ms logging interval. The Dashboard,
sensor and panel creation forms can be used without first loading an
existing YAML file. The **Logging → Add frame override** form accepts
a hexadecimal CAN ID and an explicit interval in milliseconds, rejects
duplicates, and adds one undoable override. No particular vehicle's
sensors, gauge ranges or CAN IDs are guessed. Starting a new
configuration asks before discarding unsaved changes; it does not
discard the existing CAN capture or stop the monitor.

**Save → Configuration · Save As on Remote…** works for a new, local
or remote working configuration. Navigate the same permitted directory
tree as the remote Load picker, then enter a new .yaml/.yml filename in
the chosen directory or select an existing file (an absolute path also
works). The destination directory must already exist; the server's
existing --browse-root restrictions still apply. Review the exact YAML
diff and the structured changes before confirming **Validate and save
as**. Nothing is written just by opening or canceling the review.

The native loader must accept the candidate before creating or replacing
the destination. A new file is created atomically without overwriting
anything, with mode 0600. An existing file's reviewed revision is
checked again, its exact original bytes are backed up unless the
contents already match, and replacement retains its permissions.
An identical destination may be selected after native validation
without creating a backup. If the destination has changed, review
Save As again. To save edits to the already loaded remote filename,
use the regular **Configuration · Remote…** save command so its loaded
revision remains the concurrency guard. A successful Save As selects the
destination as the working remote file and updates its saved baseline;
further Save, Validate, Backups and restore operations refer to that
file. Neither saving nor creating a configuration starts or restarts
the native Candinista application. Local YAML export is still a browser
download and does not change the working file or remote revision.

**Edit → Undo / Redo** traverses working-configuration snapshots.
A new edit after Undo discards the redo branch; merely checking or
rendering the configuration does not. Successful normal Save and Save As
retain both history stacks and update the saved baseline. Undoing or
redoing back to the saved contents clears the modified indicator.
Loading another configuration, starting a new one or successfully
restoring a backup resets both stacks. A completely new configuration
remains modified until it is saved on Remote, even if all edits are undone.

Restart the Python remote server and reload the browser after applying
the patch. No native C rebuild or YAML migration is required. Native
validation remains authoritative; the empty template is intended as an
editing starting point, not a ready-to-use vehicle dashboard.

### Configurator v0.27 — usability and stabilization

The **Sensors** sidebar has a case-insensitive search for register
symbols, display names and hexadecimal CAN IDs (including an exact match
across different zero-padding and 0x spellings). Search works together
with the All / Used / Unused filter, displays the number of matching
sensors and offers **Clear filters** for an empty result. Navigation
from a panel, dependency, or discovery result to a sensor clears the
filters so that the selected sensor is visible.

The configuration status highlights modified configurations. The
**Validation Passed** / failure indicator now identifies whether the
result is a **Local check** or a **Native check**. Changing the working
configuration invalidates the previous result; an unavailable remote
validator is distinguished from a native rejection. A successful local
download does not downgrade a recorded native validation result if
the browser's basic checks still pass. Configuration-dependent commands
are disabled until a suitable working file is loaded.

**Edit** supports Ctrl-Z / Cmd-Z for Undo and Ctrl-Y / Cmd-Shift-Z /
Ctrl-Shift-Z for Redo outside input fields and modal dialogs. Text
editing keeps its normal browser undo behavior. The unsaved-changes
navigation warning is installed only while a configuration is modified,
including new untitled files. The warning is removed on return to the
saved baseline. Local YAML export uses the loaded filename (or config.yaml
for an untitled configuration) and remains a download, not a change to
the saved remote revision or baseline. A slow local file read cannot
replace a newer working configuration.

If the remote server or SSH tunnel is unavailable, the configurator
offers **Retry connection**. **Tools → Reconnect to Remote** also checks
availability when running through the loopback server. The check does
not reload the editor, automatically load a configuration, start or
stop a monitor, or write a file. Restart the server or restore the SSH
tunnel before retrying if necessary.

The **Unload** button beside the Candump summary removes the selected
recording from the browser, exits recorded playback if active, and
removes its recorded statistics. It does not delete the file, stop an
independent live CAN session or modify the working configuration.
Structured comparison of an untitled configuration now invites the
user to select a reference instead of trying to parse an absent baseline.

Reload the configurator after installing. No Python server restart,
native rebuild or YAML migration is required. All remote save, review,
validation, backup and restore protections from v0.26 remain in place.

## Configurator v1.0 — release

- Browser heading, running remote server and command-line version report
  identify v1.0; query the running service with GET /api/version.
- The README is a quick start, with the consolidated current workflow
  in the [v1.0 user guide](configurator.md).
- The release packager creates a reproducible configurator-only source
  archive with a SHA-256 manifest, explicit file allowlist and tests.
  It refuses to include local configuration, CAN captures, native binaries
  or fonts.
- No changes to the decoder, panel previews, native C sources, YAML
  format, save-review protection or CAN-monitor behavior. Restart the
  Python service, reload the browser, and validate with the native
  installation as before.


## Configurator v1.1 — CAN-frame logging grid

- Presents configured, overridden and observed CAN IDs in a single
  searchable, paginated grid with On/Off switches, intervals and policy
  origin. Refresh observations without modifying YAML.
- Supports default On/Off and explicit per-ID overrides; use the default
  again by removing the override. Existing intervals and configurations
  retain their meaning.
- Native `-d` honors the new optional `default_enabled` and per-frame
  `enabled` flags; `-D` still captures everything. Sensor decoding and
  the independent live monitor are unaffected.
- Requires rebuilding the native executable, restarting the remote
  service and reloading the browser. Adds JS, native policy and native
  YAML round-trip regression tests.
