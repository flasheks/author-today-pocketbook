# author.today — разведка API

Всё ниже проверено запросами к живому сайту (без авторизации, где это возможно) и
автоматическими прогонами `scripts/test_host.sh`.

Официального публичного API у сайта нет, поэтому используется та же схема, что у
веб-клиента и мобильного приложения.

## Базовый хост

`https://author.today` — ASP.NET MVC, формы с `__RequestVerificationToken` (antiforgery),
сессия в cookies. Есть две «морды»: обычная и мобильная (`POST /home/switch-view`).

## Вход — важное: endpoint отвечает JSON, а не редиректом

1. `GET /account/login` → HTML с:
   - `input[name=__RequestVerificationToken]` (hidden, обязателен в POST),
   - поле логина (см. ниже про регистр),
   - компонент `input-password` / `mobile-input-password` (поле `Password`),
   - `input[name=Code]` — код подтверждения (двухэтапный вход / код на почту),
   - `input[name=RememberMe]` (hidden, `True`).
2. `POST /account/login`, `application/x-www-form-urlencoded`:
   `__RequestVerificationToken`, `Login`, `Password`, `RememberMe=True`, при необходимости `Code`.

Ответ — **JSON** (проверено 2026-11, `Content-Type: application/json`):

```json
{
  "isSuccessful": false,
  "isWarning": false,
  "messages": ["Неверный логин или пароль."],
  "data": null
}
```

- `isSuccessful: false` → показываем `messages[0]` как есть.
- `isSuccessful: true` → `data.redirectUrl` (обычно `/`), сессия установлена, cookie остаётся
  надолго благодаря `RememberMe`.

### Регистр имени поля и «новое устройство»

Сайт отдаёт две вёрстки формы: на десктопе поле называется `Login`, в мобильной — `login`
(строчными), пароль в обеих — `Password`. Браузер отправляет форму как `multipart/form-data`
(`new FormData(form)`) и дублирует токен в заголовке `RequestVerificationToken`; наш POST
делается обычным `application/x-www-form-urlencoded` с полями `Login`/`Password` и работает —
проверено входом в реальный аккаунт (2026-11).

Для нового устройства сайт может не пустить сразу: по коду его view-model
(`validatedViewModel.submit` → `onSubmitSucess`) ответ приходит с `isSuccessful: true`, но
`data.confirmEmailEnabled: true` (код на почту) или `data.twoFactorEnabled: true`
(двухфакторка). Сессия в этот момент ещё не создана — нужен повторный POST с тем же токеном
и полем `Code`. Эти флаги проверяются по коду сайта; в проверенном аккаунте их не было.

## Признак авторизации на странице

`/home/library` для вошедшего отвечает **302 → `/u/<id>/library`** (личная библиотека).
Аноним получает HTTP 200 с публичной страницей «Собери свою личную библиотеку»: 0 карточек,
нет ссылки на выход и нет `href="/account/login"` (кнопки «Войти» — без ссылки).

Поэтому «вошёл/не вошёл» определяется так:

- есть `/account/logout` (десктопное меню) → вошёл;
- есть `app.logOff()` (мобильное меню выходит через JS, ссылки нет) → вошёл;
- распознана хотя бы одна книга (`data-work-id`, `id="work-<id>"` или `/work/<id>`) → вошёл;
- итоговый URL после редиректов содержит `/u/` и `/library` → вошёл (пустая библиотека);
- иначе — нет.

Имя пользователя берётся из `<title>`: мобильная — `Моя библиотека / Имя Фамилия`,
десктопная — `Имя Фамилия @id<цифры> - Библиотека`.

## Карточки книг: три вида разметки

Сайт отдаёт то десктопную, то мобильную вёрстку, причём у библиотеки своя, без ссылок:

| | главная / старые страницы | библиотека, десктоп | библиотека, мобильная |
| --- | --- | --- | --- |
| контейнер | `.bookcard` | `.bookcard#work-<id>` | `.workcard[data-work-id]` |
| id | `href="/work/<id>"` | `id="work-<id>"`, `href="/work/<id>"` | `data-work-id="<id>"` |
| заголовок | `.bookcard-title` → самый длинный якорь → `alt="Обложка …"` | `<h4 class="bookcard-title"><a href="/work/id">Название</a></h4>` | `<div class="workcard-title">Название</div>` |
| авторы | ссылки `/u/<login>/works` | `<h5 class="bookcard-authors">` со ссылками | `<div class="workcard-authors">` текстом |

Ключевое: в мобильной библиотеке **нет ни одной ссылки `/work/`** — id есть только в
`data-work-id`, поэтому парсер, который искал `href="/work/…"`, находил ноль книг и приложение
писало «Нужно войти в аккаунт author.today» (так и было до 2026-11). Теперь парсер собирает
id из всех трёх мест, сортирует карточки по позиции в HTML и берёт текст элемента по имени
тега (`div`, `h4`, `h5`), а не по первому `</div>`.

## Разметка карточки книги (десктоп)

```html
<div class="bookcard" id="work-682610" data-work='{"id":682610,"state":"reading",…}'>
  <div class="bookcard-content"><div class="book-cover">
    <a data-pjax href="/work/682610" class="book-cover-content-overlay"></a>
  </div></div>
  <div class="bookcard-footer">
    <h4 class="bookcard-title"><a href="/work/682610">Наследник уровня ХI</a></h4>
    <h5 class="bookcard-authors"><a href="/u/aesler/works">Андрей Еслер</a>,
      <a href="/u/siriusdrejk/works">Сириус Дрейк</a></h5>
  </div>
</div>
```

