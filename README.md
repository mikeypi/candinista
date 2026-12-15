# candinista

C program for collecting and displaying sensor data. Intended for automotive applications where sensors are accesible over a CAN bus.


### Gauge configuration units

For radial, linear and text panels, `units` selects display units only.
Sensor calibration, `min_value`, `max_value`, `low_warn` and `high_warn`
use canonical register units: Celsius for temperature, bar for pressure,
km/h for speed and meters for altitude. Convert existing display-unit
thresholds and ranges before using older configurations. Pressure remains
in bar to match existing sensor calibration and TPMS conversion.
