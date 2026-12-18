#!/usr/bin/env python3
"""Local dev server for MeshCluster Studio: config generation, PlatformIO build/upload & port detection."""

from __future__ import annotations

import argparse
import glob
from http import HTTPStatus
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT_DIR = Path(__file__).resolve().parent.parent
WEBUI_DIR = Path(__file__).resolve().parent
NODE_CONFIG_PATH = ROOT_DIR / "include" / "configs" / "node_config.h"

OUTPUT_PINS = {2, 4, 5, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33}
INPUT_PINS = OUTPUT_PINS | {34, 35, 36, 39}

SENSOR_ENUM_MAP = {
    "digital": "DigitalInput",
    "analog_raw": "AnalogRaw",
    "analog_pct": "AnalogPercent",
    "simulated": "Simulated",
    "dht11_temp": "DHT11_Temp",
    "dht11_hum": "DHT11_Hum",
    "dht22_temp": "DHT22_Temp",
    "dht22_hum": "DHT22_Hum",
    "bmp280_temp": "BMP280_Temp",
    "bmp280_press": "BMP280_Press",
    "bme280_hum": "BME280_Hum",
    "ultrasonic_cm": "Ultrasonic_Cm",
}
SENSOR_ENUM_REVERSE = {v: k for k, v in SENSOR_ENUM_MAP.items()}

LORA_CHIP_MAP = {
    "none": "None",
    "sx1278": "SX1278",
    "sx1276": "SX1276",
    "sx1262": "SX1262",
}
LORA_CHIP_REVERSE = {v: k for k, v in LORA_CHIP_MAP.items()}


def c_escape(s: str) -> str:
    return (
        s.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\n", "")
        .replace("\r", "")
    )


def c_unescape(s: str) -> str:
    return s.replace('\\"', '"').replace("\\\\", "\\")


