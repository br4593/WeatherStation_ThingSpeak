"""Build a provisioning-only copy of WiFiManager 2.0.17 without editing libdeps."""

from pathlib import Path
import re

Import("env")


def provisioning_only(build_env, node):
    source = Path(node.srcnode().get_abspath())
    code = source.read_text(encoding="utf-8")
    # The menu only hides links. Remove the corresponding route registrations.
    for route in ("update", "updatedone", "restart", "erase", "param", "paramsave", "info"):
        code, count = re.subn(
            rf"(?m)^[ \t]*server->on\(WM_G\(R_{route}\),.*$", "", code
        )
        if count != 1:
            raise RuntimeError(f"Review WiFiManager patch for R_{route}")

    # In this pinned version the three OTA handlers are the last definitions
    # inside the file guard. Fail the build if that layout changes.
    code, marker, tail = code.partition("void WiFiManager::handleUpdate()")
    if not marker or tail.count("WiFiManager::") != 2 or "Update." in code:
        raise RuntimeError("Review WiFiManager OTA definitions before building")
    # The application references this symbol so skipping the patch fails at link time.
    code += "\nvoid vRequireProvisioningOnlyWiFiManager() {}\n#endif\n"

    # Keep setup requests off the station LAN during AP+STA operation.
    server = "new WM_WebServer(_httpPort)"
    if code.count(server) != 1:
        raise RuntimeError("Review WiFiManager portal binding before building")
    code = code.replace(server, "new WM_WebServer(WiFi.softAPIP(), _httpPort)")
    output = Path(build_env.subst("$BUILD_DIR")) / "provisioning" / source.name
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="utf-8") != code:
        output.write_text(code, encoding="utf-8")
    return build_env.File(str(output))


env.AddBuildMiddleware(provisioning_only, "*WiFiManager.cpp")
