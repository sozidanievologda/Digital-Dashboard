# Digital Dashboard

Локальное приложение на Qt 6 / QML для проекта «Цифровой наставник». Загружает пользователей из CRM «МойКласс» в SQLite и показывает дашборд, участников и настройки без браузера и сервера.

![Дашборд](docs/dashboard.png)

## Возможности

- Метрики, выбор активностей и график: накопительно или по месяцам, веб-наборы периодов, произвольный диапазон дат.
- Поиск по ФИО, телефону, email, городу и тегам: слова в любом порядке, инициалы, подсветка.
- Фильтры, сортировка по колонкам, сохранённые представления, настройка видимости и ширины колонок.
- Массовые действия: экспорт выбранных, локальные теги и отметка «в работе». Эти отметки хранятся только локально и не отправляются в CRM.
- Карточка участника с контактами, профилем, кастомными полями, филиалами и привязками Telegram/amoCRM/Битрикс24/Wazzup.
- Теги CRM и комментарии CRM; локальные заметки хранятся отдельно.
- Добавление, редактирование и удаление участников через CRM «Мой Класс» (нужен ключ с правами записи).
- Добавление и удаление тегов CRM прямо в карточке участника.
- Экспорт участников и истории в CSV, тёмная и светлая темы.
- Фоновая синхронизация с CRM, локальная история и статус данных.

## Требования

- Qt 6.8+ с модулями Quick, Quick Controls 2, Network, Sql, Concurrent.
- CMake 3.21+, компилятор с C++20.
- Linux: g++ и Ninja.
- Windows: Visual Studio 2022 x64 и Qt для MSVC 2022 x64.
- Драйвер SQLite для Qt.

## Сборка

Linux:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/digital-dashboard
```

AppImage:

```bash
./packaging/build-appimage.sh
# dist/Digital_Dashboard-1.0.0-x86_64.AppImage
```

Скрипт сам скачивает `linuxdeploy` и Qt-плагин. Для запуска AppImage нужен FUSE 2; на системах без FUSE можно использовать `APPIMAGE_EXTRACT_AND_RUN=1`.

Windows:

```powershell
powershell -ExecutionPolicy Bypass -File .\packaging\build-windows.ps1 -QtDir C:\Qt\6.12.1\msvc2022_64
dist\digital-dashboard.exe
```

## Первый запуск

1. Откройте **Настройки** и укажите API-ключ «МойКласс».
2. При необходимости измените префикс тегов проекта.
3. Нажмите **Сохранить**, затем **Синхронизировать сейчас**.

Настройки и база:

- Linux: `~/.config/DigitalMentor/DigitalDashboard.ini`, `~/.local/share/DigitalMentor/DigitalDashboard/dashboard.db`
- Windows: `%APPDATA%\DigitalMentor\DigitalDashboard.ini`, `%APPDATA%\DigitalMentor\DigitalDashboard\dashboard.db`

API-ключ хранится локально в открытом виде. На Unix файлы создаются с правами только для владельца — это касается и GUI, и MCP-процесса.

Логи приложения:

- Linux: `~/.local/share/DigitalMentor/DigitalDashboard/digital-dashboard.log`
- Windows: `%APPDATA%\DigitalMentor\DigitalDashboard\digital-dashboard.log`
- MCP: `digital-dashboard-mcp.log` в той же директории

Путь можно переопределить переменной `DD_LOG_FILE`. Файл дописывается между запусками и ротируется в `.1` после 5 МБ. В лог попадают сообщения Qt/QML, ошибки открытия БД и запуска интерфейса.

## Документация

- [Руководство пользователя](docs/user-guide.md)
- [Архитектура и структура проекта](docs/architecture.md)

## Горячие клавиши

- `Ctrl+K` — командная палитра: разделы, действия и поиск по всей CRM.
- `Ctrl+F` — поиск участников, `Ctrl+N` — новый участник, `Ctrl+1…3` — разделы, `Ctrl+R`/`F5` — синхронизация.
- `Ctrl+Shift+R` — полная синхронизация с подтверждением.

## CLI

```text
--sync [--full]     синхронизация без GUI
--export-csv FILE   экспорт участников
--search TEXT       открыть поиск
--all-users         искать по всей CRM
--help              справка
```

## MCP-сервер

В сборку входит отдельный `digital-dashboard-mcp` для AI-клиентов, поддерживающих Model Context Protocol. Он работает через stdio, читает локальную SQLite и использует API-ключ из настроек приложения для изменений в CRM.

Пример конфигурации:

```json
{
  "mcpServers": {
    "digital-dashboard": {
      "command": "/path/to/digital-dashboard-mcp"
    }
  }
}
```

На Windows укажите путь к `digital-dashboard-mcp.exe`. Инструменты: поиск и карточка участника, метрики и история, создание/изменение/удаление участников, теги CRM, отметка «в работе», комментарии CRM, локальные заметки и синхронизация.

Особенности работы с CRM:

- `update_participant` сохраняет поля, которые не переданы в аргументах: частичное обновление не очищает телефон, email, город, дату рождения и пол.
- `sync_crm` без API-ключа сразу возвращает ошибку, а не ждёт таймаут.
- Повторные запросы выполняются только для идемпотентных операций. Создание участника и комментария не повторяется после таймаута или ответа 5xx, чтобы не создавать дубликаты.
- Полная синхронизация удаляет локальные заметки, метки и отметки «в работе» для пользователей, которых больше нет в CRM.
- Выбор области поиска через MCP не сохраняется в настройки приложения.

## Тесты

Интеграционные тесты MCP запускают настоящий `digital-dashboard-mcp` против мок-сервера CRM и временной базы SQLite, поэтому не затрагивают реальные данные и настройки:

```bash
cmake --build build
ctest --test-dir build --output-on-failure
```

Либо напрямую:

```bash
python3 tests/test_mcp.py --binary build/digital-dashboard-mcp -v
```

В CI тесты запускаются только на Linux. Windows-джоба собирает и деплоит приложение, но `ctest` там не выполняется.

## Разработка

Структура модулей и QML-компонентов описана в [docs/architecture.md](docs/architecture.md).

Мок CRM для локальной проверки:

```bash
python3 tools/mock_crm.py --port 8899 --users 1205
```

Переменные окружения `DD_*` переопределяют настройки приложения.

## Лицензия

WTFPL Version 2. См. [LICENSE](LICENSE).
