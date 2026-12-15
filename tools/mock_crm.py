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
    {"id": 101, "name": "ФПГ_МБ35 Консультации"},
    {"id": 102, "name": "ФПГ_МБ35 Мастер-класс по ИИ"},
    {"id": 103, "name": "ФПГ_МБ35 Экскурсии"},
]
OTHER_TAGS = [
    {"id": 201, "name": "Важный"},
    {"id": 202, "name": "Новичок"},
]

TAG_CATALOG = {tag["id"]: tag for tag in PROJECT_TAGS + OTHER_TAGS}

CITIES = ["Москва", "Санкт-Петербург", "Казань", "Екатеринбург", "Новосибирск", "Самара"]
FIRST_NAMES = ["Анна", "Мария", "Иван", "Пётр", "Ольга", "Сергей", "Татьяна", "Николай", "Елена", "Виктор"]
LAST_NAMES = ["Иванова", "Петрова", "Смирнов", "Кузнецова", "Попов", "Соколова", "Лебедев", "Козлова", "Новиков", "Морозова"]
MIDDLE_NAMES = ["Ивановна", "Петровна", "Сергеевич", "Алексеевна", "Николаевич", "Викторовна"]


def iso(value: datetime) -> str:
    return value.astimezone(timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z")


def parse_iso(value: str) -> datetime:
    return datetime.fromisoformat(value.replace("Z", "+00:00"))


def apply_user_payload(user: dict, payload: dict) -> None:
    """Applies a create/update payload (see CrmClient::userPayload) to a mock user."""
    for key in ("name", "phone", "email"):
        if key in payload:
            user[key] = payload[key]
    for key in ("clientStateId", "advSourceId"):
        if payload.get(key):
            user[key] = payload[key]

    attributes = {item.get("attributeAlias"): item for item in user.get("attributes", [])}
    for item in payload.get("attributes", []):
        alias = item.get("attributeAlias")
        value = item.get("value", item.get("valueId"))
        attributes[alias] = {"attributeAlias": alias, "value": value}
    user["attributes"] = [item for item in attributes.values() if item.get("value") is not None]
    user["updatedAt"] = iso(datetime.now(timezone.utc))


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
        if getattr(self.server, "quiet", False):
            return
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

    def _read_json(self) -> dict:
        length = int(self.headers.get("Content-Length", "0"))
        try:
            return json.loads(self.rfile.read(length) or b"{}")
        except json.JSONDecodeError:
            return {}

    def do_POST(self) -> None:
        parsed = urlparse(self.path)
        if parsed.path == "/auth/getToken":
            body = self._read_json()
            if body.get("apiKey") != API_KEY:
                self._send(401, {"message": "Неверный API-ключ"})
                return
            now = datetime.now(timezone.utc)
            self._send(200, {
                "accessToken": TOKEN,
                "expiresAt": iso(now + timedelta(hours=1)),
            })
            return

        if not self._authorized():
            return

        body = self._read_json()
        if parsed.path == "/users":
            users = self.server.users
            new_id = max([user["id"] for user in users] or [10_000]) + 1
            user = {
                "id": new_id, "name": "", "phone": "", "email": "",
                "createdAt": iso(datetime.now(timezone.utc)),
                "updatedAt": iso(datetime.now(timezone.utc)),
                "enabled": True, "clientStateId": 1, "advSourceId": 1,
                "createSourceId": 1, "tags": [], "attributes": [],
            }
            apply_user_payload(user, body)
            users.append(user)
            if self.server.fail_next_create_user:
                self.server.fail_next_create_user = False
                self._send(500, {"message": "Mock create failure"})
                return
            self._send(200, user)
            return

        if parsed.path.startswith("/users/") and parsed.path.endswith("/tags"):
            user_id = int(parsed.path.split("/")[2])
            tag_ids = body.get("tags", [])
            user = self._find_user(user_id)
            if not user:
                self._send(404, {"message": "Участник не найден"})
                return
            user["tags"] = [TAG_CATALOG[tag_id] for tag_id in tag_ids if tag_id in TAG_CATALOG]
            user["updatedAt"] = iso(datetime.now(timezone.utc))
            self._send(200, user)
            return

        if parsed.path.startswith("/users/") and "/attribute/" in parsed.path:
            parts = parsed.path.split("/")
            user = self._find_user(int(parts[2]))
            alias = parts[4] if len(parts) > 4 else ""
            if not user:
                self._send(404, {"message": "Участник не найден"})
                return
            user["attributes"] = [item for item in user.get("attributes", [])
                                  if item.get("attributeAlias") != alias]
            user["updatedAt"] = iso(datetime.now(timezone.utc))
            self._send(200, {})
            return

        if parsed.path == "/company/userComments":
            new_id = max([comment["id"] for comment in self.server.user_comments] or [90_000]) + 1
            now = iso(datetime.now(timezone.utc))
            comment = {
                "id": new_id,
                "userId": body.get("userId"),
                "managerId": 500,
                "comment": body.get("comment", ""),
                "showToUser": body.get("showToUser", True),
                "createdAt": now,
                "updatedAt": now,
            }
            self.server.user_comments.append(comment)
            self._send(200, comment)
            return

        if parsed.path.startswith("/company/userComments/"):
            comment_id = int(parsed.path.rsplit("/", 1)[1])
            comment = self._find_comment(comment_id)
            if not comment:
                self._send(404, {"message": "Комментарий не найден"})
                return
            comment["comment"] = body.get("comment", comment["comment"])
            comment["showToUser"] = body.get("showToUser", comment["showToUser"])
            comment["updatedAt"] = iso(datetime.now(timezone.utc))
            self._send(200, comment)
            return

        self._send(404, {"message": "Not found"})

    def do_PATCH(self) -> None:
        if not self._authorized():
            return
        parsed = urlparse(self.path)
        if not parsed.path.startswith("/users/"):
            self._send(404, {"message": "Not found"})
            return
        user = self._find_user(int(parsed.path.split("/")[2]))
        if not user:
            self._send(404, {"message": "Участник не найден"})
            return
        apply_user_payload(user, self._read_json())
        self._send(200, user)

    def do_DELETE(self) -> None:
        if not self._authorized():
            return
        parsed = urlparse(self.path)
        if parsed.path.startswith("/users/"):
            user_id = int(parsed.path.split("/")[2])
            before = len(self.server.users)
            self.server.users = [user for user in self.server.users if user["id"] != user_id]
            if len(self.server.users) == before:
                self._send(404, {"message": "Участник не найден"})
            else:
                self._send(200, {})
            return
        if parsed.path.startswith("/company/userComments/"):
            comment_id = int(parsed.path.rsplit("/", 1)[1])
            before = len(self.server.user_comments)
            self.server.user_comments = [comment for comment in self.server.user_comments
                                         if comment["id"] != comment_id]
            if len(self.server.user_comments) == before:
                self._send(404, {"message": "Комментарий не найден"})
            else:
                self._send(200, {})
            return
        self._send(404, {"message": "Not found"})

    def _find_user(self, user_id: int) -> dict | None:
        for user in self.server.users:
            if user["id"] == user_id:
                return user
        return None

    def _find_comment(self, comment_id: int) -> dict | None:
        for comment in self.server.user_comments:
            if comment["id"] == comment_id:
                return comment
        return None

    def do_GET(self) -> None:
        parsed = urlparse(self.path)
        query = parse_qs(parsed.query, keep_blank_values=True)

        if parsed.path == "/health":
            self._send(200, {"status": "ok"})
            return

        if not self._authorized():
            return

        if parsed.path == "/users":
            if self.server.fail_next_users_get:
                self.server.fail_next_users_get = False
                self._send(500, {"message": "Mock users failure"})
                return
            users = list(self.server.users)
            updated = query.get("updatedAt", [])
            if len(updated) >= 2:
                since = parse_iso(updated[0])
                until = parse_iso(updated[1])
                users = [user for user in users if since <= parse_iso(user["updatedAt"]) <= until]
            self._send_paged(users)

        elif parsed.path.startswith("/users/"):
            user = self._find_user(int(parsed.path.split("/")[2]))
            if user:
                self._send(200, user)
            else:
                self._send(404, {"message": "Участник не найден"})

        elif parsed.path == "/managers":
            self._send_paged(list(self.server.managers))

        elif parsed.path == "/company/userComments":
            user_id = int(query.get("userId", ["0"])[0])
            comments = [comment for comment in self.server.user_comments
                        if not user_id or comment["userId"] == user_id]
            self._send(200, {
                "stats": {"totalItems": len(comments)},
                "userComments": comments,
            })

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

        elif parsed.path == "/company/filials":
            self._send(200, {"items": []})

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


def create_server(host: str = "127.0.0.1", port: int = 0, users: int = 1205,
                  managers: int = 5, quiet: bool = False) -> ThreadingHTTPServer:
    """Builds a mock CRM server. Port 0 picks a free port (used by tests)."""
    now = datetime.now(timezone.utc)
    server = ThreadingHTTPServer((host, port), Handler)
    server.users = make_users(users, now)
    server.managers = [
        {"id": 500 + index, "createdAt": iso(now - timedelta(days=30 + index))}
        for index in range(managers)
    ]
    for index, user in enumerate(server.users):
        if server.managers:
            user["responsibles"] = [server.managers[index % len(server.managers)]["id"]]
    server.user_comments = []
    server.quiet = quiet
    server.fail_next_create_user = False
    server.fail_next_users_get = False
    return server


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8899)
    parser.add_argument("--users", type=int, default=1205)
    parser.add_argument("--managers", type=int, default=5)
    args = parser.parse_args()

    server = create_server(args.host, args.port, args.users, args.managers)
    print(f"Mock CRM: http://{args.host}:{server.server_address[1]}", flush=True)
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