def parse_current_node_config() -> dict | None:
    if not NODE_CONFIG_PATH.is_file():
        return None
    text = NODE_CONFIG_PATH.read_text(encoding="utf-8", errors="replace")

    def str_field(name: str, default: str = "") -> str:
        m = re.search(rf'cfg\.{re.escape(name)}\s*=\s*"((?:\\.|[^"\\])*)"\s*;', text)
        return c_unescape(m.group(1)) if m else default

    def int_field(name: str, default: int = 0) -> int:
        m = re.search(rf"cfg\.{re.escape(name)}\s*=\s*(-?\d+)\s*;", text)
        return int(m.group(1)) if m else default

    def float_field(name: str, default: float = 0.0) -> float:
        m = re.search(rf"cfg\.{re.escape(name)}\s*=\s*(-?\d+(?:\.\d+)?)f?\s*;", text)
        return float(m.group(1)) if m else default

    def bool_field(name: str, default: bool = False) -> bool:
        m = re.search(rf"cfg\.{re.escape(name)}\s*=\s*(true|false)\s*;", text)
        return (m.group(1) == "true") if m else default

    role_m = re.search(r"cfg\.role\s*=\s*meshcore::NodeRole::(Gateway|Edge)\s*;", text)
    role = role_m.group(1).lower() if role_m else "gateway"

    chip_m = re.search(r"cfg\.lora\.chip\s*=\s*meshcore::LoRaRadioChip::(\w+)\s*;", text)
    lora_chip = LORA_CHIP_REVERSE.get(chip_m.group(1), "sx1278") if chip_m else "sx1278"

    sensors: list[dict] = []
    s_block = re.search(r"kSensors\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if s_block:
        s_pat = re.compile(
            r'\{\s*"((?:\\.|[^"\\])*)"\s*,\s*meshcore::SensorKind::(\w+)\s*,\s*'
            r"(-?\d+)\s*,\s*(true|false)\s*,\s*([-\d.]+)f?\s*,\s*(\d+)UL\s*,\s*"
            r"([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*,\s*(-?\d+)\s*,\s*(\d+)\s*,\s*"
            r'(?:nullptr|"((?:\\.|[^"\\])*)")\s*\}'
        )
        for m in s_pat.finditer(s_block.group(1)):
            kind = SENSOR_ENUM_REVERSE.get(m.group(2))
            if not kind:
                continue
            sensors.append({
                "key": c_unescape(m.group(1)),
                "kind": kind,
                "pin": int(m.group(3)),
                "pullup": m.group(4) == "true",
                "deadband": float(m.group(5)),
                "poll_ms": int(m.group(6)),
                "scale": float(m.group(7)),
                "offset": float(m.group(8)),
                "pin2": int(m.group(9)),
                "param": int(m.group(10)),
                "unit": c_unescape(m.group(11)) if m.group(11) is not None else "",
            })

    controls: list[dict] = []
    c_block = re.search(r"kControls\[\]\s*=\s*\{(.*?)\};", text, re.S)
    if c_block:
        c_pat = re.compile(
            r'\{\s*"((?:\\.|[^"\\])*)"\s*,\s*meshcore::ControlMode::(\w+)\s*,\s*'
            r"(-?\d+)\s*,\s*(true|false)\s*,\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*,\s*"
            r"(\d+)\s*,\s*(\d+)UL\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)UL\s*\}"
        )
        for m in c_pat.finditer(c_block.group(1)):
            controls.append({
                "key": c_unescape(m.group(1)),
                "mode": "range" if m.group(2) == "Range" else "binary",
                "pin": int(m.group(3)),
                "active_low": m.group(4) == "true",
                "safe_boot": float(m.group(5)),
                "post_timer": float(m.group(6)),
                "pwm_channel": int(m.group(7)),
                "pwm_freq_hz": int(m.group(8)),
                "min_duty": int(m.group(9)),
                "max_duty": int(m.group(10)),
                "max_duration_ms": int(m.group(11)),
            })

    return {
        "node_id": str_field("node_id", "gateway"),
        "cluster_id": str_field("cluster_id", "home"),
        "role": role,
        "wifi_channel": int_field("wifi_channel", 6),
        "ap_ssid": str_field("ap_ssid", "MeshCluster"),
        "ap_password": str_field("ap_password", ""),
        "status_led_pin": int_field("status_led_pin", 2),
        "status_led_active_low": bool_field("status_led_active_low", False),
        "sensors": sensors,
        "controls": controls,
        "lora": {
            "enabled": bool_field("lora.enabled", False),
            "chip": lora_chip,
            "freq_mhz": float_field("lora.freq_mhz", 433.0),
            "bandwidth_khz": float_field("lora.bandwidth_khz", 125.0),
            "sf": int_field("lora.spreading_factor", 9),
            "cr": int_field("lora.coding_rate", 7),
            "tx_power": int_field("lora.tx_power_dbm", 17),
            "sck": int_field("lora.sck", 18),
            "miso": int_field("lora.miso", 19),
            "mosi": int_field("lora.mosi", 23),
            "ss": int_field("lora.ss", 5),
            "dio0": int_field("lora.dio0", 26),
            "rst": int_field("lora.rst", 14),
            "busy": int_field("lora.busy", -1),
        },
    }


def detect_serial_ports() -> dict:
    pio_bin = shutil.which("pio")
    ports: list[dict] = []
    seen: set[str] = set()

    if pio_bin:
        try:
            proc = subprocess.run(
                [pio_bin, "device", "list", "--json-output"],
                cwd=str(ROOT_DIR),
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                timeout=8,
            )
            if proc.returncode == 0 and proc.stdout.strip():
                raw_list = json.loads(proc.stdout)
                for item in raw_list:
                    dev = item.get("port", "")
                    if not dev or dev.startswith("/dev/ttyS"):
                        continue
                    hwid = item.get("hwid", "") or ""
                    vid, pid = None, None
                    m = re.search(r"VID:PID=([0-9A-Fa-f]{4}):([0-9A-Fa-f]{4})", hwid)
                    if m:
                        vid = int(m.group(1), 16)
                        pid = int(m.group(2), 16)
                    seen.add(dev)
                    ports.append({
                        "port": dev,
                        "description": item.get("description") or dev,
                        "hwid": hwid,
                        "vid": vid,
                        "pid": pid,
                    })
        except Exception:
            pass

    for pattern in ("/dev/ttyUSB*", "/dev/ttyACM*", "/dev/cu.usb*", "/dev/cu.SLAB*", "/dev/cu.wchusb*"):
        for dev in sorted(glob.glob(pattern)):
            if dev in seen:
                continue
            vid, pid = read_linux_usb_vid_pid(dev)
            desc = Path(dev).name
            if vid is not None and pid is not None:
                desc = f"{dev} (USB {vid:04X}:{pid:04X})"
            ports.append({
                "port": dev,
                "description": desc,
                "hwid": f"USB VID:PID={vid:04X}:{pid:04X}" if vid is not None else "",
                "vid": vid,
                "pid": pid,
            })

    return {
        "pio_available": pio_bin is not None,
        "ports": ports,
    }


def read_linux_usb_vid_pid(dev_path: str) -> tuple[int | None, int | None]:
    name = Path(dev_path).name
    sys_dev = Path(f"/sys/class/tty/{name}/device")
    try:
        cur = sys_dev.resolve()
        for _ in range(6):
            v_file = cur / "idVendor"
            p_file = cur / "idProduct"
            if v_file.is_file() and p_file.is_file():
                vid = int(v_file.read_text().strip(), 16)
                pid = int(p_file.read_text().strip(), 16)
                return vid, pid
            cur = cur.parent
    except Exception:
        pass
    return None, None


def validate_and_generate_header(cfg: dict) -> tuple[bool, str]:
    node_id = str(cfg.get("node_id", "")).strip()
    cluster_id = str(cfg.get("cluster_id", "")).strip()
    role = str(cfg.get("role", "edge")).strip()
    if not node_id or len(node_id) > 15:
        return False, "Node ID must be 1 to 15 characters."
    if not cluster_id or len(cluster_id) > 15:
        return False, "Cluster ID must be 1 to 15 characters."
    if role not in ("gateway", "edge"):
        return False, "Role must be gateway or edge."

    wifi_ch = int(cfg.get("wifi_channel", 6))
    if wifi_ch < 1 or wifi_ch > 13:
        return False, "Wi-Fi channel must be between 1 and 13."

    ap_ssid = str(cfg.get("ap_ssid", "MeshCluster")).strip()
    ap_pass = str(cfg.get("ap_password", ""))
    if role == "gateway":
        if not ap_ssid:
            return False, "Gateway Wi-Fi SSID is required."
        if len(ap_pass) > 0 and len(ap_pass) < 8:
            return False, "Gateway Wi-Fi password must be empty (open) or at least 8 characters."

    status_led_pin = int(cfg.get("status_led_pin", 2))
    status_led_active_low = bool(cfg.get("status_led_active_low", False))
    if status_led_pin >= 0 and status_led_pin not in OUTPUT_PINS:
        return False, f"Invalid status LED GPIO {status_led_pin}."

    sensors = cfg.get("sensors", [])
    controls = cfg.get("controls", [])
    if len(sensors) > 8:
        return False, "Maximum 8 sensors allowed per node."
    if len(controls) > 8:
        return False, "Maximum 8 controls allowed per node."

    lines = [
        "#pragma once",
        "",
        "// Generated by MeshCluster Studio WebUI.",
        '#include "NodeConfig.h"',
        "",
        "namespace nodecfg {",
        "",
    ]

    if sensors:
        lines.append("static const meshcore::SensorSpec kSensors[] = {")
        for s in sensors:
            key = str(s.get("key", "")).strip()
            kind = str(s.get("kind", ""))
            if not key or len(key) > 15:
                return False, "Every sensor key must be 1 to 15 characters."
            if kind not in SENSOR_ENUM_MAP:
                return False, f"Unknown sensor kind: {kind}"
            pin = int(s.get("pin", -1))
            pin2 = int(s.get("pin2", -1))
            param = int(s.get("param", 0))
            pullup = "true" if s.get("pullup") else "false"
            deadband = float(s.get("deadband", 0.5))
            poll_ms = max(100, int(s.get("poll_ms", 2000)))
            scale = float(s.get("scale", 1.0))
            offset = float(s.get("offset", 0.0))
            unit = str(s.get("unit", "")).strip()
            unit_cpp = f'"{c_escape(unit)}"' if unit else "nullptr"
            lines.append(
                f'    {{"{c_escape(key)}", meshcore::SensorKind::{SENSOR_ENUM_MAP[kind]}, '
                f"{pin}, {pullup}, {deadband}f, {poll_ms}UL, {scale}f, {offset}f, {pin2}, {param}, {unit_cpp}}},"
            )
        lines.extend(["};", ""])

    if controls:
        lines.append("static const meshcore::ControlSpec kControls[] = {")
        for c in controls:
            key = str(c.get("key", "")).strip()
            mode = str(c.get("mode", "binary"))
            if not key or len(key) > 15:
                return False, "Every control key must be 1 to 15 characters."
            if mode not in ("binary", "range"):
                return False, f"Invalid control mode: {mode}"
            pin = int(c.get("pin", -1))
            if pin not in OUTPUT_PINS:
                return False, f"Control '{key}' pin {pin} is not a valid ESP32 output GPIO."
            active_low = "true" if c.get("active_low") else "false"
            safe_boot = float(c.get("safe_boot", 0.0))
            post_timer = float(c.get("post_timer", 0.0))
            pwm_ch = int(c.get("pwm_channel", 0))
            pwm_freq = int(c.get("pwm_freq_hz", 5000))
            min_duty = int(c.get("min_duty", 0))
            max_duty = int(c.get("max_duty", 255))
            max_dur = int(c.get("max_duration_ms", 86400000))
            mode_cpp = "Range" if mode == "range" else "Binary"
            lines.append(
                f'    {{"{c_escape(key)}", meshcore::ControlMode::{mode_cpp}, '
                f"{pin}, {active_low}, {safe_boot}f, {post_timer}f, "
                f"{pwm_ch}, {pwm_freq}UL, {min_duty}, {max_duty}, {max_dur}UL}},"
            )
        lines.extend(["};", ""])

    lora = cfg.get("lora") or {}
    lora_enabled = (role == "gateway") and bool(lora.get("enabled", False))
    lora_chip = str(lora.get("chip", "sx1278"))
    if lora_chip not in LORA_CHIP_MAP:
        return False, f"Invalid LoRa chip: {lora_chip}"

    lines.extend([
        "inline meshcore::NodeConfig buildNodeConfig() {",
        "  meshcore::NodeConfig cfg;",
        f'  cfg.node_id = "{c_escape(node_id)}";',
        f'  cfg.cluster_id = "{c_escape(cluster_id)}";',
        f'  cfg.role = meshcore::NodeRole::{"Gateway" if role == "gateway" else "Edge"};',
        f"  cfg.wifi_channel = {wifi_ch};",
        f'  cfg.ap_ssid = "{c_escape(ap_ssid)}";',
        f'  cfg.ap_password = "{c_escape(ap_pass)}";',
        f"  cfg.status_led_pin = {status_led_pin};",
        f'  cfg.status_led_active_low = {"true" if status_led_active_low else "false"};',
        "  cfg.heartbeat_ms = 2000;",
        "  cfg.local_timeout_ms = 7000;",
        "  cfg.remote_timeout_ms = 20000;",
    ])

    if sensors:
        lines.extend([
            "  cfg.sensors = kSensors;",
            "  cfg.sensor_count = sizeof(kSensors) / sizeof(kSensors[0]);",
        ])
    if controls:
        lines.extend([
            "  cfg.controls = kControls;",
            "  cfg.control_count = sizeof(kControls) / sizeof(kControls[0]);",
        ])

    lines.append(f'  cfg.lora.enabled = {"true" if lora_enabled else "false"};')
    if lora_enabled:
        lines.extend([
            f"  cfg.lora.chip = meshcore::LoRaRadioChip::{LORA_CHIP_MAP[lora_chip]};",
            f'  cfg.lora.freq_mhz = {float(lora.get("freq_mhz", 433.0))}f;',
            f'  cfg.lora.bandwidth_khz = {float(lora.get("bandwidth_khz", 125.0))}f;',
            f'  cfg.lora.spreading_factor = {int(lora.get("sf", 9))};',
            f'  cfg.lora.coding_rate = {int(lora.get("cr", 7))};',
            f'  cfg.lora.tx_power_dbm = {int(lora.get("tx_power", 17))};',
            f'  cfg.lora.sck = {int(lora.get("sck", 18))};',
            f'  cfg.lora.miso = {int(lora.get("miso", 19))};',
            f'  cfg.lora.mosi = {int(lora.get("mosi", 23))};',
            f'  cfg.lora.ss = {int(lora.get("ss", 5))};',
            f'  cfg.lora.dio0 = {int(lora.get("dio0", 26))};',
            f'  cfg.lora.rst = {int(lora.get("rst", 14))};',
            f'  cfg.lora.busy = {int(lora.get("busy", -1))};',
        ])

    lines.extend(["  return cfg;", "}", "", "}  // namespace nodecfg", ""])
    return True, "\n".join(lines)


class MeshStudioHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(WEBUI_DIR), **kwargs)

    def log_message(self, format: str, *args) -> None:  # noqa: A002
        return

    def end_headers(self) -> None:
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def send_json(self, code: int, payload: dict) -> None:
        raw = json.dumps(payload).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def read_json_body(self) -> dict | None:
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            return None
        if length <= 0 or length > 2_000_000:
            return None
        raw = self.rfile.read(length)
        try:
            data = json.loads(raw.decode("utf-8"))
            return data if isinstance(data, dict) else None
        except Exception:
            return None

    def send_sse_event(self, event: str, data: dict) -> None:
        payload = f"event: {event}\ndata: {json.dumps(data)}\n\n".encode("utf-8")
        self.wfile.write(payload)
        self.wfile.flush()

    def do_GET(self) -> None:  # noqa: N802
        path = self.path.split("?", 1)[0]
        if path == "/api/ports":
            self.send_json(HTTPStatus.OK, detect_serial_ports())
            return
        if path == "/api/config":
            parsed = parse_current_node_config()
            self.send_json(HTTPStatus.OK, {"ok": True, "exists": parsed is not None, "config": parsed})
            return
        if path == "/":
            self.path = "/index.html"
        super().do_GET()

    def do_POST(self) -> None:  # noqa: N802
        path = self.path.split("?", 1)[0]
        if path in ("/api/flash", "/api/build"):
            body = self.read_json_body() or {}
            cfg = body.get("config") or {}
            upload_port = str(body.get("port", "")).strip()
            upload = (path == "/api/flash")

            ok, result = validate_and_generate_header(cfg)
            if not ok:
                self.send_json(HTTPStatus.BAD_REQUEST, {"ok": False, "error": result})
                return

            pio_bin = shutil.which("pio")
            if not pio_bin:
                self.send_json(HTTPStatus.BAD_REQUEST, {"ok": False, "error": "PlatformIO CLI (`pio`) was not found on PATH."})
                return

            if upload and not upload_port:
                self.send_json(HTTPStatus.BAD_REQUEST, {"ok": False, "error": "Please select a USB serial port first."})
                return

            NODE_CONFIG_PATH.parent.mkdir(parents=True, exist_ok=True)
            NODE_CONFIG_PATH.write_text(result, encoding="utf-8")

            # Force main.cpp recompilation whenever node_config.h changes.
            main_obj = ROOT_DIR / ".pio" / "build" / "esp32doit-devkit-v1" / "src" / "main.cpp.o"
            if main_obj.exists():
                try:
                    main_obj.unlink()
                except OSError:
                    pass

            cmd = [pio_bin, "run", "-e", "esp32doit-devkit-v1"]
            if upload:
                cmd.extend(["-t", "upload", "--upload-port", upload_port])

            self.send_response(HTTPStatus.OK)
            self.send_header("Content-Type", "text/event-stream; charset=utf-8")
            self.end_headers()

            self.send_sse_event("log", {"line": f"Generated {NODE_CONFIG_PATH.relative_to(ROOT_DIR)}"})
            self.send_sse_event("log", {"line": f"Running: {' '.join(cmd)}"})

            try:
                proc = subprocess.Popen(
                    cmd,
                    cwd=str(ROOT_DIR),
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    text=True,
                    bufsize=1,
                )
                assert proc.stdout is not None
                for line in proc.stdout:
                    self.send_sse_event("log", {"line": line.rstrip("\r\n")})
                rc = proc.wait()
                self.send_sse_event("done", {"ok": rc == 0, "code": rc})
            except Exception as exc:
                self.send_sse_event("done", {"ok": False, "code": -1, "error": str(exc)})
            return

        self.send_json(HTTPStatus.NOT_FOUND, {"error": "not_found"})


def main() -> None:
    parser = argparse.ArgumentParser(description="MeshCluster Studio local configuration & PlatformIO flash server")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=int(os.environ.get("PORT", "8765")))
    args = parser.parse_args()

    server = ThreadingHTTPServer((args.host, args.port), MeshStudioHandler)
    print(f"MeshCluster Studio running at http://{args.host}:{args.port}")
    print("Open in Chrome / Edge / Brave. Ctrl+C to stop.")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")


if __name__ == "__main__":
    main()
