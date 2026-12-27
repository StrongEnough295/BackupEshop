import time
import os
import ssl
import json
import urllib.request
from flask import Flask, jsonify, send_from_directory, abort

app = Flask(__name__)
BASE_DIR = os.path.dirname(__file__)
DOWNLOAD_FOLDER = os.path.join(BASE_DIR, "downloads")
ICON_FOLDER = os.path.join(BASE_DIR, "icons")
STATS_FILE = os.path.join(BASE_DIR, "downloads_count.json")

UPSTASH_URL = os.environ.get("UPSTASH_REDIS_REST_URL", "").strip().rstrip("/")
UPSTASH_TOKEN = os.environ.get("UPSTASH_REDIS_REST_TOKEN", "").strip()

os.makedirs(DOWNLOAD_FOLDER, exist_ok=True)
os.makedirs(ICON_FOLDER, exist_ok=True)

CATALOG = [
    {
        "id": "eshoplatest",
        "title": "Backup eShop",
        "developer": "StrongEnough",
        "version": "0.5.0",
        "category": "Utilities",
        "filename": "Switcheshop.nro",
        "icon": "switcheshop.png",
        "description": "Latest version of Backup eShop.",
        "color": "#FFA500"
    },
    {
        "id": "nx-shell",
        "title": "NX-Shell",
        "developer": "DefenderOfHyrule",
        "version": "4.0.2",
        "category": "File Managers",
        "filename": "NX-Shell.nro",
        "icon": "nx-shell.png",
        "description": "Multi-purpose file manager with text viewer, image viewer, and archive support.",
        "color": "#0084ff"
    },
    {
        "id": "jksv",
        "title": "JKSV",
        "developer": "J-D-K",
        "version": "11.12.2023",
        "category": "Save Managers",
        "filename": "JKSV.nro",
        "icon": "jksv.png",
        "description": "Backup and restore your local game save files safely to your SD card.",
        "color": "#ADD8E6"
    },
    {
        "id": "hb-appstore",
        "title": "Homebrew App Store",
        "developer": "4TU Team",
        "version": "2.3.2",
        "category": "Utilities",
        "filename": "appstore.nro",
        "icon": "appstore.png",
        "description": "Browse and install open-source homebrew apps directly on your Switch.",
        "color": "#e60012"
    },
    {
        "id": "buttonbreakswitch",
        "title": "ButtonBreakSwitch",
        "developer": "StrongEnough",
        "version": "1.0.0",
        "category": "Games",
        "filename": "ButtonBreakSwitch.nro",
        "icon": "buttonbreakswitch.png",
        "description": "Button Break... but for the Switch!",
        "color": "#008000"
    },
    {
        "id": "hbmenu",
        "title": "Homebrew Menu",
        "developer": "switchbrew",
        "version": "3.6.1",
        "category": "HB launchers",
        "filename": "hbmenu.nro",
        "icon": "hbmenu.png",
        "description": "See Homebrew Applications for SD layout and applications, etc.",
        "color": "#60CCCC"
    },
    {
        "id": "sphaira",
        "title": "Sphaira",
        "developer": "NaGaa95",
        "version": "1.1.4",
        "category": "HB launchers",
        "filename": "sphaira.nro",
        "icon": "sphaira.png",
        "description": "A homebrew menu for the Nintendo Switch.",
        "color": "#22D172"
    },
    {
        "id": "nxthemes",
        "title": "SwitchThemesInjector",
        "developer": "exelix11",
        "version": "3.0.2",
        "category": "Mods & Stuff",
        "filename": "NXThemesInstaller.nro",
        "icon": "nxthemesinjector.png",
        "description": "A custom theme installer",
        "color": "#000000"
    },
    {
        "id": "gd",
        "title": "Geometry Dash",
        "developer": "NaGaa95",
        "version": "1.0.4",
        "category": "Games",
        "filename": "gdash_nx.nro",
        "icon": "gd.png",
        "description": "A Geometry Dash loader for the switch.",
        "color": "#074E6A"
    },
    {
        "id": "checkpoint",
        "title": "Checkpoint",
        "developer": "BernardoGiordano",
        "version": "5.3.0",
        "category": "Save Managers",
        "filename": "Checkpoint.nro",
        "icon": "checkpoint.png",
        "description": "A fast and simple homebrew save management framework for 3DS and Switch, written in C++.",
        "color": "#CFF4F1"
    },
    {
        "id": "modmanager",
        "title": "SimpleModManager",
        "developer": "nadrino",
        "version": "2.1.4",
        "category": "Mods & Stuff",
        "filename": "SimpleModManager.nro",
        "icon": "modmanager.png",
        "description": "SimpleModManager is an homebrew app for the Nintendo Switch CFW : Atmosphere. It allows to manage your mods (via LayeredFS).",
        "color": "#67B83C"
    },
    {
        "id": "moddownloader",
        "title": "SimpleModDownloader",
        "developer": "PoloNX",
        "version": "2.3.0",
        "category": "Mods & Stuff",
        "filename": "SimpleModDownloader.nro",
        "icon": "moddownloader.png",
        "description": "A switch homebrew which downloads mods from gamebanana.",
        "color": "#FFF1BE"
    },
    {
        "id": "linkonline",
        "title": "Linkalho",
        "developer": "rrocha & Impeeza",
        "version": "2.0.2",
        "category": "Utilities",
        "filename": "Linkalho.nro",
        "icon": "linkonline.png",
        "description": "Linkalho is an homebrew app that will link NNID accounts offline. It links (or unlinks) existing accounts so you won't lose your saves. This app does not create new accounts. If you create a new account and want to link it, just re-run the app.",
        "color": "#081B29"
    },
    {
        "id": "oot",
        "title": "Shipwright-Switch",
        "developer": "HarbourMasters",
        "version": "8.0.6-1",
        "category": "Games",
        "filename": "SoH-MacReady-Golf-Switch-Rev1.zip",
        "icon": "oot.png",
        "description": "The Legend of Zelda: Ocarina of Time native port for the Nintendo Switch. Requires your own rom and the PC files.",
        "color": "#75A3F5"
    },
    {
        "id": "moon",
        "title": "Moonlight",
        "developer": "XITRIX",
        "version": "1.5.0",
        "category": "Mods & Stuff",
        "filename": "Moonlight-Switch.nro",
        "icon": "moonlight.png",
        "description": "Moonlight-Switch is a port of Moonlight Game Streaming Project for Nintendo Switch and Nintendo Switch 2.",
        "color": "#D4EFEA"
    },
    {
        "id": "dk64",
        "title": "DK64Recomp",
        "developer": "Trinalord777",
        "version": "1.1.2",
        "category": "Games",
        "filename": "DK64Recomp-NX-v1.1.2.zip",
        "icon": "dk64.png",
        "description": "DK64Recomp-NX is an unofficial port of Donkey Kong 64 (Nintendo 64, 1999) to the Nintendo Switch (homebrew). The game's MIPS code is translated to C ahead of time by a static recompiler, the N64 system it runs on is reimplemented natively, and its graphics are drawn with GLideN64 on OpenGL. There is no CPU emulation. Requires your own Donkey Kong 64 (USA).z64 Rom.",
        "color": "#F04E23"
    },
         {
        "id": "90dns",
        "title": "90DNS Tester",
        "developer": "meganukebmp",
        "version": "1.1.0",
        "category": "Utilities",
        "filename": "Switch_90DNS_tester.nro",
        "icon": "90dns.jpg",
        "description": "A simple switch homebrew that does DNS resolution to see if we reach Nintendo's servers. This works with DNS MITM and 90DNS.",
        "color": "#000000"
    },
    {
        "id": "dbi",
        "title": "DBI",
        "developer": "rashevskyv",
        "version": "921",
        "category": "Tools",
        "filename": "dbi.zip",
        "icon": "dbi.png",
        "description": "The ultimate Nintendo Switch homebrew tool. This project provides high-quality translations for 22+ languages, ensuring that every Switch user can enjoy DBI in their native tongue.",
        "color": "#262626"
    },
    {
        "id": "payload",
        "title": "Reboot to Payload",
        "developer": "Atmosphere-NX",
        "version": "1.0.0",
        "category": "Tools",
        "filename": "reboot_to_payload.nro",
        "icon": "payload.png",
        "description": "Reboots your switch to the hekate payload.",
        "color": "#303242"
    },
    {
        "id": "daybreak",
        "title": "Daybreak",
        "developer": "Atmosphere-NX",
        "version": "1.0.0",
        "category": "Tools",
        "filename": "daybreak.nro",
        "icon": "daybreak.png",
        "description": "A Nintendo Switch safe firmware updater.",
        "color": "#303242"
    }
]

