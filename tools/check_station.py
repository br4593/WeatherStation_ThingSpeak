"""Checks a running station over WiFi: python tools/check_station.py 192.168.1.20

It changes no settings and installs nothing. With --login it asks for the admin login and also
checks that nobody else can send a file while the admin has started an update.
"""
import argparse
import getpass
import hashlib
import http.client
import json
import sys
import urllib.parse

ADMIN_PAGES = ["/config", "/debug", "/devices", "/system", "/update"]
ADMIN_DATA = ["/api/settings", "/api/system", "/api/devices", "/api/session", "/debug/data",
              "/ota/metadata", "/ota/start?mode=fr&hash=0"]
API = {
    "readings": {"time", "temperature_c", "humidity_percent", "pressure_hpa", "wind_speed_kmh",
                 "wind_direction_deg", "vapour_pressure_deficit_kpa", "heat_index_c",
                 "temperature_humidity_measured_at", "pressure_measured_at", "wind_measured_at"},
    "rain": {"time", "rain_measured_at"} | {f"rain_{p}_mm" for p in (
        "last_hour", "last_24h", "today", "yesterday", "this_week", "last_week", "this_month",
        "last_month", "this_year", "last_year")},
    "status": {"time", "version", "state", "state_reason", "state_since", "wind_sensors_ok", "temperature_humidity_sensor_ok",
               "pressure_sensor_ok", "rain_sensor_ok", "test_mode", "last_upload_age_s"},
    "history": {"step_s", "fields", "points"},
    "all": {"readings", "rain", "status"},
}
JUNK = b"this is not firmware " * 200  # refused by the station even if the login check failed
failures = 0


def request(host, method, path, body=None, headers=None):
    connection = http.client.HTTPConnection(host, 80, timeout=60)
    try:
        connection.request(method, path, body, headers or {})
        answer = connection.getresponse()
        return answer.status, answer.read(), answer.getheader("Set-Cookie") or ""
    finally:
        connection.close()


def check(name, passed, detail=""):
    global failures
    failures += not passed
    print(f"{'ok  ' if passed else 'FAIL'} {name}{'' if passed else f' ({detail})'}")


def upload_is_refused(host, name):
    body = (b'--x\r\nContent-Disposition: form-data; name="file"; filename="firmware.bin"\r\n'
            b"Content-Type: application/octet-stream\r\n\r\n" + JUNK + b"\r\n--x--\r\n")
    status, _, _ = request(host, "POST", "/ota/upload", body,
                           {"Content-Type": "multipart/form-data; boundary=x"})
    check(name, status == 401, f"status {status}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("--login", action="store_true")
    args = parser.parse_args()
    host = args.host

    for path in ["/", "/sensors", "/components", "/login"]:
        status, _, _ = request(host, "GET", path)
        check(f"{path} is public", status == 200, f"status {status}")
    for path in ADMIN_PAGES:
        status, _, _ = request(host, "GET", path)
        check(f"{path} asks for the login", status == 302, f"status {status}")
    for path in ADMIN_DATA:
        status, _, _ = request(host, "GET", path)
        check(f"{path} is refused", status == 401, f"status {status}")
    for path in ["/config", "/debug/action"]:
        status, _, _ = request(host, "POST", path, "", {"Content-Length": "0"})
        check(f"POST {path} is refused", status == 401, f"status {status}")
    upload_is_refused(host, "firmware upload without login is refused")

    for name, fields in API.items():
        status, text, _ = request(host, "GET", f"/api/v1/{name}")
        found = set(json.loads(text)) if status == 200 else set()
        check(f"/api/v1/{name} has exactly the documented fields", found == fields,
              f"status {status}, different: {sorted(found ^ fields)}")
        status, _, _ = request(host, "POST", f"/api/v1/{name}", "", {"Content-Length": "0"})
        check(f"/api/v1/{name} can only be read", status == 404, f"status {status}")

    if args.login:
        form = urllib.parse.urlencode({"user": input("Admin user: "),
                                       "password": getpass.getpass("Password: ")})
        _, text, cookie = request(host, "POST", "/login", form,
                                  {"Content-Type": "application/x-www-form-urlencoded"})
        admin = {"Cookie": cookie.split(";")[0]}
        logged_in = json.loads(text)["ok"]
        check("login", logged_in, json.loads(text)["message"])
        if logged_in:
            digest = hashlib.md5(JUNK).hexdigest()
            status, _, _ = request(host, "GET", f"/ota/start?mode=fr&hash={digest}", None, admin)
            check("the admin can start an update", status == 200, f"status {status}")
            upload_is_refused(host, "others cannot send a file during the admin's update")
            request(host, "POST", "/logout", "", {**admin, "Content-Length": "0"})
            status, _, _ = request(host, "GET", "/api/system", None, admin)
            check("log out ends admin mode", status == 401, f"status {status}")
            print("The unfinished update is cancelled by the station after 2 minutes.")

    print(f"{failures} FAILED" if failures else "ALL PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
