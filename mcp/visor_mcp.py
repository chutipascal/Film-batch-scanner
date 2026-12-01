#!/usr/bin/env python3
"""MCP server for visor_v600 (Epson V600 film scanner).

Lets an MCP client (e.g. Claude Code) drive the *running* visor_v600
application: change scan settings, scan negative strips or slides, look at
the photos, edit them and save them.  Every action happens in the open
window, so the user sees the result there.

Transport: MCP over stdio (newline-delimited JSON-RPC 2.0).  Only the Python
standard library is used, so there is nothing to install.

The application must be running; this server talks to it over its local
control socket ($VISOR_V600_SOCKET, else $XDG_RUNTIME_DIR/visor_v600.sock,
else /tmp/visor_v600-<uid>.sock).

Register it in Claude Code with:
    claude mcp add visor-v600 -- python3 /path/to/bscanner/mcp/visor_mcp.py
"""
import itertools
import json
import os
import socket
import sys

SERVER_NAME = "visor-v600"
SERVER_VERSION = "1.0.0"
PROTOCOL_VERSIONS = ("2025-06-18", "2025-03-26", "2024-11-05")

# Scans at high resolution can take many minutes
TIMEOUT_DEFAULT = 60
TIMEOUT_LONG = 3600


# ------------------------------------------------------------ app socket

def socket_path():
    env = os.environ.get("VISOR_V600_SOCKET")
    if env:
        return env
    runtime = os.environ.get("XDG_RUNTIME_DIR")
    if runtime and os.path.isdir(runtime):
        return os.path.join(runtime, "visor_v600.sock")
    return f"/tmp/visor_v600-{os.getuid()}.sock"


class AppError(Exception):
    pass


_ids = itertools.count(1)


def call_app(cmd, args=None, timeout=TIMEOUT_DEFAULT):
    """Send one command to the running app and return its result."""
    path = socket_path()
    req_id = next(_ids)
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(timeout)
        s.connect(path)
    except (FileNotFoundError, ConnectionRefusedError):
        raise AppError(
            "visor_v600 is not running (no control socket at %s). "
            "Ask the user to open the application." % path)
    except OSError as e:
        raise AppError("cannot connect to visor_v600 at %s: %s" % (path, e))
    with s:
        s.sendall((json.dumps({"id": req_id, "cmd": cmd, "args": args or {}})
                   + "\n").encode())
        buf = b""
        while True:
            try:
                chunk = s.recv(1 << 20)
            except socket.timeout:
                raise AppError("timed out after %d s waiting for the app (%s)"
                               % (timeout, cmd))
            if not chunk:
                raise AppError("the app closed the connection (%s)" % cmd)
            buf += chunk
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                resp = json.loads(line)
                if resp.get("id") != req_id:
                    continue
                if not resp.get("ok"):
                    raise AppError(resp.get("error", "unknown error"))
                return resp.get("result", {})


# ------------------------------------------------------------------ tools

PHOTO_REF = {
    "description": "Photo to use: its tab name as shown in the app "
                   "(e.g. '1-3' = strip 1, photo 3; 'S2' = slide 2; "
                   "'M1 6x7' = 120 frame 1) or its 0-based index from "
                   "list_photos.",
    "anyOf": [{"type": "string"}, {"type": "integer", "minimum": 0}],
}
MAX_SIZE = {
    "type": "integer", "minimum": 64, "maximum": 4096, "default": 1024,
    "description": "Longest side of the returned preview, in pixels.",
}

