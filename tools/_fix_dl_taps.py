import os
STUB = "/mnt/d/ProgLang/pocketbook/tests/stub"
CH = {
    "scenario-download.txt": [("touch 1120 650", "touch 1120 605")],
    "scenario-e2e.txt": [("touch 1120 440", "touch 1120 395")],
}
for name, pairs in CH.items():
    path = os.path.join(STUB, name)
    text = open(path, encoding="utf-8").read()
    for old, new in pairs:
        if old not in text:
            print("  not found:", name, old)
            continue
        text = text.replace(old, new)
    open(path, "w", encoding="utf-8").write(text)
    print("patched", name)