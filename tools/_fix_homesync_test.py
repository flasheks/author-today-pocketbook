import io
p = "/mnt/d/ProgLang/pocketbook/scripts/smoke_homesync.sh"
t = io.open(p, encoding="utf-8").read()
t = t.replace('check "$LOG" "home sync: #2002 ahead on the site" "home sync noticed the site is ahead"',
              'check "$LOG" "home sync: #2001 ahead on the site" "home sync noticed the site is ahead"')
t = t.replace('check "$WORK/app.log" "Другая жизнь Ромы Гончарова 7" "the home card shows the other book"',
              'check "$WORK/app.log" "Наследник уровня ХI" "the home card switched to the site book"\ncheck "$WORK/app.log" "Только онлайн" "the local card was shown before the sync"')
t = t.replace('check "$WORK/server.log" "GET /reader/2002" "the site was asked for the work position"',
              'check "$WORK/server.log" "GET /reader/2001" "the site was asked for the work position"')
io.open(p, "w", encoding="utf-8").write(t)
print("homesync test updated")