TOOLS = [
    {
        "name": "get_status",
        "description": "State of the running app: whether it is busy "
                       "scanning, the scanner and what its driver offers "
                       "(resolutions, bit depths per resolution, scan area), "
                       "current settings (with greyed-out options and why) "
                       "and how many photos are open.",
        "inputSchema": {"type": "object", "properties": {}},
        "cmd": "get_status",
    },
    {
        "name": "detect_scanner",
        "description": "Ask the scanner driver again what it offers (same as "
                       "the 'Detect scanner' button), e.g. after switching "
                       "the scanner on. Takes a few seconds.",
        "inputSchema": {"type": "object", "properties": {}},
        "cmd": "detect_scanner",
        "timeout": 300,
    },
    {
        "name": "set_settings",
        "description": "Change scan settings in the app window. Only the "
                       "given fields change. Options that are greyed out "
                       "with the resulting settings are remembered but not "
                       "applied; the reason comes back in 'warnings'. "
                       "Returns the resulting settings.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "film_type": {"type": "string",
                              "enum": ["bw_negative", "color_negative",
                                       "color_slide"]},
                "dpi": {"type": "integer",
                        "description": "One of the resolutions the driver "
                                       "offers (see get_status)."},
                "frame": {"type": "string",
                          "enum": ["full", "half", "medium"],
                          "description": "full = 35 mm 24x36, half = 35 mm "
                                         "18x24 (full/half not used with "
                                         "mounted slides), medium = 120 film "
                                         "in the medium format holder: each "
                                         "frame is detected and its format "
                                         "(6x4.5, 6x6, 6x7, 6x8, 6x9) "
                                         "recognised. With film_type "
                                         "color_slide + medium: 120 slide "
                                         "film."},
                "depth16": {"type": "boolean",
                            "description": "Scan with 16 bits per channel."},
                "dust": {"type": "boolean",
                         "description": "Remove dust specks: negatives only "
                                        "(not slides), >= 800 dpi."},
                "detect": {"type": "boolean",
                           "description": "Auto-detect frames (always on "
                                          "for slides)."},
                "save_folder": {"type": "string",
                                "description": "Default folder for saving "
                                               "(must exist)."},
                "save_raw": {"type": "boolean",
                             "description": "The app's 'Also save RAW "
                                            "(TIFF)' checkbox: default for "
                                            "save_photos."},
            },
        },
        "cmd": "set_settings",
    },
    {
        "name": "scan",
        "description": "Scan with the current settings, exactly like the "
                       "buttons in the app, and wait until the photos are "
                       "ready. 'all' scans both 35 mm negative strips, or the "
                       "whole holder for mounted slides (film_type "
                       "color_slide) and for 120 film (frame medium), and "
                       "replaces the open photos; strip1/strip2 (35 mm "
                       "strips only) add to them. Can take several minutes "
                       "at high resolution. Returns the list of photos.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "target": {"type": "string",
                           "enum": ["all", "strip1", "strip2", "slides"],
                           "default": "all"},
            },
        },
        "cmd": "scan",
        "timeout": TIMEOUT_LONG,
    },
    {
        "name": "list_photos",
        "description": "Photos open in the app (one tab each) with their "
                       "size and current adjustments.",
        "inputSchema": {"type": "object", "properties": {}},
        "cmd": "list_photos",
    },
    {
        "name": "get_photo",
        "description": "Show a photo in the app (selects its tab) and return "
                       "a preview of it plus its details. version "
                       "'processed' (default): as shown in the app, with "
                       "levels, dust removal and its current adjustments. "
                       "version 'raw': the frame as the scanner delivered "
                       "it, without any processing (flat, low contrast; "
                       "shown in 8 bits even if the RAW is 16-bit, see "
                       "raw_bit_depth).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "photo": PHOTO_REF,
                "version": {"type": "string", "enum": ["processed", "raw"],
                            "default": "processed"},
                "max_size": MAX_SIZE,
            },
            "required": ["photo"],
        },
        "cmd": "get_photo",
    },
    {
        "name": "adjust_photo",
        "description": "Edit a photo in the app by moving its controls (the "
                       "user sees it change) and return the new preview. "
                       "Only the given fields change. Ranges: brightness "
                       "-100..100 (0 = none), contrast 0.01..3 (1 = none), "
                       "gamma 0.01..5 (1 = none), red and "
                       "blue 0.5..1.5 (1 = none). Values outside are "
                       "clamped. 'reset' first restores the defaults. "
                       "'rotate' is in quarter turns clockwise (negative = "
                       "counter-clockwise); 'mirror' flips horizontally.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "photo": PHOTO_REF,
                "brightness": {"type": "integer"},
                "contrast": {"type": "number"},
                "gamma": {"type": "number"},
                "red": {"type": "number"},
                "blue": {"type": "number"},
                "rotate": {"type": "integer"},
                "mirror": {"type": "boolean"},
                "reset": {"type": "boolean"},
                "include_image": {"type": "boolean", "default": True},
                "max_size": MAX_SIZE,
            },
            "required": ["photo"],
        },
        "cmd": "adjust_photo",
    },
    {
        "name": "close_photo",
        "description": "Discard a photo: close its tab in the app (it is "
                       "not saved).",
        "inputSchema": {
            "type": "object",
            "properties": {"photo": PHOTO_REF},
            "required": ["photo"],
        },
        "cmd": "close_photo",
    },
    {
        "name": "save_photos",
        "description": "Save photos as JPEG with their adjustments, numbered "
                       "SCN000001.jpg, SCN000002.jpg... after the highest "
                       "number already in the folder. Saves all open photos, "
                       "or only 'photo'. Uses the default save folder unless "
                       "'folder' is given ('set_default' makes it the new "
                       "default). With 'raw', also writes SCNnnnnnn.tif with "
                       "the same number: the frame as the scanner delivered "
                       "it (lossless, 16-bit if scanned in 16-bit, no levels, "
                       "dust removal or adjustments; rotation and mirror "
                       "applied). 'raw' defaults to the app's 'Also save RAW' "
                       "checkbox. Returns the saved paths.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "photo": PHOTO_REF,
                "folder": {"type": "string"},
                "set_default": {"type": "boolean", "default": False},
                "raw": {"type": "boolean",
                        "description": "Also save the RAW TIFF."},
            },
        },
        "cmd": "save_photos",
        "timeout": 600,
    },
]
TOOLS.append({
    "name": "open_in_editor",
    "description": "Open a photo in RawTherapee or darktable: it is saved "
                   "as SCNnnnnnn.tif (lossless) in the app's save folder, "
                   "with the usual numbering, and opened in that program. "
                   "version 'raw' (default): the frame as the scanner "
                   "delivered it, 16-bit if scanned in 16-bit, without "
                   "levels, dust removal or adjustments (for developing "
                   "there). version 'processed': the photo as shown in the "
                   "app, with levels, dust removal and the editor's "
                   "adjustments (8-bit). Uses the active photo unless "
                   "'photo' is given (then it is selected in the app). "
                   "Returns the file path.",
    "inputSchema": {
        "type": "object",
        "properties": {
            "app": {"type": "string", "enum": ["rawtherapee", "darktable"]},
            "photo": PHOTO_REF,
            "version": {"type": "string", "enum": ["raw", "processed"],
                        "default": "raw"},
        },
        "required": ["app"],
    },
    "cmd": "open_in_editor",
})
TOOLS_BY_NAME = {t["name"]: t for t in TOOLS}


