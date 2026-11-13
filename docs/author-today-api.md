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
   - поле `Login` (e-mail/логин),
   - компонент `input-password` (поле `Password`),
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
- `isSuccessful: true` → сессия установлена, cookie остаётся надолго благодаря `RememberMe`.

Приложение сначала смотрит на JSON, и только если разметка вдруг вернётся к старой
(HTML + редирект) — проверяет сессию по странице `/home/library`.

## Признак авторизации на странице

У анонима `/home/library` отдаёт страницу **без** книг и **без** `showLoginModal`
(в 2026-11 там 0 ссылок `/work/`), поэтому «вошёл/не вошёл» определяется так:

- есть `/account/logout` → вошёл;
- есть хотя бы одна распознанная книга (`/work/<id>`) → вошёл;
- есть `href="/account/login"` или `showLoginModal` → не вошёл.

## Две вёрстки одного и того же

Сайт отдаёт то десктопный, то мобильный вариант (у нас — примерно 50/50 при свежих
cookies). Парсер поддерживает оба:

| | десктоп | мобильная |
| --- | --- | --- |
| карточка | `.bookcard` | `.workcard` |
| заголовок | `<a href="/work/ID">Название</a>` внутри `.bookcard-title` | `<div class="workcard-title">Название</div>` (вне ссылки) |
| авторы | ссылки `/u/<login>/works` в `.bookcard-authors` | текст в `.workcard-authors` |
| обложка | `<a class="book-cover-content" href="/work/ID">` + бейдж «Эксклюзив» | `<a class="work-cover-content">` + `<img alt="Обложка Название">` |

Правила разбора: окно карточки = от первой ссылки на произведение до первой ссылки
следующего; заголовок — `workcard-title` → `bookcard-title` → самый длинный текст якоря →
`alt="Обложка …"`; авторы — `*-authors` → иначе ссылки `/u/…`.

## Разметка карточки книги (десктоп)

```html
<div class="bookcard">
  <div class="bookcard-content">
    <div class="book-cover">
      <a data-pjax href="/work/682610" class="book-cover-content ">
        <noindex><div class="ribbon"><span>Эксклюзив</span></div></noindex>
        <div class="cover-image"><img data-src="…" alt="Обложка"/></div>
      </a>
    </div>
  </div>
  <div class="bookcard-footer">
    <div class="bookcard-title"><noindex><a href="/work/682610">Наследник $$$ уровня ХI</a></noindex></div>
    <div class="bookcard-authors"><noindex><a href="/u/aesler/works">Андрей Еслер</a>,
      <a href="/u/siriusdrejk/works">Сириус Дрейк</a></noindex></div>
  </div>
</div>
```

Из этого следуют правила парсера:

- одна книга = несколько ссылок `/work/<id>`: обложка несёт только бейдж («Эксклюзив»),
  заголовок — во втором якоре. Поэтому берём **самый длинный текст** среди якорей одного id.
- авторы — ссылки `/u/<login>/works` сразу после заголовка, до следующей книги
  (`href="/work/`), максимум 3, склеиваем через `, `.

## Скачивание книги

Кнопка «Скачать» на странице произведения ведёт на:

```
GET /work/download?id=<workId>&type=fb2|epub&trial=False&fileName=<slug>-b<workId>&withoutImages=True
```

- `type`: `fb2`, `epub` (для части произведений — pdf).
- `withoutImages=True` — облегчённый вариант (картинки не включаются; на странице бывает
  предупреждение «Скачивание с картинками недоступно, так как размер файла превышает 50 мб»).
- Доступно зарегистрированным пользователям; для платных произведений — только при покупке.
- Для анонима/без доступа возвращается **HTML-страница** (логин или ошибка), а не файл —
  приложение это распознаёт по первым байтам и по `Content-Type`.
- Метаданные на странице произведения (`<buy-button params='…'>`, JSON):
  `{"price":150.0,"workStatus":"Subscription","allowDownloads":true,"isPurchased":false,…}`

## Онлайн-чтение глав

- `GET /reader/<workId>`, `GET /reader/<workId>/<chapterId>` — HTML главы.
  Пригодится, если позже делать читалку подписочных глав на ридере.

## Ограничения

- Только личный аккаунт и только тот контент, который уже открыт аккаунту.
- Обход платного доступа и подписки не делаем.
- Запросы редкие, с кэшем и паузами — не создаём нагрузку.
