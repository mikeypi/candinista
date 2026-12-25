# candinista

C program for collecting and displaying sensor data. Intended for automotive applications where sensors are accesible over a CAN bus.


### Gauge configuration units

For radial, linear and text panels, `units` selects display units only.
Sensor calibration, `min_value`, `max_value`, `low_warn` and `high_warn`
use canonical register units: Celsius for temperature, bar for pressure,
km/h for speed and meters for altitude. Convert existing display-unit
thresholds and ranges before using older configurations. Pressure remains
in bar to match existing sensor calibration and TPMS conversion.

### Global appearance

A gauge's renderer is selected independently of its color palette. In YAML,
for example:

```yaml
style: japanese_vfd
theme: amber
```

Available styles are `classic`, `japanese_vfd` and `analog_1970s`.
Available palettes are `amber`, `green`, `red`, `white`, `ice_blue`,
`teal` (the original VFD colors) and `ivory` (the original analog colors).
A palette without a style defaults to `classic`.

Existing files using a style name in `theme` remain loadable. If no named
palette is specified, the defaults are classic → amber, japanese_vfd →
teal, and analog_1970s → ivory. Do not combine a style name in `theme`
with the new `style` key. Per-panel RGB fields are accepted on input but
ignored; there are no per-panel color overrides. Native YAML export
(`candinista -p`) writes the appearance settings and omits all legacy color fields.
The configurator also offers an undoable **Migrate appearance settings**
action in General. This changes the old appearance keys, not the sensors,
panel layout or warning thresholds. Review the updated appearance before
replacing your original file.

The palette applies to every panel and layer, including normal values,
backgrounds, scale details, inactive segments and warning colors. Scalar
gauges show a dashed perimeter for a low warning and a solid perimeter
for a high warning; a TPMS leak uses the critical color.

The optional global `background_blend` (0–1, default 1) blends the
resolved gauge backgrounds with pure black. It works with every style.
It does not change foregrounds, inactive segments, bezels, warning colors
or independent VFD segment `glow` (0–1, default 0.15). For crisp amber on black:

```yaml
style: japanese_vfd
theme: amber
background_blend: 0
glow: 0
```

### Per-style appearance profiles

To associate separate palettes, background blending and glow with each
renderer, use a `styles` mapping. Top-level `style` selects the startup
renderer:

```yaml
style: japanese_vfd
styles:
  japanese_vfd:
    theme: teal
    background_blend: 1.0
    glow: 0.15
  analog_1970s:
    theme: ivory
    background_blend: 0.0
    glow: 0.0
  classic:
    theme: amber
    background_blend: 0.0
    glow: 0.0
```

F1 selects classic, F2 selects japanese_vfd, F3 selects analog_1970s and
F4 cycles; the complete profile changes for all panels, including hidden
layers. The selected style is not written back to the YAML at runtime.

Flat files (or empty style mappings) retain their previous behavior:
one shared palette, blend and glow. In a nonempty profile mapping, a
missing field inherits its top-level setting. Without an explicit
top-level palette, omitted profile palettes default to amber (classic),
teal (japanese_vfd) or ivory (analog_1970s); default blend is 1 and default
glow is 0.15. Profile theme names must be palettes, not renderer names.
Native YAML export expands profiles to explicit resolved settings.

In the configurator, General → **Configure styles separately** converts
the shared settings to three independently editable profiles without
altering their initial appearance. Choose a startup style separately.
Preview's style selector lets you compare the profiles without modifying
the YAML; gauge geometry remains a browser approximation.

## Configurator v1.1

The browser configurator edits Candinista YAML, inspects live and recorded
CAN data, previews the instruments, and validates and deploys configurations
to a Raspberry Pi. It is separate from the native GTK application.

### Quick start

On the Raspberry Pi, from the Candinista repository:

```sh
python3 tools/candinista-server.py --quiet
```

On your computer, open an SSH tunnel (replace `sdcc2` with the Pi hostname
or SSH alias):

```sh
ssh -N -o ExitOnForwardFailure=yes -L 127.0.0.1:8080:127.0.0.1:8080 sdcc2
```

Open <http://localhost:8080> in a current browser. Choose **Load →
Configuration · Remote…** to select a YAML file. Nothing is loaded,
saved or started automatically.

The standalone `tools/candinista-configurator.html` also works with
local YAML and CAN dumps without a server. Remote validation, deployment,
file browsing and live SocketCAN require the loopback Python service.

- [Configurator v1.1 user guide](docs/configurator.md): setup, workflows,
  validation, recovery and troubleshooting.
- [Development history](docs/configurator-changelog.md): all v0.11–v1.1
  patch notes.

The remote service requires Python 3.8+ on Linux and an already-built,
compatible native Candinista executable for native validation and saving.
No pip packages are required. To upgrade from v1.0, apply the v1.1 patch,
rebuild the native executable to support per-frame logging enable flags,
restart the Python service, and reload the browser. Existing YAML files
retain their logging behavior; no migration is required.

### Verification and release archive

From the project root:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
node --test tools/test_candinista_configurator.js
python3 -m unittest discover -s tools -p 'test_candinista_*.py'
python3 tools/candinista-server.py --version
python3 tools/candinista-release.py
```

The last command writes `dist/candinista-configurator-1.1.tar.gz`. It
contains the configurator, server, analyzer, tests, docs and license,
but no vehicle-specific YAML, recordings, native binaries, build
directories, or font files. It is not a replacement for the native
Candinista project. See the guide for running it beside an existing
native installation.