def call_tool(name, args):
    """Run a tool; returns MCP content items (text and maybe one image)."""
    tool = TOOLS_BY_NAME.get(name)
    if tool is None:
        raise AppError("unknown tool: %s" % name)
    result = call_app(tool["cmd"], args, tool.get("timeout", TIMEOUT_DEFAULT))
    content = []
    image = result.pop("image_jpeg_base64", None)
    content.append({"type": "text",
                    "text": json.dumps(result, indent=1, ensure_ascii=False)})
    if image:
        content.append({"type": "image", "data": image,
                        "mimeType": "image/jpeg"})
    return content


# ----------------------------------------------------------- MCP / JSON-RPC

def send(msg):
    sys.stdout.write(json.dumps(msg, ensure_ascii=False) + "\n")
    sys.stdout.flush()


def handle(req):
    method = req.get("method")
    params = req.get("params") or {}

    if method == "initialize":
        asked = params.get("protocolVersion")
        version = asked if asked in PROTOCOL_VERSIONS else PROTOCOL_VERSIONS[0]
        return {
            "protocolVersion": version,
            "capabilities": {"tools": {"listChanged": False}},
            "serverInfo": {"name": SERVER_NAME, "version": SERVER_VERSION},
            "instructions": "Drives the running visor_v600 film scanner app "
                            "(Epson V600). Start with get_status. The user "
                            "watches the app window while you work.",
        }
    if method == "ping":
        return {}
    if method == "tools/list":
        return {"tools": [{k: t[k] for k in ("name", "description",
                                             "inputSchema")}
                          for t in TOOLS]}
    if method == "tools/call":
        name = params.get("name")
        try:
            content = call_tool(name, params.get("arguments") or {})
            return {"content": content, "isError": False}
        except AppError as e:
            return {"content": [{"type": "text", "text": str(e)}],
                    "isError": True}
    raise LookupError(method)


def main():
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            req = json.loads(line)
        except json.JSONDecodeError as e:
            send({"jsonrpc": "2.0", "id": None,
                  "error": {"code": -32700, "message": "parse error: %s" % e}})
            continue
        if "id" not in req:  # notification (e.g. notifications/initialized)
            continue
        try:
            send({"jsonrpc": "2.0", "id": req["id"], "result": handle(req)})
        except LookupError:
            send({"jsonrpc": "2.0", "id": req["id"],
                  "error": {"code": -32601,
                            "message": "method not found: %s"
                                       % req.get("method")}})
        except Exception as e:  # never let the server die on one request
            send({"jsonrpc": "2.0", "id": req["id"],
                  "error": {"code": -32603, "message": "internal error: %s"
                                                      % e}})


if __name__ == "__main__":
    main()
