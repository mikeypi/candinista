# candinista

C program for collecting and displaying sensor data. Intended for automotive applications where sensors are accesible over a CAN bus.


### Gauge configuration units

For radial, linear and text panels, `units` selects display units only.
Sensor calibration, `min_value`, `max_value`, `low_warn` and `high_warn`
use canonical register units: Celsius for temperature, bar for pressure,
km/h for speed and meters for altitude. Convert existing display-unit
thresholds and ranges before using older configurations. Pressure remains
in bar to match existing sensor calibration and TPMS conversion.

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