def upstash_cmd(args):
    if not UPSTASH_URL or not UPSTASH_TOKEN:
        return None
    try:
        ctx = ssl.create_default_context()
        req = urllib.request.Request(
            UPSTASH_URL,
            data=json.dumps(args).encode("utf-8"),
            headers={
                "Authorization": f"Bearer {UPSTASH_TOKEN}",
                "Content-Type": "application/json"
            },
            method="POST"
        )
        with urllib.request.urlopen(req, context=ctx, timeout=5) as resp:
            return json.loads(resp.read().decode("utf-8")).get("result")
    except Exception as e:
        print("Upstash error:", e, flush=True)
        return None

def load_counts():
    if UPSTASH_URL and UPSTASH_TOKEN:
        res = upstash_cmd(["HGETALL", "eshop_downloads"])
        if isinstance(res, list):
            return {res[i]: int(res[i + 1]) for i in range(0, len(res), 2)}
    if not os.path.isfile(STATS_FILE):
        return {}
    try:
        with open(STATS_FILE, "r") as f:
            return json.load(f)
    except Exception:
        return {}

def increment_count(filename):
    if UPSTASH_URL and UPSTASH_TOKEN:
        res = upstash_cmd(["HINCRBY", "eshop_downloads", filename, 1])
        if res is not None:
            return
    counts = load_counts()
    counts[filename] = counts.get(filename, 0) + 1
    try:
        with open(STATS_FILE, "w") as f:
            json.dump(counts, f, indent=2)
    except Exception:
        pass

