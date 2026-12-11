#!/usr/bin/env python3
"""Integration tests for the digital-dashboard MCP server.

The tests drive the real `digital-dashboard-mcp` binary over newline-delimited
JSON-RPC against an in-process mock CRM (tools/mock_crm.py) and a temporary
SQLite database, so they never touch real CRM data or the user settings.

Usage:
    python3 tests/test_mcp.py [--binary build/digital-dashboard-mcp] [-v]
"""

from __future__ import annotations

import argparse
import json
import os
import queue
import re
import shutil
import sqlite3
import stat
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import mock_crm  # noqa: E402


class McpSession:
    """Minimal stdio client for digital-dashboard-mcp."""

    def __init__(self, binary: Path, base_url: str, db_path: Path, config_dir: Path,
                 api_key: str | None = "test"):
        env = os.environ.copy()
        env.update({
            "DD_AUTH_URL": f"{base_url}/auth/getToken",
            "DD_USERS_URL": f"{base_url}/users",
            "DD_MANAGERS_URL": f"{base_url}/managers",
            "DD_COMPANY_API": f"{base_url}/company",
            "DD_DATABASE_PATH": str(db_path),
            "XDG_CONFIG_HOME": str(config_dir),
            "HOME": str(config_dir),
            "APPDATA": str(config_dir),
            "LOCALAPPDATA": str(config_dir),
        })
        if api_key is None:
            env.pop("DD_API_KEY", None)
        else:
            env["DD_API_KEY"] = api_key
        self.config_dir = config_dir
        self.proc = subprocess.Popen(
            [str(binary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, env=env, text=True, bufsize=1)
        self._lines: queue.Queue[str] = queue.Queue()
        self._next_id = 0
        self._closed = False
        self._reader = threading.Thread(target=self._pump, daemon=True)
        self._reader.start()

    def _pump(self) -> None:
        for line in self.proc.stdout:
            self._lines.put(line)

    def send(self, method: str, params: dict | None = None, request_id=None) -> None:
        message = {"jsonrpc": "2.0", "method": method}
        if request_id is not None:
            message["id"] = request_id
        if params is not None:
            message["params"] = params
        self.send_raw(json.dumps(message, ensure_ascii=False))

    def send_raw(self, line: str) -> None:
        assert not self._closed, "session is closed"
        self.proc.stdin.write(line.rstrip("\n") + "\n")
        self.proc.stdin.flush()

    def read(self, timeout: float = 30.0) -> dict:
        try:
            line = self._lines.get(timeout=timeout)
        except queue.Empty as error:
            raise AssertionError(
                f"MCP server did not answer within {timeout}s; stderr:\n{self.stderr()}") from error
        return json.loads(line)

    def wait_silence(self, timeout: float = 0.4) -> None:
        try:
            extra = self._lines.get(timeout=timeout)
        except queue.Empty:
            return
        raise AssertionError(f"unexpected MCP response: {extra.strip()}")

    def rpc(self, method: str, params: dict | None = None, timeout: float = 30.0) -> dict:
        self._next_id += 1
        request_id = self._next_id
        self.send(method, params, request_id)
        response = self.read(timeout)
        assert response.get("id") == request_id, f"unexpected response id: {response}"
        return response

    def tool(self, name: str, arguments: dict | None = None, timeout: float = 30.0):
        response = self.rpc("tools/call", {"name": name, "arguments": arguments or {}}, timeout)
        assert "error" not in response, f"JSON-RPC error for {name}: {response}"
        result = response["result"]
        payload = json.loads(result["content"][0]["text"])
        return bool(result.get("isError")), payload

    def stderr(self) -> str:
        try:
            self.proc.kill()
        except Exception:
            pass
        try:
            return self.proc.stderr.read()
        except Exception:
            return ""

    def close(self) -> None:
        if self._closed:
            return
        self._closed = True
        try:
            self.proc.stdin.close()
        except Exception:
            pass
        try:
            self.proc.wait(timeout=10)
        except Exception:
            self.proc.kill()
            self.proc.wait(timeout=5)
        self._reader.join(timeout=5)
        for stream in (self.proc.stdout, self.proc.stderr):
            try:
                stream.close()
            except Exception:
                pass


class McpIntegrationTest(unittest.TestCase):
    binary: Path = Path()
    tmpdir: str = ""
    mock_server = None
    mock_thread: threading.Thread | None = None
    session: McpSession
    participant_id: int = 0
    mock_users: int = 40
    db_path: Path = Path()
    created_name = "Тестов Тест Тестович"

    @classmethod
    def setUpClass(cls) -> None:
        if not cls.binary.exists():
            raise RuntimeError(
                f"MCP binary not found: {cls.binary}. Build it first or pass --binary.")
        cls.tmpdir = tempfile.mkdtemp(prefix="dd-mcp-test-")
        cls.mock_server = mock_crm.create_server(users=cls.mock_users, quiet=True)
        cls.mock_thread = threading.Thread(target=cls.mock_server.serve_forever, daemon=True)
        cls.mock_thread.start()
        base_url = f"http://127.0.0.1:{cls.mock_server.server_address[1]}"
        cls.db_path = Path(cls.tmpdir) / "shared.db"
        cls.session = McpSession(cls.binary, base_url, cls.db_path,
                                 Path(cls.tmpdir) / "config-shared")
        response = cls.session.rpc("initialize", {
            "protocolVersion": "2025-06-18",
            "capabilities": {},
            "clientInfo": {"name": "integration-test", "version": "1.0"},
        })
        assert response["result"]["serverInfo"]["name"] == "digital-dashboard"
        cls.session.send("notifications/initialized")
        failed, payload = cls.session.tool("sync_crm", {"force_full": True}, timeout=120)
        if failed:
            raise RuntimeError(f"initial sync failed: {payload}")

    @classmethod
    def tearDownClass(cls) -> None:
        if getattr(cls, "session", None):
            cls.session.close()
        if cls.mock_server:
            cls.mock_server.shutdown()
            cls.mock_server.server_close()
        if getattr(cls, "mock_thread", None):
            cls.mock_thread.join(timeout=5)
        shutil.rmtree(cls.tmpdir, ignore_errors=True)

    # --- protocol -------------------------------------------------------

    def test_01_initialize_negotiates_protocol_version(self) -> None:
        response = self.session.rpc("initialize", {
            "protocolVersion": "2099-01-01", "capabilities": {},
            "clientInfo": {"name": "test", "version": "1"}})
        self.assertEqual(response["result"]["protocolVersion"], "2025-06-18")
        self.assertIn("tools", response["result"]["capabilities"])

        response = self.session.rpc("initialize", {
            "protocolVersion": "2024-11-05", "capabilities": {},
            "clientInfo": {"name": "test", "version": "1"}})
        self.assertEqual(response["result"]["protocolVersion"], "2024-11-05")

    def test_02_notifications_get_no_response(self) -> None:
        self.session.send("notifications/cancelled", {"requestId": 123})
        self.session.send("notifications/unknown")
        response = self.session.rpc("ping")
        self.assertEqual(response["result"], {})
        self.session.wait_silence()

    def test_03_tools_list_schema(self) -> None:
        response = self.session.rpc("tools/list")
        tools = {tool["name"]: tool for tool in response["result"]["tools"]}

        expected = {
            "search_participants", "get_participant", "get_dashboard", "list_crm_tags",
            "list_activity_tags", "get_history", "create_participant", "update_participant",
            "delete_participant", "set_participant_crm_tags", "set_participant_in_work",
            "add_participant_comment", "update_participant_comment",
            "delete_participant_comment", "list_participant_comments",
            "add_local_note", "update_local_note", "delete_local_note", "sync_crm",
        }
        self.assertEqual(set(tools), expected)

        filters = tools["search_participants"]["inputSchema"]["properties"]["filters"]
        self.assertEqual(filters["type"], "object")
        self.assertIn("male", filters["properties"]["sex"]["enum"])
        self.assertIn("65+", filters["properties"]["age"]["enum"])
        self.assertIn("tag_ids", tools["set_participant_crm_tags"]["inputSchema"]["required"])

    def test_04_rpc_errors(self) -> None:
        response = self.session.rpc("nope/method")
        self.assertEqual(response["error"]["code"], -32601)

        self.session.send_raw("{not json")
        response = self.session.read()
        self.assertEqual(response["error"]["code"], -32700)
        self.assertIsNone(response["id"])

    # --- read paths -----------------------------------------------------

    def test_05_sync_and_dashboard(self) -> None:
        failed, payload = self.session.tool("sync_crm", {}, timeout=120)
        self.assertFalse(failed, payload)
        self.assertTrue(payload["ok"])

        failed, dashboard = self.session.tool("get_dashboard")
        self.assertFalse(failed, dashboard)
        self.assertEqual(dashboard["total_users"], 40)
        self.assertEqual(dashboard["volunteers"], 5)
        self.assertEqual(dashboard["data_status"], "live")
        self.assertTrue(dashboard["api_key_configured"])

    def test_06_search_limit(self) -> None:
        failed, payload = self.session.tool("search_participants",
                                            {"all_users": True, "limit": 3})
        self.assertFalse(failed, payload)
        self.assertEqual(payload["returned"], 3)
        self.assertEqual(payload["total"], 40)

        _, payload = self.session.tool("search_participants",
                                       {"all_users": True, "limit": -5})
        self.assertEqual(payload["returned"], 1)

        _, payload = self.session.tool("search_participants",
                                       {"all_users": True, "limit": 500})
        self.assertEqual(payload["returned"], 40)

        _, payload = self.session.tool("search_participants",
                                       {"all_users": True, "limit": "abc"})
        self.assertEqual(payload["returned"], 40)

    def test_07_search_query(self) -> None:
        failed, payload = self.session.tool("search_participants",
                                            {"all_users": True, "query": "Иванова",
                                             "limit": 10})
        self.assertFalse(failed, payload)
        self.assertEqual(payload["total"], 4)
        self.assertTrue(payload["participants"])
        self.assertTrue(all("Иванова" in row["name"] for row in payload["participants"]))

    def test_08_filters_with_valid_tokens(self) -> None:
        cases = [
            ({"sex": "male"}, 20),
            ({"age": "65+"}, 22),
            ({"status": "Активный"}, 30),
            ({"city": "Москва"}, 7),
            ({"contacts": "no"}, 0),
            ({"notes": "yes"}, 0),
            ({"work": "yes"}, 0),
            ({"created": "30"}, 0),
        ]
        for filters, expected in cases:
            with self.subTest(filters=filters):
                failed, payload = self.session.tool(
                    "search_participants",
                    {"all_users": True, "filters": filters, "limit": 5})
                self.assertFalse(failed, payload)
                self.assertEqual(payload["total"], expected)

        _, payload = self.session.tool("search_participants",
                                       {"all_users": True, "filters": {"sex": "male"}})
        self.assertTrue(all(row["sex"] == "Мужской" for row in payload["participants"]))

    def test_09_filters_reject_unknown_tokens(self) -> None:
        invalid = [
            {"sex": "Мужской"},
            {"age": "99"},
            {"contacts": "maybe"},
            {"notes": "true"},
            {"work": "да"},
            {"created": "abc"},
        ]
        for filters in invalid:
            with self.subTest(filters=filters):
                failed, payload = self.session.tool(
                    "search_participants", {"all_users": True, "filters": filters})
                self.assertTrue(failed, payload)
                self.assertIn("filters.", payload["error"])

        # Tokens are case-insensitive and normalized before hitting the controller.
        failed, payload = self.session.tool(
            "search_participants", {"all_users": True, "filters": {"sex": "MALE"}})
        self.assertFalse(failed, payload)
        self.assertEqual(payload["total"], 20)

    def test_10_get_participant(self) -> None:
        failed, detail = self.session.tool("get_participant", {"id": 10000})
        self.assertFalse(failed, detail)
        self.assertEqual(detail["id"], 10000)
        self.assertEqual(detail["name"], "Иванова Анна Ивановна")
        self.assertEqual(detail["city"], "Москва")
        self.assertEqual(detail["sex"], "Женский")
        self.assertIsInstance(detail["tags"], list)

        failed, payload = self.session.tool("get_participant", {})
        self.assertTrue(failed)
        self.assertIn("id", payload["error"])

        failed, payload = self.session.tool("get_participant", {"id": 999999})
        self.assertTrue(failed)
        self.assertIn("не найден", payload["error"].lower())

    def test_11_tag_listings(self) -> None:
        failed, payload = self.session.tool("list_crm_tags")
        self.assertFalse(failed, payload)
        tags = {tag["id"]: tag for tag in payload["tags"]}
        self.assertTrue(tags[101]["project"])
        self.assertFalse(tags[201]["project"])

        failed, payload = self.session.tool("list_activity_tags")
        self.assertFalse(failed, payload)
        self.assertEqual(len(payload["tags"]), 3)

    def test_12_history(self) -> None:
        failed, payload = self.session.tool("get_history", {"period": "30d", "group": "day"})
        self.assertFalse(failed, payload)
        self.assertEqual(payload["period"], "30d")
        self.assertEqual(payload["group"], "day")
        self.assertIsInstance(payload["volunteers"], list)

        failed, payload = self.session.tool(
            "get_history", {"start": "2026-01-01", "end": "2026-03-01", "group": "month"})
        self.assertFalse(failed, payload)
        self.assertTrue(payload["custom"])
        self.assertEqual(payload["start"], "2026-01-01")

    # --- local writes ---------------------------------------------------

    def test_13_local_note_lifecycle(self) -> None:
        failed, payload = self.session.tool(
            "add_local_note", {"id": 10000, "body": "MCP integration note"})
        self.assertFalse(failed, payload)
        note_id = payload.get("note_id")
        self.assertIsInstance(note_id, int)
        self.assertGreater(note_id, 0)

        _, detail = self.session.tool("get_participant", {"id": 10000})
        notes = {note["id"]: note for note in detail["notes"]}
        self.assertIn(note_id, notes)
        self.assertEqual(notes[note_id]["body"], "MCP integration note")

        failed, payload = self.session.tool(
            "update_local_note", {"note_id": note_id, "body": "MCP integration note v2"})
        self.assertFalse(failed, payload)
        _, detail = self.session.tool("get_participant", {"id": 10000})
        notes = {note["id"]: note for note in detail["notes"]}
        self.assertEqual(notes[note_id]["body"], "MCP integration note v2")

        failed, payload = self.session.tool("delete_local_note", {"note_id": note_id})
        self.assertFalse(failed, payload)
        _, detail = self.session.tool("get_participant", {"id": 10000})
        self.assertNotIn(note_id, {note["id"] for note in detail["notes"]})

        failed, _ = self.session.tool("add_local_note", {"id": 10000, "body": "  "})
        self.assertTrue(failed)

    def test_14_in_work_flag(self) -> None:
        failed, payload = self.session.tool(
            "set_participant_in_work", {"id": 10001, "in_work": True})
        self.assertFalse(failed, payload)
        self.assertTrue(payload["in_work"])
        _, detail = self.session.tool("get_participant", {"id": 10001})
        self.assertTrue(detail["inWork"])

        failed, payload = self.session.tool(
            "set_participant_in_work", {"id": 10001, "in_work": False})
        self.assertFalse(failed, payload)
        _, detail = self.session.tool("get_participant", {"id": 10001})
        self.assertFalse(detail["inWork"])

        failed, _ = self.session.tool("set_participant_in_work", {"id": 10001})
        self.assertTrue(failed)

    # --- CRM writes (mock) ----------------------------------------------

    def test_15_create_participant(self) -> None:
        failed, payload = self.session.tool("create_participant", {
            "name": self.created_name,
            "phone": "+79990001122",
            "email": "mcp-test@example.org",
            "city": "Казань",
            "birthday": "1970-05-06",
            "sex": "2",
            "clientStateId": 1,
            "advSourceId": 2,
        })
        self.assertFalse(failed, payload)
        self.assertTrue(payload["ok"])
        type(self).participant_id = payload["id"]
        self.assertGreater(self.participant_id, 10000)

        _, detail = self.session.tool("get_participant", {"id": self.participant_id})
        self.assertEqual(detail["name"], self.created_name)
        self.assertEqual(detail["city"], "Казань")
        self.assertEqual(detail["phone"], "+79990001122")
        self.assertEqual(detail["email"], "mcp-test@example.org")
        self.assertEqual(detail["birthday"], "1970-05-06")
        self.assertEqual(detail["sex"], "Женский")
        self.assertEqual(detail["status"], "Активный")
        self.assertEqual(detail["advSource"], "Социальные сети")

        # Numeric JSON values are coerced to strings instead of being dropped.
        failed, payload = self.session.tool("create_participant",
                                            {"name": "Числов Тест", "sex": 1,
                                             "clientStateId": "2"})
        self.assertFalse(failed, payload)
        numeric_id = payload["id"]
        _, detail = self.session.tool("get_participant", {"id": numeric_id})
        self.assertEqual(detail["sex"], "Мужской")
        self.assertEqual(detail["status"], "Завершил")
        failed, _ = self.session.tool("delete_participant", {"id": numeric_id})
        self.assertFalse(failed)

        failed, payload = self.session.tool("create_participant", {})
        self.assertTrue(failed)
        self.assertIn("ФИО", payload["error"])

    def test_16_update_participant(self) -> None:
        updated_name = "Тестов Обновлённый Тестович"
        failed, payload = self.session.tool("update_participant", {
            "id": self.participant_id,
            "name": updated_name,
            "phone": "+79990003344",
            "email": "mcp-updated@example.org",
            "city": "Москва",
            "birthday": "1971-06-07",
            "sex": "1",
            "clientStateId": 2,
            "advSourceId": 1,
        })
        self.assertFalse(failed, payload)
        self.assertEqual(payload["id"], self.participant_id)

        _, detail = self.session.tool("get_participant", {"id": self.participant_id})
        self.assertEqual(detail["name"], updated_name)
        self.assertEqual(detail["city"], "Москва")
        self.assertEqual(detail["phone"], "+79990003344")
        self.assertEqual(detail["sex"], "Мужской")
        self.assertEqual(detail["status"], "Завершил")
        self.assertEqual(detail["advSource"], "Сайт")

        failed, payload = self.session.tool("update_participant",
                                            {"id": self.participant_id, "name": " "})
        self.assertTrue(failed)
        self.assertIn("ФИО", payload["error"])

        failed, _ = self.session.tool("update_participant", {"id": 0, "name": updated_name})
        self.assertTrue(failed)

    def test_16b_partial_update_preserves_omitted_fields(self) -> None:
        _, before = self.session.tool("get_participant", {"id": self.participant_id})
        failed, payload = self.session.tool("update_participant", {
            "id": self.participant_id,
            "name": before["name"],
        })
        self.assertFalse(failed, payload)

        _, after = self.session.tool("get_participant", {"id": self.participant_id})
        for key in ("phone", "email", "city", "birthday", "sex", "status", "advSource"):
            self.assertEqual(after[key], before[key], key)

        crm_user = next(user for user in self.mock_server.users
                        if user["id"] == self.participant_id)
        self.assertEqual(crm_user["phone"], before["phone"])
        self.assertEqual(crm_user["email"], before["email"])
        attributes = {item.get("attributeAlias"):
                      item.get("value", item.get("valueId"))
                      for item in crm_user.get("attributes", [])}
        self.assertEqual(attributes.get("city"), before["city"])
        self.assertEqual(attributes.get("birthday"), before["birthday"])
        expected_sex = "1" if before["sex"] == "Мужской" else "2"
        self.assertEqual(str(attributes.get("sex")), expected_sex)

    def test_17_crm_tags(self) -> None:
        failed, payload = self.session.tool(
            "set_participant_crm_tags",
            {"id": self.participant_id, "tag_ids": [101, 201]})
        self.assertFalse(failed, payload)
        _, detail = self.session.tool("get_participant", {"id": self.participant_id})
        self.assertEqual({tag["id"] for tag in detail["tags"]}, {101, 201})

        # Missing tag_ids must be an error, not an implicit "clear all tags".
        failed, payload = self.session.tool(
            "set_participant_crm_tags", {"id": self.participant_id})
        self.assertTrue(failed, payload)
        self.assertIn("tag_ids", payload["error"])
        _, detail = self.session.tool("get_participant", {"id": self.participant_id})
        self.assertEqual({tag["id"] for tag in detail["tags"]}, {101, 201})

        # Unknown tag ids are rejected before the CRM is touched.
        failed, payload = self.session.tool(
            "set_participant_crm_tags",
            {"id": self.participant_id, "tag_ids": [101, 999999]})
        self.assertTrue(failed, payload)
        self.assertIn("999999", payload["error"])
        _, detail = self.session.tool("get_participant", {"id": self.participant_id})
        self.assertEqual({tag["id"] for tag in detail["tags"]}, {101, 201})

        failed, payload = self.session.tool(
            "set_participant_crm_tags",
            {"id": self.participant_id, "tag_ids": ["abc"]})
        self.assertTrue(failed, payload)

        # An explicit empty list is a valid way to clear tags.
        failed, payload = self.session.tool(
            "set_participant_crm_tags", {"id": self.participant_id, "tag_ids": []})
        self.assertFalse(failed, payload)
        _, detail = self.session.tool("get_participant", {"id": self.participant_id})
        self.assertEqual(detail["tags"], [])

    def test_18_comments(self) -> None:
        failed, payload = self.session.tool(
            "add_participant_comment",
            {"id": self.participant_id, "body": "MCP comment v1", "show_to_user": True})
        self.assertFalse(failed, payload)
        comment_id = payload.get("comment_id")
        self.assertIsInstance(comment_id, int)
        self.assertGreater(comment_id, 0)

        failed, payload = self.session.tool("list_participant_comments",
                                            {"id": self.participant_id})
        self.assertFalse(failed, payload)
        comments = {comment["id"]: comment for comment in payload["comments"]}
        self.assertEqual(comments[comment_id]["body"], "MCP comment v1")
        self.assertTrue(comments[comment_id]["showToUser"])

        failed, payload = self.session.tool(
            "update_participant_comment",
            {"id": self.participant_id, "comment_id": comment_id,
             "body": "MCP comment v2", "show_to_user": False})
        self.assertFalse(failed, payload)
        self.assertEqual(payload["comment_id"], comment_id)

        failed, payload = self.session.tool("list_participant_comments",
                                            {"id": self.participant_id})
        self.assertFalse(failed, payload)
        comments = {comment["id"]: comment for comment in payload["comments"]}
        self.assertEqual(comments[comment_id]["body"], "MCP comment v2")
        self.assertFalse(comments[comment_id]["showToUser"])

        failed, payload = self.session.tool(
            "delete_participant_comment",
            {"id": self.participant_id, "comment_id": comment_id})
        self.assertFalse(failed, payload)
        self.assertEqual(payload["comment_id"], comment_id)

        failed, payload = self.session.tool("list_participant_comments",
                                            {"id": self.participant_id})
        self.assertFalse(failed, payload)
        self.assertEqual(payload["comments"], [])

        failed, _ = self.session.tool(
            "update_participant_comment",
            {"id": self.participant_id, "comment_id": comment_id, "body": "gone"})
        self.assertTrue(failed)
        failed, _ = self.session.tool(
            "delete_participant_comment",
            {"id": self.participant_id, "comment_id": comment_id})
        self.assertTrue(failed)

    def test_19_delete_participant(self) -> None:
        failed, payload = self.session.tool("delete_participant",
                                            {"id": self.participant_id})
        self.assertFalse(failed, payload)

        failed, _ = self.session.tool("get_participant", {"id": self.participant_id})
        self.assertTrue(failed)

        _, payload = self.session.tool("search_participants",
                                       {"all_users": True, "query": self.created_name})
        self.assertEqual(payload["total"], 0)

        failed, _ = self.session.tool("delete_participant", {"id": self.participant_id})
        self.assertTrue(failed)

    def test_20_create_request_is_not_retried_on_server_error(self) -> None:
        before = len(self.mock_server.users)
        name = "Без Ретрая Тестович"
        self.mock_server.fail_next_create_user = True

        failed, payload = self.session.tool(
            "create_participant", {"name": name}, timeout=30)
        self.assertTrue(failed, payload)
        self.assertFalse(self.mock_server.fail_next_create_user)
        self.assertEqual(len(self.mock_server.users), before + 1,
                         "non-idempotent POST /users must be attempted only once")

        # The mock applied the write before returning 500; remove that record so
        # it does not leak into later tests.
        self.mock_server.users = [user for user in self.mock_server.users
                                  if user.get("name") != name]
        _, search = self.session.tool(
            "search_participants", {"all_users": True, "query": name})
        self.assertEqual(search["total"], 0)

    def test_21_idempotent_get_is_retried(self) -> None:
        self.mock_server.fail_next_users_get = True
        failed, payload = self.session.tool("sync_crm", {}, timeout=120)
        self.assertFalse(failed, payload)
        self.assertTrue(payload["ok"])
        self.assertFalse(self.mock_server.fail_next_users_get)

    def test_22_full_sync_removes_local_data_for_deleted_users(self) -> None:
        name = "Удалённый Локальный Тестович"
        failed, payload = self.session.tool("create_participant", {"name": name}, timeout=30)
        self.assertFalse(failed, payload)
        user_id = payload["id"]

        failed, _ = self.session.tool(
            "add_local_note", {"id": user_id, "body": "cleanup me"})
        self.assertFalse(failed)
        failed, _ = self.session.tool(
            "set_participant_in_work", {"id": user_id, "in_work": True})
        self.assertFalse(failed)

        self.mock_server.users = [user for user in self.mock_server.users
                                  if user["id"] != user_id]
        failed, payload = self.session.tool("sync_crm", {"force_full": True}, timeout=120)
        self.assertFalse(failed, payload)

        failed, _ = self.session.tool("get_participant", {"id": user_id})
        self.assertTrue(failed)

        with sqlite3.connect(self.db_path) as db:
            for table in ("participant_notes", "participant_work", "local_user_tags"):
                count = db.execute(
                    f"SELECT COUNT(*) FROM {table} WHERE user_id = ?", (user_id,)).fetchone()[0]
                self.assertEqual(count, 0,
                                 f"{table} still contains data for deleted user {user_id}")

    @unittest.skipUnless(os.name == "posix", "Unix file permissions only")
    def test_23_mcp_files_are_private(self) -> None:
        shared = Path(self.tmpdir) / "perm-dir"
        shared.mkdir(mode=0o755, exist_ok=True)
        os.chmod(shared, 0o755)
        db_path = shared / "dashboard.db"

        session = McpSession(
            type(self).binary,
            f"http://127.0.0.1:{self.mock_server.server_address[1]}",
            db_path,
            Path(self.tmpdir) / "config-perm",
        )
        try:
            session.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                       "clientInfo": {"name": "perm-test", "version": "1"}})
            failed, payload = session.tool("sync_crm", {"force_full": True}, timeout=120)
            self.assertFalse(failed, payload)

            for path in (db_path, Path(f"{db_path}-wal"), Path(f"{db_path}-shm")):
                if not path.exists():
                    continue
                mode = stat.S_IMODE(path.stat().st_mode)
                self.assertEqual(mode, 0o600, f"{path} must be owner-only, got {oct(mode)}")
        finally:
            session.close()

    # --- side effects ---------------------------------------------------

    def test_98_sync_without_api_key_fails_fast(self) -> None:
        session = McpSession(
            type(self).binary,
            f"http://127.0.0.1:{self.mock_server.server_address[1]}",
            Path(self.tmpdir) / "no-key.db",
            Path(self.tmpdir) / "config-no-key",
            api_key=None,
        )
        try:
            session.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                       "clientInfo": {"name": "no-key-test", "version": "1"}})
            started = time.monotonic()
            failed, payload = session.tool("sync_crm", {}, timeout=10)
            elapsed = time.monotonic() - started
        finally:
            session.close()

        self.assertTrue(failed, payload)
        self.assertIn("ключ", payload["error"].lower())
        self.assertLess(elapsed, 10, "sync_crm must not wait for the 10-minute timeout")

    def test_99_search_scope_is_not_persisted(self) -> None:
        config_dir = Path(self.tmpdir) / "config-persist"
        session = McpSession(type(self).binary,
                             f"http://127.0.0.1:{self.mock_server.server_address[1]}",
                             Path(self.tmpdir) / "persist.db", config_dir)
        try:
            session.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                       "clientInfo": {"name": "settings-test", "version": "1"}})
            failed, payload = session.tool("search_participants",
                                           {"all_users": True, "limit": 1})
            self.assertFalse(failed, payload)
        finally:
            session.close()

        for directory in (config_dir, self.session.config_dir):
            for ini in Path(directory).rglob("*.ini"):
                text = ini.read_text(encoding="utf-8", errors="replace").lower()
                compact = re.sub(r"\s+", "", text)
                self.assertNotIn("allusers=true", compact,
                                 f"{ini} must not persist the MCP search scope")


def main() -> int:
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--binary", default=os.environ.get(
        "DD_MCP_BIN", str(ROOT / "build" / "digital-dashboard-mcp")))
    parser.add_argument("--users", type=int, default=40)
    options, remaining = parser.parse_known_args()

    McpIntegrationTest.binary = Path(options.binary).resolve()
    McpIntegrationTest.mock_users = options.users

    unittest.main(argv=[sys.argv[0]] + remaining, verbosity=2)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
