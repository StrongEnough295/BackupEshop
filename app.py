import os
from flask import Flask, jsonify, send_from_directory, abort

app = Flask(__name__)
BASE_DIR = os.path.dirname(__file__)
DOWNLOAD_FOLDER = os.path.join(BASE_DIR, "downloads")
ICON_FOLDER = os.path.join(BASE_DIR, "icons")
os.makedirs(DOWNLOAD_FOLDER, exist_ok=True)
os.makedirs(ICON_FOLDER, exist_ok=True)

CATALOG = [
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
        "id": "eshoplatest",
        "title": "Backup eShop",
        "developer": "StrongEnough",
        "version": "0.1.0",
        "category": "Utilities",
        "filename": "Switcheshop.nro",
        "icon": "switcheshop.png",
        "description": "Latest version of Buckup eShop.",
        "color": "#FFA500"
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
    }
]

@app.route("/api/catalog")
def api_catalog():
    return jsonify(CATALOG)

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
    return send_from_directory(DOWNLOAD_FOLDER, safe_name, as_attachment=True)

if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000, debug=True, threaded=True)
