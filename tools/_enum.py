import re
text = open("/mnt/d/ProgLang/pocketbook/app/src/main.cpp", encoding="utf-8").read()
body = text.split("enum Action {", 1)[1].split("};", 1)[0]
value = 0
for line in body.splitlines():
    line = line.strip().rstrip(",")
    if not line or line.startswith("//"):
        continue
    m = re.match(r"(A_[A-Z_0-9]+)\s*(?:=\s*(\d+))?", line)
    if not m:
        continue
    if m.group(2) is not None:
        value = int(m.group(2))
    print(value, m.group(1))
    value += 1