# ESP32 Weather Station

![Weather Station](docs/wind.jpg)
![](docs/box.jpg)

This repository contains the code and instructions to set up an ESP32 weather station. The weather station is equipped with various sensors to measure wind speed, wind direction, pressure, humidity, and temperature. Additionally, it includes LEDs for status indication and necessary components for proper sensor interfacing.

## Features

-   Measurement of wind speed using a wind speed sensor
-   Wind direction detection with a wind direction sensor
-   Pressure readings via BME280 sensor
-   Humidity and temperature readings using the SHT31 sensor
-   LED indicators for status (Green LED for normal operation, Red LED for alerts)
-   MOSFET control for dimming the LEDs
-   Voltage regulation with step-down converters (12V to 5.5V and 12V to 3.3V)
-   Logic level conversion for sensor communication
-   ADS1115 for precise wind data acquisition

## Components

-   ESP32-WROOM (PlatformIO board `esp32dev`) manages sensor data and control.
-   Wind Speed Sensor: Measures wind speed to provide real-time wind velocity data.
-   Wind Direction Sensor: Detects wind direction to determine the prevailing wind's compass direction.
-   BME280 Sensor: Provides pressure readings for weather forecasting.
-   SHT31 Sensor: Measures humidity and temperature for accurate environmental monitoring.
-   ADS1115: An ADC module used for precise analog-to-digital conversion of wind sensor data.
-   Green LED: Indicates normal operation status.
-   Red LED: Alerts about critical conditions or issues.
-   IRLB8748 MOSFETs: Used for efficient switching and control of sensors.
-   Step-Down Converters: Voltage regulators for stable power supply to the components.
-   Logic Level Converter: Ensures proper voltage translation between components with different logic levels.

## Firmware

