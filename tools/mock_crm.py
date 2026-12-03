#!/usr/bin/env python3
"""Local mock of the MoyKlass CRM API for manual testing."""

from __future__ import annotations

import argparse
import json
import sys
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

TOKEN = "mock-token"
API_KEY = "test"

PROJECT_TAGS = [
    {"id": 101, "name": "ФПГ_ЦН Консультации"},
    {"id": 102, "name": "ФПГ_ЦН Мастер-класс по ИИ"},
    {"id": 103, "name": "ФПГ_ЦН Экскурсии"},
]
OTHER_TAGS = [
    {"id": 201, "name": "Важный"},
    {"id": 202, "name": "Новичок"},
]

CITIES = ["Москва", "Санкт-Петербург", "Казань", "Екатеринбург", "Новосибирск", "Самара"]
FIRST_NAMES = ["Анна", "Мария", "Иван", "Пётр", "Ольга", "Сергей", "Татьяна", "Николай", "Елена", "Виктор"]
LAST_NAMES = ["Иванова", "Петрова", "Смирнов", "Кузнецова", "Попов", "Соколова", "Лебедев", "Козлова", "Новиков", "Морозова"]
MIDDLE_NAMES = ["Ивановна", "Петровна", "Сергеевич", "Алексеевна", "Николаевич", "Викторовна"]


def iso(value: datetime) -> str:
    return value.astimezone(timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z")


def parse_iso(value: str) -> datetime:
    return datetime.fromisoformat(value.replace("Z", "+00:00"))


def make_users(count: int, now: datetime) -> list[dict]:
    users: list[dict] = []
    base = datetime(2025, 2, 1, 9, 0, tzinfo=timezone.utc)

    for index in range(count):
        user_id = 10_000 + index
        tags: list[dict] = []
        if index % 3 != 0:
            tags.append(PROJECT_TAGS[0])
        if index % 4 == 0:
            tags.append(PROJECT_TAGS[1])
        if index % 9 == 0:
            tags.append(PROJECT_TAGS[2])
        if index % 7 == 0:
            tags.append(OTHER_TAGS[0])
        if index % 11 == 0:
            tags.append(OTHER_TAGS[1])

        created = base + timedelta(days=(index * 13) % 640, hours=index % 12)
        updated = now - timedelta(hours=index % 240)
        if index % 97 == 0:
            updated = now - timedelta(minutes=5)

        user = {
            "id": user_id,
            "name": f"{LAST_NAMES[index % len(LAST_NAMES)]} "
                    f"{FIRST_NAMES[(index * 3) % len(FIRST_NAMES)]} "
                    f"{MIDDLE_NAMES[index % len(MIDDLE_NAMES)]}",
            "phone": f"+7900{index:07d}"[-12:],
            "email": f"user{user_id}@example.org" if index % 5 == 0 else "",
            "createdAt": iso(created),
            "updatedAt": iso(updated),
            "enabled": index % 13 != 0,
            "clientStateId": 1 if index % 4 else 2,
            "advSourceId": 1 + index % 3,
            "createSourceId": 1 + index % 2,
            "tags": tags,
            "attributes": [
                {"attributeAlias": "city", "value": CITIES[index % len(CITIES)]},
                {"attributeAlias": "birthday", "value": f"{1940 + index % 60:04d}-{(index % 12) + 1:02d}-{(index % 28) + 1:02d}"},
                {"attributeAlias": "sex", "value": 1 if index % 2 else 2},
            ],
        }
        users.append(user)
    return users


class Handler(BaseHTTPRequestHandler):
    server_version = "MockMoyKlass/1.0"

    def log_message(self, fmt: str, *args) -> None:
        sys.stderr.write("[mock] " + fmt % args + "\n")

    def _send(self, status: int, payload) -> None:
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _authorized(self) -> bool:
        if self.headers.get("x-access-token") != TOKEN:
            self._send(401, {"message": "Недействительный токен"})
            return False
        return True

    def do_POST(self) -> None:
        parsed = urlparse(self.path)
        if parsed.path != "/auth/getToken":
            self._send(404, {"message": "Not found"})
            return

        length = int(self.headers.get("Content-Length", "0"))
        try:
            body = json.loads(self.rfile.read(length) or b"{}")
        except json.JSONDecodeError:
            self._send(400, {"message": "Некорректный JSON"})
            return

        if body.get("apiKey") != API_KEY:
            self._send(401, {"message": "Неверный API-ключ"})
            return

        now = datetime.now(timezone.utc)
        self._send(200, {
            "accessToken": TOKEN,
            "expiresAt": iso(now + timedelta(hours=1)),
        })

    def do_GET(self) -> None:
        parsed = urlparse(self.path)
        query = parse_qs(parsed.query, keep_blank_values=True)

        if parsed.path == "/health":
            self._send(200, {"status": "ok"})
            return

        if not self._authorized():
            return

        if parsed.path == "/users":
            users = list(self.server.users)
            updated = query.get("updatedAt", [])
            if len(updated) >= 2:
                since = parse_iso(updated[0])
                until = parse_iso(updated[1])
                users = [user for user in users if since <= parse_iso(user["updatedAt"]) <= until]
            self._send_paged(users)

        elif parsed.path == "/managers":
            self._send_paged(list(self.server.managers))

        elif parsed.path == "/company/clientStatuses":
            self._send(200, [{"id": 1, "name": "Активный"}, {"id": 2, "name": "Завершил"}])

        elif parsed.path == "/company/advSources":
            self._send(200, [
                {"id": 1, "name": "Сайт"},
                {"id": 2, "name": "Социальные сети"},
                {"id": 3, "name": "Рекомендация"},
            ])

        elif parsed.path == "/company/createSources":
            self._send(200, [{"id": 1, "name": "CRM"}, {"id": 2, "name": "Импорт"}])

        else:
            self._send(404, {"message": "Not found"})

    def _send_paged(self, items: list[dict]) -> None:
        query = parse_qs(urlparse(self.path).query)
        limit = min(int(query.get("limit", ["500"])[0]), 500)
        offset = int(query.get("offset", ["0"])[0])
        page = items[offset:offset + limit]
        key = "users" if "users" in self.path else "managers"
        self._send(200, {
            "stats": {"totalItems": len(items)},
            key: page,
        })


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8899)
    parser.add_argument("--users", type=int, default=1205)
    parser.add_argument("--managers", type=int, default=5)
    args = parser.parse_args()

    now = datetime.now(timezone.utc)
    server = ThreadingHTTPServer((args.host, args.port), Handler)
    server.users = make_users(args.users, now)
    server.managers = [
        {"id": 500 + index, "createdAt": iso(now - timedelta(days=30 + index))}
        for index in range(args.managers)
    ]

    print(f"Mock CRM: http://{args.host}:{args.port}", flush=True)
    print(f"API key: {API_KEY}, users: {args.users}, managers: {args.managers}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
