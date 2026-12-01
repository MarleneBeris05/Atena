import os
import unittest
from unittest.mock import patch
from uuid import uuid4


TEST_DATABASE = os.getenv("ATENA_TEST_DATABASE_URL")


@unittest.skipUnless(TEST_DATABASE, "Set ATENA_TEST_DATABASE_URL to a migrated test database")
class MaterialShareTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from fastapi.testclient import TestClient

        settings = patch.dict(os.environ, {
            "DATABASE_URL": TEST_DATABASE,
            "SESSION_SECRET": "integration-only-secret-at-least-32-bytes",
            "ALLOWED_ORIGINS": "https://atena.example.test",
        })
        settings.start()
        cls.addClassCleanup(settings.stop)
        from atena.main import app
        cls.app = app
        cls.client_type = TestClient

    def account(self):
        response = self.client.post("/auth/register", json={
            "email": f"{uuid4()}@example.test", "password": "password-de-prueba-123",
        })
        self.assertEqual(response.status_code, 201, response.text)
        return {"Authorization": "Bearer " + response.json()["token"]}

    def post(self, path, payload, headers=None, status=200):
        response = self.client.post(path, json=payload, headers=headers)
        self.assertEqual(response.status_code, status, response.text)
        return response

    def test_authenticated_preview_targeted_copy_and_link_lifecycle(self):
        from atena.config import connection

        self.client = self.enterContext(self.client_type(self.app))
        sender, recipient = self.account(), self.account()
        base = "/material-shares"
        for account in (sender, recipient):
            self.post("/library/subjects", {"id": "redes", "name": "Redes"}, account, 201)
        self.post("/library/topics", {"id": "origen", "subjectId": "redes", "name": "DNS"}, sender, 201)
        self.post("/library/topics", {"id": "destino", "subjectId": "redes", "name": "Protocolos"}, recipient, 201)
        flashcard = {"type": "flashcard", "question": "¿Qué resuelve DNS?", "answer": "Nombres de dominio."}
        choice = {
            "type": "choice", "name": "DNS", "question": "¿Qué servicio resuelve nombres?",
            "options": ["DNS", "NTP"], "correct": 0, "explanation": "",
        }
        for index, entry in enumerate((flashcard, choice)):
            self.post("/library/reviews", {**entry, "id": f"original-{index}", "topicId": "origen"}, sender, 201)

        publish = {"topicId": "origen", "kind": "flashcard"}
        self.post(base, publish, status=401)
        self.post(base, publish, recipient, 404)
        share = self.post(base, publish, sender, 201).json()
        access = {"token": share["token"]}
        self.post(base + "/preview", access, status=401)
        response = self.post(base + "/preview", access, recipient)
        self.assertEqual(response.headers["cache-control"], "no-store")
        self.assertEqual(response.json(), {
            "subject": "Redes", "topic": "DNS", "kind": "flashcard",
            "reviews": [flashcard], "expiresAt": share["expiresAt"],
        })
        links = self.client.get(base + "/topic/origen", headers=sender).json()["shares"]
        self.assertEqual(links, [{key: value for key, value in share.items() if key != "token"}])
        self.assertEqual(self.client.get(base + "/topic/origen", headers=recipient).json()["shares"], [])
        existing = {**access, "destination": {"mode": "existing", "topicId": "destino"}}
        self.post(base + "/import", existing, status=401)
        self.post(base + "/import", existing, sender, 404)
        self.assertEqual(self.post(base + "/import", existing, recipient).json()["added"], 1)
        self.assertEqual(self.post(base + "/import", existing, recipient).json()["skipped"], 1)
        self.assertEqual(self.client.delete(base + "/" + share["id"], headers=recipient).status_code, 404)
        self.assertEqual(self.client.delete(base + "/" + share["id"], headers=sender).status_code, 204)
        self.post(base + "/preview", access, recipient, 404)
        self.post(base + "/import", existing, recipient, 404)

        choice_share = self.post(base, {**publish, "kind": "choice"}, sender, 201).json()
        new = {
            "token": choice_share["token"],
            "destination": {"mode": "new", "topicId": "dns-copia", "name": "DNS nuevo",
                            "subjectId": "nueva", "subjectName": "Infraestructura"},
        }
        self.assertEqual(self.post(base + "/import", new, recipient).json()["added"], 1)
        self.assertEqual(self.post(base + "/import", new, recipient).json()["skipped"], 1)
        library = self.client.get("/library", headers=recipient).json()
        self.assertEqual([item["name"] for item in library["topics"]], ["Protocolos", "DNS nuevo"])
        self.assertEqual([item["type"] for item in library["reviews"]], ["flashcard", "choice"])
        self.assertEqual(library["reviews"][1]["options"], choice["options"])
        self.assertNotEqual(library["reviews"][0]["id"], "original-0")
        with connection() as db:
            db.execute("UPDATE material_shares SET expires_at = now() - interval '1 second' WHERE id = %s",
                       (choice_share["id"],))
        self.post(base + "/preview", {"token": choice_share["token"]}, recipient, 404)
        self.post(base + "/import", new, recipient, 404)