Built with [PlatformIO](https://platformio.org/).

The initial setup WiFi password is **11223344**. Anyone nearby who knows this shared password can join during first setup. Complete setup in a trusted location and choose a unique web password. Router credentials, the web login and the ThingSpeak key are configured on the device.

1.  Build and upload: `pio run -t upload`
2.  Join `WeatherStation-XXXX` with password `11223344`. The setup page opens by itself, or go to `http://192.168.4.1`.
3.  Choose "Configure WiFi", select your network, enter its password, and choose a web user and password for the station. The station saves the web login after a successful connection and restarts.
4.  Back on your own network, open `http://WeatherStation.local/config`, log in, and enter the ThingSpeak channel, write key and other settings.

Look for `WeatherStation` in the router's DHCP client list or network scanner. The DHCP and mDNS hostname stays the same when you rename the setup WiFi network.

Settings are stored in the ESP32. They survive new firmware, but are not copied to another board.

Other commands:

-   The flash layout is `min_spiffs.csv`. A station with another layout needs one USB upload before it can be updated over WiFi.
-   `python tools/check_station.py <station ip>` checks a running station: what needs the login, that firmware without it is refused, and the API. Add `--login` to also test during an unfinished admin update. It changes nothing.
-   `pio test -e native` runs the unit tests on the PC. It needs `g++`; if the build fails with no message, put its folder first in `PATH`.

In use:

-   Open `http://<station ip>/` or `http://WeatherStation.local/`. The dashboard and `/sensors` show the readings, live sensor pictures and charts of the last 24 hours to everyone on your network, without a login, and cannot change anything.
-   `/components` shows every part and wire of the station with its live state, based on the wiring diagram below. Choose a part to see what it does, its pins and what to check, or a kind of wire to follow it. No login needed. When the wiring changes, update `parts` and `wires` in `web/index.html`.
-   The admin login chosen during setup protects everything else: `/debug` tests and calibrates the sensors, `/devices` lists what is connected to the I2C bus, `/config` changes the settings, `/system` shows the state of the station, and `/update` installs new firmware.
-   The symbol at the top of every page shows how well the station receives the router, in four levels. `/system` shows the exact value, and the weakest and strongest since the last restart.
-   Admin mode ends after 15 minutes without activity, with "Log out", and when the station restarts. Clicks, typing and scrolling count as activity; an open page that refreshes by itself does not. Five wrong passwords block the login for a minute.
-   The charts have one point every 10 minutes. They survive a restart, and a power cut except for the last half hour. A missing sensor leaves a gap.
-   `/devices` scans the I2C bus on request and compares the result with the scan before. If a supported sensor answers at its other address, one button puts it to use. Sensors that this firmware cannot read are listed as not supported yet.
-   Units: `/config` sets the default, and visitors can choose their own on the dashboard. Uploads, stored totals and calibration are always metric.
-   Language: the button in the header switches between English and Hebrew. Each browser remembers its choice. Until then, the page uses the default language from `/config`: English, Hebrew or the browser's own. The WiFi setup and firmware update pages are in English only.
-   `/config` covers WiFi, logins, units, ThingSpeak, calibration, timing, LED brightness, sensor addresses and which sensors are fitted. The pages use plain HTTP, so open them only on a network you trust and never forward the port to the internet.
-   Green LED: on = connected, blinking = no WiFi. Red LED: the state of the station, see below.
-   A configured station keeps measuring offline and retries the saved network every 30 seconds, including after an offline boot. WiFi loss does not open setup or force a restart. Routine restarts wait until the station is online. Only completed rain periods have an offline upload history.
-   Hold the latching config button down for 3 seconds to open WiFi setup. Press it again to release it. After provisioning, the setup network uses the web password unless you set a separate password on `/config`. Change the web login on `/config`.
-   Setup closes after 3 minutes of inactivity or 15 minutes total. Use the button to reopen it if needed. The normal web pages are unavailable during setup.
-   Push the config button 6 times within 10 seconds (down and up 3 times) to reset all settings, including the web login. The station then starts the first setup again. The rain total is kept.
-   Use PlatformIO for builds. `tools/provisioning_only.py` removes the WiFiManager update routes from a build copy. Only the ElegantOTA page accepts firmware, and the station checks the admin login for every part of the file. An update that was started but not sent is cancelled after 2 minutes. After an OTA update, leave the station powered and connected for at least 2 minutes. An offline boot waits for connectivity before normal firmware confirmation. A reset before confirmation can trigger rollback.
-   `/system` shows the firmware version and why the station last restarted. Raise the number in the `VERSION` file for each release; the build adds its date and the Git commit. The date is also at the bottom of every page.
-   The web pages are in `web/index.html`. `tools/build_info.py` packs them into the firmware, so they work without internet.
-   The Hebrew texts are in `web/he.json`, as `"English": "עברית"`. `{1}` stands for any text and `{n1}` for a number. The build stops if a text has no Hebrew version; `python tools/hebrew.py` lists what is missing.
-   `/system` lists the last 20 uploads with their time, duration and result, to find timeouts. An upload during which the station restarted is listed too. A power cut clears the list.
-   `/system` counts for each of the last 14 days how often each sensor stopped responding. Many failures in one day point to a loose cable.
-   `/system` lists the last 20 restarts with their time and reason, and counts every reason. Both lists survive a power cut, except for the last half hour.
-   A temperature or pressure that jumps by more than 5 °C or 5 hPa is read again after 10 seconds, and used only if the second reading confirms it.
-   The dashboard shows the rain of the last hour and 24 hours, and the totals for today, this week, month and year and the ones before. They are kept over restarts. `/config` can correct the month and year totals.
-   ThingSpeak field 8 is rain in mm. `/config` sets what it contains:
    -   Rain today: a running total since midnight. Do not add these values up in ThingSpeak; use the highest value of each day.
    -   Rain since the last upload: these values can be added up over any time.
    -   Rain per period (default, hourly): one value per period, sent when it ends. These can be added up too. Each value carries the time its period ended, so ThingSpeak never counts one twice. Periods that cannot be sent wait in flash, 2000 at most (83 days of hourly values), until ThingSpeak can be reached again.
-   Nothing is measured without power. After a power cut without internet, rain is counted but dated when the time is known again.
-   "Reset rain" on `/debug` removes today's rain from all totals, for water that was not rain, or deletes all rain data, for a new gauge or location. It cannot be undone. Values already on ThingSpeak stay there.

The state of the station is shown at the bottom of every page, and in the API. `/system` lists the last 10 changes:

| State | Meaning | Red LED |
|-------|---------|---------|
| `INIT` | Just started, the sensors are not checked yet | On |
| `OPER` | Every fitted sensor works | On |
| `ERR_OPER` | At least one sensor does not respond. The others still measure and upload | Blinks once a second |
| `FAULT` | No sensor responds: check the power and the sensor cable. Also shown when no sensor is fitted | Blinks 4 times a second |
| `MAINT` | Maintenance: live values only. Uploads, rain counting and the wind history are paused | Two short flashes every 2 seconds |
| `OFF` | Nothing is measured or uploaded. WiFi and the web pages stay on | One short flash every 4 seconds |

-   `OPER`, `ERR_OPER` and `FAULT` follow the sensors by themselves, once a change has lasted a minute.
-   Maintenance starts on `/debug` for 15 minutes, 1 hour or 4 hours, and ends by itself. It goes on after a restart, but not after a power cut.
-   "Switch the station off" on `/debug` lasts until an admin switches it on again, also after a power cut.
-   Rain that falls during maintenance or while the station is off is not counted.
-   Without one of the sensors, set it to "Not fitted" on `/config`. It is then not checked and causes no error.

Testing and calibrating on `/debug`:

1.  Start maintenance. Uploads and rain counting pause, so turning the vane or pouring water leaves no trace in the data.
2.  Look at the live values. "Connected devices" lists everything that answers on the I2C bus.
3.  Wind speed range: choose 0-5 V or 1-5 V, or enter your sensor's own voltages and full scale speed. This works without maintenance mode and needs no restart. It replaces a measured zero, so do it first.
4.  Wind speed zero: hold the cups still and press "Measure calm air". Wind direction: hold the vane in a known direction and choose it. The sensor knows 8 directions, so this is exact to 45 degrees.
5.  Temperature, humidity, pressure: enter the value of a trusted instrument.
6.  Rain: press "Test rain gauge" and tip the bucket by hand, or slowly pour measured water. The station switches maintenance mode on and off itself, and tells whether the gauge passed. Poured water passes within 10%, or one tip for small amounts. From 20 tips on, it also offers a corrected multiplier. 100 ml on a 55 cm² funnel is 18 mm: mm = ml × 10 / cm².
7.  End maintenance.

## Reading the data from other programs

The station has a read-only JSON API without a login, for scripts and home automation:

```sh
curl http://WeatherStation.local/api/v1/all
```

[docs/API.md](docs/API.md) describes every address and field, with examples for Python and Home Assistant.

## Code style

Names use Hungarian prefixes: `b` bool, `n` int, `u8`/`u16`/`u32` unsigned, `f` float, `sz` C string, `str` String, `p` pointer, `a` array, `st` struct, `o` object, `e` enum, `v` function returning nothing, plus `g_` global, `s_` file or function static, `m_` member and `k_` constant.

## Block Diagram

![](docs/weather_station_block_diagram.drawio.png)

## PCB Diagram

The following digaram describers the PCB wirings:

![Wiring Diagram](docs/wiring_diagram.png)

For detailed connections and pin assignments, refer to the `wiring_diagram.txt` file in this repository.

## BOM

| Name                                  | Quantity | Link                                                                                                                   | Picture |
|---------------------------------------|----------|------------------------------------------------------------------------------------------------------------------------|---------|
| 0.4 Axial, 0.25W Resistor 100         | 2        | [Link](https://www.aliexpress.com/item/1005006027365448.html?spm=a2g0o.order_list.order_list_main.658.3d44586ajupSXF)  |         |
| 0.4 Axial, 0.25W Resistor 10K         | 2        | [Link](https://www.aliexpress.com/item/1005006027365448.html?spm=a2g0o.order_list.order_list_main.658.3d44586ajupSXF)  |         |
| 0.4 Axial, 0.25W Resistor 4.7K        | 4        | [Link](https://www.aliexpress.com/item/1005006027365448.html?spm=a2g0o.order_list.order_list_main.658.3d44586ajupSXF)  |         |
| 1.13 IPX U.FL IPEX to SMA             | 1        | [Link](https://www.aliexpress.com/item/1005003637068635.html?spm=a2g0o.order_list.order_list_main.1553.3d44586ajupSXF) |         |
| 4CH LLC 5 to 3.3V                     | 1        | [Link](https://www.aliexpress.com/item/4000552920569.html?spm=a2g0o.order_list.order_list_main.1805.3d44586ajupSXF)    |         |
| ADS1115 PCB Version                   | 1        | [Link](https://www.aliexpress.com/item/32817162654.html?spm=a2g0o.order_list.order_list_main.626.3d44586ajupSXF)       |         |
| Analoug Wind Direction Sensor (0-5V)  | 1        | [Link](https://www.aliexpress.com/item/1005004770322638.html?spm=a2g0o.order_list.order_list_main.1386.3d44586ajupSXF) |         |
| Analoug Wind Speed Sensor (0-5V)      | 1        | [Link](https://www.aliexpress.com/item/1005004770322638.html?spm=a2g0o.order_list.order_list_main.1386.3d44586ajupSXF) |         |
| BME280                                | 1        | [Link](https://www.aliexpress.com/item/32862445164.html?spm=a2g0o.order_list.order_list_main.1366.3d44586ajupSXF)      |         |
| DD2712SA 3.3V                         | 1        | [Link](https://www.aliexpress.com/item/32949929824.html?spm=a2g0o.order_list.order_list_main.1698.3d44586ajupSXF)      |         |
| DD2712SA 5V                           | 1        | [Link](https://www.aliexpress.com/item/32949929824.html?spm=a2g0o.order_list.order_list_main.1698.3d44586ajupSXF)      |         |
| DF Robot Gravity Board                | 1        |                                                                                                                        |         |
| ESP32S                                | 1        | [Link](https://www.aliexpress.com/item/1005005398604818.html?spm=a2g0o.order_list.order_list_main.1512.3d44586ajupSXF) |         |
| Green LED 12V                         | 1        | [Link](https://www.aliexpress.com/item/1005003482664110.html?spm=a2g0o.order_list.order_list_main.1316.3d44586ajupSXF) |         |
| IRLB8748PBF                           | 2        | [Link](https://www.aliexpress.com/item/4000741527444.html?spm=a2g0o.order_list.order_list_main.1351.3d44586ajupSXF)    |         |
| KF301-5.0-2P Terminal Block Connector | 1        | [Link](https://www.aliexpress.com/item/1005003373535370.html?spm=a2g0o.order_list.order_list_main.1331.3d44586ajupSXF) |         |
| Latch Push Button                     | 1        |                                                                                                                        |         |
| Micro USB Male to Type C Female Cable | 1        | [Link](https://www.aliexpress.com/item/1005005243863950.html?spm=a2g0o.order_list.order_list_main.488.3d44586ajupSXF)  |         |
| Momentary Push Button                 | 1        |                                                                                                                        |         |
| PCB                                   | 1        | [Link](docs/pcb_easyeda.json)                                                                                          |         |
| Rain Bucket(MS-WH-SP-RG)              | 1        | [Link](https://www.aliexpress.com/item/2026877912.html?spm=a2g0o.order_list.order_list_main.451.3d44586ajupSXF)        |         |
| RJ11 Male to Male Cable               | 1        |                                                                                                                        |         |
| RJ11 Panel Connector                  | 1        | [Link](https://www.aliexpress.com/item/1005002946551051.html?spm=a2g0o.order_list.order_list_main.578.3d44586ajupSXF)  |         |
| Red LED 12V                           | 1        | [Link](https://www.aliexpress.com/item/1005003482664110.html?spm=a2g0o.order_list.order_list_main.1316.3d44586ajupSXF) |         |
| SP13 Connector 2 Pins With Back Nut   | 1        | [Link](https://www.aliexpress.com/item/1005003180200877.html?spm=a2g0o.order_list.order_list_main.736.3d44586ajupSXF)  |         |
| SP13 Connector 4 Pins With Back Nut   | 2        | [Link](https://www.aliexpress.com/item/1005003180200877.html?spm=a2g0o.order_list.order_list_main.736.3d44586ajupSXF)  |         |
| SP13 Connector 5 Pins With Back Nut   | 2        | [Link](https://www.aliexpress.com/item/1005003180200877.html?spm=a2g0o.order_list.order_list_main.736.3d44586ajupSXF)  |         |
| USB C Panel Connector                 | 1        | [Link](https://www.aliexpress.com/item/1005001290769478.html?spm=a2g0o.order_list.order_list_main.1356.3d44586ajupSXF) |         |
| Wifi Ant SMA Male                     | 1        | [Link](https://www.aliexpress.com/item/1005003496632185.html?spm=a2g0o.order_list.order_list_main.1516.3d44586ajupSXF) |         |
| XH 2.54 2 Pins Female                 | 12       | [Link](https://www.aliexpress.com/item/1005001530994945.html?spm=a2g0o.order_list.order_list_main.697.3d44586ajupSXF)  |         |
| XH 2.54 2 Pins Male                   | 12       | [Link](https://www.aliexpress.com/item/1005001530994945.html?spm=a2g0o.order_list.order_list_main.697.3d44586ajupSXF)  |         |
| XH 2.54 4 Pins Female                 | 8        | [Link](https://www.aliexpress.com/item/1005001530994945.html?spm=a2g0o.order_list.order_list_main.726.3d44586ajupSXF)  |         |
| XH 2.54 4 Pins Male                   | 8        | [Link](https://www.aliexpress.com/item/1005001530994945.html?spm=a2g0o.order_list.order_list_main.726.3d44586ajupSXF)  |         |

### ESP32 Wiring

![](media/23b631c283433f7c977378bf4ca1255a.png)

| ESP32 Pin | Type      |
|-----------|-----------|
| 22        | SCL       |
| 21        | SDA       |
| 19        | Green LED |
| 18        | Red LED   |
| 17        | GPIO2     |
| 16        | GPIO1     |
| 15        | CFG SW (latching button) |
| EN        | RST SW (momentary button) |

## Connectors Wiring

### Connector Type: SP13 5 Pins - Wind Sensors

![](media/6fd482ab746f420a1687bae66a36fd5b.png)

| Pin Num | Type       |
|---------|------------|
| 1       | 12V+       |
| 2       | GND        |
| 3       | Sig -(GND) |
| 4       | Sig +      |
| 5       | Spare      |

### Connector Type: SP13 4 Pins - I2C Devices

![](media/12405623c0efb714fff3d2179a850202.png)

| Pin Num | Type  |
|---------|-------|
| 1       | 3.3V+ |
| 2       | GND   |
| 3       | SDA   |
| 4       | SCL   |

### Connector Type: SP13 2 Pins - Main Power Supply

![](media/613bc79c00d904ff4aca98867842d3b8.png)

| Pin Num | Type |
|---------|------|
| 1       | 12V+ |
| 2       | GND  |
