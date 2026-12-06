import http.cookiejar, re, urllib.parse, urllib.request
BASE = "https://author.today"
UA = "Mozilla/5.0 (Linux; U; PocketBook Era) AppleWebKit/537.36 (KHTML, like Gecko) AT/1.1"
jar = http.cookiejar.CookieJar(); op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))
op.addheaders = [("User-Agent", UA)]
lines = [l.strip() for l in open("info", encoding="utf-8-sig") if l.strip()]
page = op.open(BASE + "/account/login", timeout=40).read().decode("utf-8", "replace")
token = ""
for tag in re.findall(r"<input[^>]*>", page, re.I):
    if "__RequestVerificationToken" in tag:
        token = re.search(r'value="([^"]+)"', tag).group(1)
data = urllib.parse.urlencode({"__RequestVerificationToken": token, "Login": lines[0], "Password": lines[1], "RememberMe": "True"}).encode()
req = urllib.request.Request(BASE + "/account/login", data=data, method="POST")
req.add_header("Content-Type", "application/x-www-form-urlencoded"); req.add_header("Referer", BASE + "/account/login")
op.open(req, timeout=40).read()
lib = op.open(BASE + "/home/library", timeout=40).read().decode("utf-8", "replace")
work_id = re.findall(r'data-work-id="(\d+)"', lib)[0]
reader = op.open(BASE + "/reader/" + work_id, timeout=40).read().decode("utf-8", "replace")
open("/home/usr/reader-page.html", "w", encoding="utf-8").write(reader)
print("saved /home/usr/reader-page.html", len(reader))
for m in re.finditer(r'<script[^>]*src="([^"]+)"', reader):
    print("script:", m.group(1))