# Weather station API

Read the station's data from scripts, home automation or other programs on your network. This describes version 1 of the API, in firmware 1.4.0 and later.

## Basics

- **Base address:** `http://WeatherStation.local/api/v1`. If that name does not work on your device, use the station's IP address.
- **Read only:** every address answers `GET`, and nothing can be changed. Other methods get a 404.
- **No login:** anyone on your network can read it. It never contains settings, network details or logins.
- **Format:** JSON. Field names include the unit.
- **Units:** always metric, whatever units the web pages show.
- **Missing values:** `null`, never 0. Check for `null` before you calculate.

| Address | Content |
|---------|---------|
| [`/readings`](#get-readings) | Temperature, humidity, pressure and wind now |
| [`/rain`](#get-rain) | Rain totals |
| [`/status`](#get-status) | State of the sensors and uploads |
| [`/all`](#get-all) | The three above in one answer |
| [`/history`](#get-history) | The last 24 hours in 10-minute steps |

Times are the station's local time with its offset from UTC, such as `2027-02-18T14:32:05+02:00`, or `null` until the clock is set. There are two kinds:

- `time`, in the first three answers: when the station **answered**.
- `..._measured_at`, in `/readings` and `/rain` from firmware 1.6.2: when the sensor was last **measured**. Use these to see how old a value is. They stay the same until the next measurement.

## GET /readings

```json
{
  "time": "2027-02-18T14:32:05+02:00",
  "temperature_c": 21.37,
  "humidity_percent": 58.2,
  "pressure_hpa": null,
  "wind_speed_kmh": 12.4,
  "wind_direction_deg": 315,
  "vapour_pressure_deficit_kpa": 1.064,
  "heat_index_c": 21.05,
  "temperature_humidity_measured_at": "2027-02-18T14:30:00+02:00",
  "pressure_measured_at": null,
  "wind_measured_at": "2027-02-18T14:32:04+02:00"
}
```

| Field | Unit | Meaning |
|-------|------|---------|
| `temperature_c` | °C | Air temperature |
| `humidity_percent` | % | Relative humidity |
| `pressure_hpa` | hPa | Air pressure, converted to sea level |
| `wind_speed_kmh` | km/h | Wind speed, measured every second. Not an average |
| `wind_direction_deg` | degrees | Where the wind comes from: 0 = north, 90 = east. The sensor knows 8 directions |
| `vapour_pressure_deficit_kpa` | kPa | How dry the air is. Needs temperature and humidity |
| `heat_index_c` | °C | What it feels like. Needs temperature and humidity |
| `temperature_humidity_measured_at` | time | For the temperature, humidity and the two values calculated from them |
| `pressure_measured_at` | time | For the pressure |
| `wind_measured_at` | time | For the wind speed and direction |

Temperature, humidity and pressure are measured every 15 minutes, unless you change it on `/config` under Timing. Wind is measured every second.

A value and its time are `null` when its sensor does not respond. In the example, the pressure sensor is missing.

## GET /rain

```json
{
  "time": "2027-02-18T14:32:05+02:00",
  "rain_last_hour_mm": 0.56,
  "rain_last_24h_mm": 5.04,
  "rain_today_mm": 4.20,
  "rain_yesterday_mm": 11.60,
  "rain_this_week_mm": 23.00,
  "rain_last_week_mm": 18.40,
  "rain_this_month_mm": 61.50,
  "rain_last_month_mm": 96.30,
  "rain_this_year_mm": 157.80,
  "rain_last_year_mm": 512.40,
  "rain_measured_at": "2027-02-18T14:32:00+02:00"
}
```

- All values are in mm. Days, weeks, months and years follow the station's local time and its first day of the week.
- All totals are `null` until the clock is set.
- If the rain gauge stops responding, the totals keep their last values. Then `rain_measured_at` stops too, and `rain_sensor_ok` in `/status` is `false`.
- `rain_measured_at` is the last time the gauge was read, normally every 10 seconds. It is not the last time it rained.

## GET /status

```json
{
  "time": "2027-02-18T14:32:05+02:00",
  "version": "1.8.0",
  "state": "ERR_OPER",
  "state_reason": "pressure sensor",
  "state_since": "2027-02-18T09:12:40+02:00",
  "wind_sensors_ok": true,
  "temperature_humidity_sensor_ok": true,
  "pressure_sensor_ok": false,
  "rain_sensor_ok": true,
  "test_mode": false,
  "last_upload_age_s": 25
}
```

| Field | Meaning |
|-------|---------|
| `version` | Firmware version |
| `state` | State of the station, see below. From firmware 1.7.0 |
| `state_reason` | The sensors that do not respond in `ERR_OPER`, or why it is a `FAULT`. Otherwise `null` |
| `state_since` | When this state began. `null` = not known |
| `..._ok` | `true` = the sensor works, `false` = it does not respond, `null` = it is marked as not fitted, or the station is off |
| `test_mode` | `true` = the same as `state` `MAINT`: someone is working on the station. Live values may not be real weather |
| `last_upload_age_s` | Seconds since the last successful ThingSpeak upload, `null` = none since the last restart |

| `state` | Meaning |
|---------|---------|
| `INIT` | Just started, the sensors are not checked yet |
| `OPER` | Every fitted sensor works |
| `ERR_OPER` | At least one sensor does not respond. The others are still measured |
| `FAULT` | No sensor responds, or none is fitted |
| `MAINT` | Maintenance: uploads, rain counting and the wind history are paused |
| `OFF` | Switched off by the admin: nothing is measured |

`OPER`, `ERR_OPER` and `FAULT` change only after the new condition has lasted a minute. The `..._ok` fields change at once.

## GET /all

The same three objects in one request. Use this if you need more than one of them.

```json
{
  "readings": { "time": "…", "temperature_c": 21.37 },
  "rain": { "time": "…", "rain_today_mm": 4.20 },
  "status": { "time": "…", "version": "1.4.0" }
}
```

Shortened here: each object has all the fields described above.

## GET /history

```json
{
  "step_s": 600,
  "fields": ["time_unix", "temperature_c", "humidity_percent", "pressure_hpa",
             "wind_speed_kmh", "wind_gust_kmh", "wind_direction_deg", "rain_mm"],
  "points": [
    [1802952000, 21.1, 59.0, null, 10.8, 22.3, 315, 0.00],
    [1802952600, 21.3, 58.4, null, 12.1, 25.9, 315, 0.28]
  ]
}
```

- Each point is a list in the order of `fields`, oldest first, at most 144 points. Look columns up by name, so your program keeps working if one is added.
- `time_unix` is the **start** of the step, in seconds since 1970 (UTC). `step_s` is its length.
- A point appears when its step has ended.

| Field | Meaning within the step |
|-------|-------------------------|
| `temperature_c`, `humidity_percent`, `pressure_hpa` | The latest measurement at the end. With the default of one every 15 minutes, some steps repeat the value before |
| `wind_speed_kmh`, `wind_direction_deg` | The average |
| `wind_gust_kmh` | The highest speed |
| `rain_mm` | The rain that fell |

Steps without data contain `null`. The history survives a restart. A power cut loses the last half hour at most, and the time without power is a gap. Wind and rain are not recorded in maintenance mode, and nothing is recorded while the station is off.

## Errors and timing

| You get | Why | What to do |
|---------|-----|------------|
| 404 | Wrong address, or a method other than `GET` | Check the address |
| No answer for up to a minute | The station handles one thing at a time, and is uploading to ThingSpeak | Use a timeout of 60 seconds |
| No connection | Restarting, offline, or in WiFi setup | Try again later |

Ask every 10 seconds or slower, and `/history` every 10 minutes: it does not change faster than that.

## Examples

### curl

```sh
curl http://WeatherStation.local/api/v1/readings
```

### Python

```python
import json
import urllib.request

def read(name):
    url = f"http://WeatherStation.local/api/v1/{name}"
    with urllib.request.urlopen(url, timeout=60) as answer:
        return json.load(answer)

data = read("all")
print(data["readings"]["temperature_c"], data["rain"]["rain_today_mm"])

history = read("history")
for point in history["points"]:
    values = dict(zip(history["fields"], point))
    print(values["time_unix"], values["temperature_c"], values["rain_mm"])
```

### Home Assistant

In `configuration.yaml`:

```yaml
rest:
  - resource: http://WeatherStation.local/api/v1/all
    scan_interval: 30
    timeout: 60
    sensor:
      - name: Station temperature
        value_template: "{{ value_json.readings.temperature_c }}"
        availability: "{{ value_json.readings.temperature_c is not none }}"
        unit_of_measurement: "°C"
        device_class: temperature
        state_class: measurement
      - name: Station rain today
        value_template: "{{ value_json.rain.rain_today_mm }}"
        availability: "{{ value_json.rain.rain_today_mm is not none }}"
        unit_of_measurement: "mm"
        device_class: precipitation
        state_class: total_increasing
```

### Web pages

JavaScript on another website cannot read the API, because the station does not allow cross-site access. Let a program on your server read it instead.

## Security

The API uses plain HTTP without a login. Use it only on a network you trust, and never forward the station's port to the internet.
