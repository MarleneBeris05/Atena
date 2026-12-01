from hashlib import sha256
from json import dumps
from secrets import token_urlsafe
from typing import Annotated, Literal
from uuid import UUID, uuid4, uuid5

from fastapi import APIRouter, HTTPException
from psycopg.types.json import Jsonb
from pydantic import BaseModel, StringConstraints, TypeAdapter

from .auth import Account
from .db import Database
from .library import create_entry, insert_entry, lock_account, parent_exists, remember_import, select_entries
from .models import Choice, Flashcard, Name, ResourceId, Review, Subject, Topic


router = APIRouter(prefix="/material-shares", tags=["material shares"])
ShareToken = Annotated[str, StringConstraints(pattern=r"^[A-Za-z0-9_-]{24}$")]
ShareKind = Literal["flashcard", "choice"]
REVIEW = TypeAdapter(Review)
MAX_REVIEWS = 500
MAX_BYTES = 1024 * 1024


class Publish(BaseModel):
    topicId: ResourceId
    kind: ShareKind


class Access(BaseModel):
    token: ShareToken


class ExistingTopic(BaseModel):
    mode: Literal["existing"]
    topicId: ResourceId


class NewTopic(BaseModel):
    mode: Literal["new"]
    topicId: ResourceId
    name: Name
    subjectId: ResourceId
    subjectName: Name | None = None


class Import(Access):
    destination: ExistingTopic | NewTopic


def token_digest(token):
    return sha256(token.encode("ascii")).digest()


def active_share(db, token, *, lock=False):
    query = "SELECT id, material, expires_at FROM material_shares WHERE token_hash = %s AND expires_at > clock_timestamp()"
    row = db.execute(query + (" FOR SHARE" if lock else ""), (token_digest(token),)).fetchone()
    if not row:
        raise HTTPException(404, "material_share_unavailable")
    return row


@router.get("/topic/{topic_id}")
def list_shares(topic_id: ResourceId, db: Database, account: Account):
    rows = db.execute("""
        SELECT id, material->>'kind' AS kind, jsonb_array_length(material->'reviews') AS count,
               expires_at AS "expiresAt"
        FROM material_shares
        WHERE owner_id = %s AND topic_id = %s AND expires_at > clock_timestamp()
        ORDER BY expires_at DESC, id DESC
    """, (account["id"], topic_id)).fetchall()
    return {"shares": rows}


@router.post("", status_code=201)
def publish(payload: Publish, db: Database, account: Account):
    owner = account["id"]
    lock_account(db, owner)
    topic = db.execute("""
        SELECT t.data->>'name' AS topic, s.data->>'name' AS subject FROM topics t
        JOIN subjects s ON (s.owner_id, s.id) = (t.owner_id, t.subject_id)
        WHERE t.owner_id = %s AND t.id = %s
    """, (owner, payload.topicId)).fetchone()
    if not topic:
        raise HTTPException(404, "resource_not_found")
    rows = db.execute("""
        WITH selected AS (
            SELECT id, data, created_at FROM reviews
            WHERE owner_id = %s AND topic_id = %s AND data->>'type' = %s
            ORDER BY created_at, id LIMIT %s
        )
        SELECT id, CASE WHEN sum(octet_length(data::text)) OVER () <= %s THEN data END AS data
        FROM selected ORDER BY created_at, id
    """, (owner, payload.topicId, payload.kind, MAX_REVIEWS + 1, MAX_BYTES)).fetchall()
    if not rows:
        raise HTTPException(422, "material_share_empty")
    if len(rows) > MAX_REVIEWS or rows[0]["data"] is None:
        raise HTTPException(422, "material_share_too_large")
    reviews = [
        REVIEW.validate_python({**row["data"], "id": row["id"], "topicId": payload.topicId})
        .model_dump(exclude={"id", "topicId"}) for row in rows
    ]
    material = {**topic, "kind": payload.kind, "reviews": reviews}
    if len(dumps(material, ensure_ascii=False).encode("utf-8")) > MAX_BYTES:
        raise HTTPException(422, "material_share_too_large")
    db.execute("DELETE FROM material_shares WHERE owner_id = %s AND expires_at <= clock_timestamp()", (owner,))
    token = token_urlsafe(18)
    saved = db.execute("""
        INSERT INTO material_shares (id, owner_id, topic_id, token_hash, material, expires_at)
        VALUES (%s, %s, %s, %s, %s, clock_timestamp() + interval '24 hours')
        RETURNING id, expires_at AS "expiresAt"
    """, (uuid4(), owner, payload.topicId, token_digest(token), Jsonb(material))).fetchone()
    return {**saved, "kind": payload.kind, "count": len(reviews), "token": token}


@router.delete("/{share_id}", status_code=204)
def revoke(share_id: UUID, db: Database, account: Account):
    deleted = db.execute("DELETE FROM material_shares WHERE id = %s AND owner_id = %s", (share_id, account["id"]))
    if not deleted.rowcount:
        raise HTTPException(404, "material_share_unavailable")


@router.post("/preview")
def preview(payload: Access, db: Database, account: Account):
    row = active_share(db, payload.token)
    return {**row["material"], "expiresAt": row["expires_at"]}


@router.post("/import")
def import_material(payload: Import, db: Database, account: Account):
    owner = account["id"]
    lock_account(db, owner)
    share = active_share(db, payload.token, lock=True)
    destination = payload.destination
    topic_id = destination.topicId
    if isinstance(destination, NewTopic):
        if destination.subjectName:
            subject = Subject(id=destination.subjectId, name=destination.subjectName)
            create_entry(db, owner, "subjects", subject.model_dump())
        topic = Topic(id=topic_id, name=destination.name, subjectId=destination.subjectId)
        create_entry(db, owner, "topics", topic.model_dump())
    if not parent_exists(db, owner, "reviews", {"topicId": topic_id}):
        raise HTTPException(404, "resource_not_found")
    topic = select_entries(db, owner, "topics", topic_id)[0]
    material = share["material"]
    model = Flashcard if material["kind"] == "flashcard" else Choice
    added = 0
    for index, data in enumerate(material["reviews"]):
        review_id = str(uuid5(share["id"], f"{topic_id}:{index}"))
        review = model(**data, id=review_id, topicId=topic_id).model_dump()
        if remember_import(db, owner, "reviews", review_id) and insert_entry(db, owner, "reviews", review):
            added += 1
    return {"topicId": topic_id, "subjectId": topic["subjectId"], "added": added, "skipped": len(material["reviews"]) - added}
