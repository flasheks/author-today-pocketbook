# author.today — разведка API

Всё ниже проверено запросами к живому сайту (без авторизации, где это возможно).
Официального публичного API у сайта нет, поэтому используется та же схема, что у веб-клиента.

## Базовый хост

`https://author.today` — ASP.NET MVC, формы с `__RequestVerificationToken` (antiforgery),
сессия в cookies (`.AspNetCore.Cookies` / `__RequestVerificationToken` и др.).

Полезно: у сайта есть «мобильная версия» — `POST /home/switch-view` (переключает макет).

## Вход

1. `GET /account/login` → HTML с:
   - `input[name=__RequestVerificationToken]` (hidden, обязателен в POST),
   - `input[name=Login]` (email/логин),
   - компонент `input-password` (поле `Password`),
   - `input[name=Code]` — код подтверждения (двухэтапный вход / вход по коду с почты),
   - `input[name=RememberMe]` (hidden, `True`).
2. `POST /account/login` c form-urlencoded:
   `__RequestVerificationToken`, `Login`, `Password`, `RememberMe=True`, при необходимости `Code`.
   Ответ: 302 на исходную страницу (успех) либо 200 с текстом ошибки в `validation-summary`.

**Важно:** возможен сценарий «код на почту» — тогда в приложении нужно запросить код у пользователя.
Долгоживущая сессия достигается за счёт `RememberMe=True` (persistent cookie).

## Моя библиотека

`GET /home/library` — под авторизацией; анониму отдаёт страницу с кнопкой «Войти».
Содержит списки «Купленные», «Подписки», «Отложенные» и т.п. — точную разметку снимаем
после первого реального входа (сохраняем HTML в отладочный лог).

## Скачивание книги

Кнопка «Скачать» на странице произведения ведёт на:

```
GET /work/download?id=<workId>&type=fb2|epub&trial=False&fileName=<slug>-b<workId>&withoutImages=True
```

- `type`: `fb2`, `epub` (есть и другие форматы — pdf для некоторых произведений).
- `trial=False`
- `withoutImages=True` — облегчённый вариант (картинки не включаются, если файл > 50 МБ;
  на странице бывает предупреждение «Скачивание с картинками недоступно…»).
- Доступно зарегистрированным пользователям; для платных произведений — только при наличии
  покупки (в разметке страницы это флаг `isPurchased` / `allowDownloads` у компонента `buy-button`).

Пример метаданных со страницы произведения (`<buy-button params='...'>`, JSON):

```json
{"price":150.0,"workId":675805,"workStatus":"Subscription","workTitle":"...",
 "downloadText":"Скачивать могут только зарегистрированные пользователи",
 "allowDownloads":true,"fB2FileMaxSize":50,"isPurchased":false}
```

## Онлайн-чтение глав

- `GET /reader/<workId>` — читалка, выбирает первую доступную главу.
- `GET /reader/<workId>/<chapterId>` — конкретная глава (HTML).

Пригодится, если позже захотим читать подписочные главы прямо на ридере (парсить HTML → текст).

## Ограничения

- Только личный аккаунт и только тот контент, который уже открыт аккаунту (покупки/бесплатное).
- Обход платного доступа и подписки не делаем.
- Запросы редкие, с кэшем и паузами — не создаём нагрузку.