def load_added_timestamps():
    now = int(time.time())
    if UPSTASH_URL and UPSTASH_TOKEN:
        res = upstash_cmd(["HGETALL", "eshop_added_at"])
        if isinstance(res, list):
            stamps = {res[i]: int(res[i + 1]) for i in range(0, len(res), 2)}
            for idx, item in enumerate(CATALOG):
                if item["id"] not in stamps:
                    ts = now + idx
                    upstash_cmd(["HSETNX", "eshop_added_at", item["id"], ts])
                    stamps[item["id"]] = ts
            return stamps
    return {item["id"]: idx for idx, item in enumerate(CATALOG)}


@app.route("/api/storage-status")
def storage_status():
    has_vars = bool(UPSTASH_URL and UPSTASH_TOKEN)
    ping = upstash_cmd(["PING"]) if has_vars else None
    return jsonify({
        "upstash_env_vars_set": has_vars,
        "upstash_ping": ping,
        "mode": "upstash_persistent" if ping == "PONG" else "local_ephemeral_disk"
    })

@app.route("/api/catalog")
def api_catalog():
    counts = load_counts()
    stamps = load_added_timestamps()
    result = []
    for item in CATALOG:
        entry = dict(item)
        entry["downloads"] = counts.get(item["filename"], 0)
        entry["added_at"] = stamps.get(item["id"], 0)
        result.append(entry)
    return jsonify(result)

@app.route("/icons/<filename>")
def get_icon(filename):
    safe_name = os.path.basename(filename)
    file_path = os.path.join(ICON_FOLDER, safe_name)
    if not os.path.isfile(file_path):
        abort(404)
    return send_from_directory(ICON_FOLDER, safe_name)

@app.route("/download/<filename>")
def download_file(filename):
    safe_name = os.path.basename(filename)
    file_path = os.path.join(DOWNLOAD_FOLDER, safe_name)
    if not os.path.isfile(file_path):
        abort(404)
    increment_count(safe_name)
    return send_from_directory(DOWNLOAD_FOLDER, safe_name, as_attachment=True)

if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000, debug=True, threaded=True)
