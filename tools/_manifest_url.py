#!/usr/bin/env python3
"""Make the update manifest URL follow BASE_URL in test builds."""
import io

BUILD = "/mnt/d/ProgLang/pocketbook/scripts/build.sh"
UPDATE = "/mnt/d/ProgLang/pocketbook/app/src/update.cpp"

sh = io.open(BUILD, encoding="utf-8").read()
if "AT_UPDATE_MANIFEST_URL" not in sh:
    old = 'DEFS+=("-DATA_BASE_URL=\\"$BASE_URL\\"")'
    new = ('DEFS+=("-DATA_BASE_URL=\\"$BASE_URL\\"")\n'
           '    DEFS+=("-DAT_UPDATE_MANIFEST_URL=\\"$BASE_URL/update/latest.json\\"")')
    if old not in sh:
        raise SystemExit("BASE_URL define not found")
    sh = sh.replace(old, new, 1)
    io.open(BUILD, "w", encoding="utf-8").write(sh)
    print("build.sh: manifest URL follows BASE_URL")

cpp = io.open(UPDATE, encoding="utf-8").read()
old = '''const char *manifestUrl() {
    return "https://github.com/flasheks/author-today-pocketbook/"
           "releases/latest/download/latest.json";
}'''
new = '''const char *manifestUrl() {
#ifdef AT_UPDATE_MANIFEST_URL
    return AT_UPDATE_MANIFEST_URL;  // test builds point at the fake site
#else
    return "https://github.com/flasheks/author-today-pocketbook/"
           "releases/latest/download/latest.json";
#endif
}'''
if old not in cpp:
    raise SystemExit("manifestUrl not found")
cpp = cpp.replace(old, new)
io.open(UPDATE, "w", encoding="utf-8").write(cpp)
print("update.cpp: manifest URL override")
