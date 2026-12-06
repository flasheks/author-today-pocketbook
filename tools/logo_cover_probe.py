#!/usr/bin/env python3
"""Find the author.today logo image and confirm the library cover markup."""
import http.cookiejar
import re
import urllib.request

BASE = "https://author.today"
UA = ("Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) "
      "AuthorTodayPB/1.0")

jar = http.cookiejar.CookieJar()
op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
op.addheaders = [("User-Agent", UA)]

home = op.open(BASE + "/", timeout=40).read().decode("utf-8", "replace")
print("home bytes:", len(home))
for m in re.finditer(r"<img[^>]*>", home, re.I):
    tag = m.group(0)
    if re.search(r"logo|brand", tag, re.I):
        print("LOGO TAG:", re.sub(r"\s+", " ", tag)[:300])

print("\n--- images that mention author.today or logo ---")
for url in sorted(set(re.findall(r'(?:src|href)="([^"]*(?:logo|author\.today)[^"]*)"', home, re.I)))[:15]:
    print("  ", url)

# login to see the library covers
lines = [l.strip() for l in open("info", encoding="utf-8-sig") if l.strip()]
page = op.open(BASE + "/account/login", timeout=40).read().decode("utf-8", "replace")
token = None
for tag in re.findall(r"<input[^>]*>", page, re.I):
    if "__RequestVerificationToken" in tag:
        token = re.search(r'value="([^"]+)"', tag).group(1)
import urllib.parse
data = urllib.parse.urlencode({"__RequestVerificationToken": token or "", "Login": lines[0],
                               "Password": lines[1], "RememberMe": "True"}).encode()
req = urllib.request.Request(BASE + "/account/login", data=data, method="POST")
req.add_header("Content-Type", "application/x-www-form-urlencoded")
req.add_header("Referer", BASE + "/account/login")
op.open(req, timeout=40).read()
lib = op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
m = re.search(r'data-work-id="(\d+)"', lib)
if m:
    start = m.start()
    card = lib[start:start + 1200]
    print("\n--- library card markup ---")
    print(re.sub(r"\s+", " ", card)[:900])
    img = re.search(r'<img[^>]*class="[^"]*cover-image[^"]*"[^>]*>', card)
    print("\ncover tag:", img.group(0)[:300] if img else "not found")
    src = re.search(r'src="([^"]+)"', img.group(0)) if img else None
    print("cover url:", src.group(1) if src else "none")