## Скачивание книги

Кнопка «Скачать» на странице произведения ведёт на:

```
GET /work/download?id=<workId>&type=fb2|epub&trial=False&fileName=<slug>-b<workId>&withoutImages=True
```

- `type`: `fb2`, `epub` (у части произведений — ещё `mobi`/`pdf`).
- Сайт отвечает `Content-Type: application/force-download`, а тело — **ZIP с `.fb2` внутри**
  (`fb2.zip`), даже при `type=fb2`. Приложение сохраняет файл с расширением `.fb2.zip`
  (имя берёт из `Content-Disposition`), PocketBook такие файлы открывает штатно.
- `withoutImages=True` — облегчённый вариант: сайт отдаёт его по-прежнему (72 КБ против
  400 КБ с картинками), картинки в книге при этом не скачиваются. Кнопка на сайте теперь
  ведёт на `withoutImages=False`.
- Доступно зарегистрированным пользователям; для платных произведений — только при покупке.
- Без сессии — **302 на `/Account/Login?ReturnUrl=%2Fwork%2Fdownload…`**; приложение ходит
  с `CURLOPT_FOLLOWLOCATION`, поэтому получает HTML страницы входа и показывает «Сайт требует
  повторный вход».
- Ссылок `/work/download…` на странице произведения может **не быть вовсе** (автор отключил
  скачивание). Тогда запрос всё равно отвечает **HTTP 200 с пустым телом** и без
  `Content-Type`: это не ошибка транспорта, но и не книга — приложение сначала проверяет
  пустоту и только потом ругается.
- Метаданные на странице произведения (`<buy-button params='…'>`, JSON):
  `{"price":189.0,"workStatus":"Sales","allowDownloads":false,"isPurchased":true,…}` —
  по `allowDownloads`/`isPurchased` приложение объясняет отказ («скачивание отключил автор»
  или «книга не куплена»), вместо «сайт вернул пустой файл».

## Онлайн-чтение глав (встроенная читалка)

Сайт читает книги в браузере, но приложению хватает двух запросов.

1. `GET /reader/<workId>` — HTML-оболочка читалки. В ней:
   - `app.setOptions({ …, userId: 192725, … })` — числовой id, нужен для ключа;
   - JS-объект с оглавлением:

     ```js
     { workId: 615782, workTitle: "Хроники Тириса. Книга 5", workForm: "Novel",
       authorName: 'Василий Маханенко', protection: true, chapterId: 6080083,
       chapters: [ {"textLength":27107,"id":5879753,"title":"Глава 1",
                    "publishTime":null,"autoPublishTime":null}, … ],
       chapterProgress: 67.142857142857139,
       sessionId: "5615f858-9c52-4eb7-ad66-02cc7dce6860" }
     ```

   `chapterId` — глава, на которой пользователь остановился, `chapterProgress` — процент
   внутри неё (0..100), `sessionId` нужен для отчёта о позиции. Это и есть «точное
   место», которое сайт предлагает при открытии книги.

2. `GET /reader/<workId>/chapter?id=<chapterId>` — JSON и заголовок
   `Reader-Secret: <32 символа>`:

   ```json
   {"isSuccessful": true, "isWarning": false, "messages": null,
    "data": {"text": "\u000fH\u0016CA@^\u0007_…", "warningNeuralNetworks": false}}
   ```

   Текст зашифрован XOR-ом по **кодам символов UTF-16**, как это делает JS сайта:

   ```js
   key = secret.split("").reverse().join("") + "@_@" + userId;
   text = data.text.charCodeAt(i) ^ key.charCodeAt(i % key.length);
   ```

   Приложение считает так же — по единицам UTF-16 (не по байтам UTF-8), иначе
   ломается многобайтовый текст. Расшифрованное — HTML главы (`<p>` с inline-стилями,
   `<em>`, `<br>`, иногда `<img>`); картинки не показываем, блоки превращаем в абзацы.

   Отказ приходит как `"isSuccessful": false` и код в `messages`:
   `Unauthorized` (нужен вход), `Paid` (книга не открыта аккаунту), `Suspended`
   (доступ приостановлен), `Unadulted` (нужен 18+). Приложение переводит их в текст
   для пользователя.

Текст главы кэшируется в `system/author.today/chapters/<workId>-<chapterId>.txt`,
поэтому уже прочитанная глава открывается без сети; позиция — в `reading.tsv`.

Важно: `/reader/<workId>` отдаёт оглавление только когда аккаунту действительно
можно читать книгу. Для купленной книги с отключённым скачиванием это работает —
именно этот случай и стал поводом сделать читалку.

### Отчёт о позиции чтения

Сайт запоминает место так: `POST https://author.today/st/v1/reader/update-progress?` с
параметрами в строке запроса (тело не нужно):

| параметр | значение |
| --- | --- |
| `wId` | id произведения |
| `cId` | id главы |
| `cp` | процент внутри главы, 0..100 |
| `wp` | процент по всей книге, 0..100 |
| `sId` | `sessionId` со страницы читалки |
| `aa` | `false` (браузер шлёт `isAuthenticated && !libraryId`) |

Проверено на живом сайте: запрос принимается (`isSuccessful: true`). Приложение
отправляет его при смене главы и при выходе из читалки — листание страниц не должно
ждать сеть. Если ответ не пришёл, позиция всё равно сохранена локально.

## Ограничения

- Только личный аккаунт и только тот контент, который уже открыт аккаунту.
- Обход платного доступа и подписки не делаем.
- Запросы редкие, с кэшем и паузами — не создаём нагрузку.
