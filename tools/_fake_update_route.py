#!/usr/bin/env python3
"""Fake site: serve OTA update files from FAKE_UPDATE_DIR under /update/."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/tests/stub/fake_server.py"
text = io.open(PATH, encoding="utf-8").read()

if "FAKE_UPDATE_DIR" in text:
    print("already present")
else:
    anchor = '        elif path == "/work/download":'
    add = '''        elif path.startswith("/update/"):
            # Over-the-air update files (manifest, binary, signature) from a local dir.
            folder = os.environ.get("FAKE_UPDATE_DIR", "")
            name = path[len("/update/"):]
            if not folder or "/" in name or ".." in name:
                self._send(404, "not found", "text/plain; charset=utf-8")
            else:
                target = os.path.join(folder, name)
                if not os.path.exists(target):
                    self._send(404, "not found", "text/plain; charset=utf-8")
                else:
                    with open(target, "rb") as handle:
                        payload = handle.read()
                    if os.environ.get("FAKE_UPDATE_TAMPER") == "sig" and name.endswith(".sig") \\
                            and payload:
                        payload = bytes([payload[0] ^ 0xFF]) + payload[1:]
                    kind = ("application/json; charset=utf-8" if name.endswith(".json")
                            else "application/octet-stream")
                    self._send(200, payload, kind)
'''
    if anchor not in text:
        raise SystemExit("anchor not found")
    text = text.replace(anchor, add + anchor, 1)
    io.open(PATH, "w", encoding="utf-8").write(text)
    print("fake server: update route added")
