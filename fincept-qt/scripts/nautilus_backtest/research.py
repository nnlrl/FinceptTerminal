"""Persist research and atomically reserve numbered attempts across CLI processes."""

from contextlib import closing, contextmanager
import re
import sqlite3
from uuid import uuid4

from fincept_paths import data_root

from .protocol import UserError


RESEARCH_ID = {"type": "string", "pattern": "^[a-f0-9]{32}$"}
NAME = {"type": "string", "minLength": 1, "maxLength": 200}


@contextmanager
def research_db():
    root = data_root() / "script-data" / "nautilus_backtest"
    root.mkdir(parents=True, exist_ok=True)
    with closing(sqlite3.connect(root / "research.sqlite3", timeout=15)) as db, db:
        db.execute("""
            CREATE TABLE IF NOT EXISTS research (
                id TEXT PRIMARY KEY,
                name TEXT NOT NULL
            )
        """)
        db.execute("""
            CREATE TABLE IF NOT EXISTS attempts (
                research_id TEXT NOT NULL REFERENCES research(id),
                number INTEGER NOT NULL,
                PRIMARY KEY (research_id, number)
            )
        """)
        yield db


def create_research(name: str) -> dict:
    if not isinstance(name, str) or not 1 <= len(name.strip()) <= NAME["maxLength"]:
        raise UserError("invalid_research", "Specify a research name of 1 to 200 characters.")
    research_id = uuid4().hex
    with research_db() as db:
        db.execute("INSERT INTO research (id, name) VALUES (?, ?)", (research_id, name.strip()))
    return {"research_id": research_id, "name": name.strip(), "attempt_count": 0}


def validate_id(research_id: str) -> None:
    if not isinstance(research_id, str) or not re.fullmatch(RESEARCH_ID["pattern"], research_id):
        raise UserError("invalid_research_id", "Use the research_id returned by create_research.")


def get_research(research_id: str) -> dict:
    validate_id(research_id)
    with research_db() as db:
        row = db.execute("""
            SELECT name, COUNT(attempts.number)
            FROM research LEFT JOIN attempts ON research.id = attempts.research_id
            WHERE research.id = ? GROUP BY research.id
        """, (research_id,)).fetchone()
    if row is None:
        raise UserError("research_not_found", f"No research found for {research_id}.")
    return {"research_id": research_id, "name": row[0], "attempt_count": row[1]}


def reserve_attempt(research_id: str) -> dict:
    validate_id(research_id)
    with research_db() as db:
        # The INSERT obtains SQLite's writer lock before reading MAX. Both
        # the allocation and existence check are part of this statement.
        row = db.execute("""
            INSERT INTO attempts (research_id, number)
            SELECT id, COALESCE(
                (SELECT MAX(number) FROM attempts WHERE research_id = research.id), 0
            ) + 1
            FROM research WHERE id = ?
            RETURNING number
        """, (research_id,)).fetchone()
    if row is None:
        raise UserError("research_not_found", f"No research found for {research_id}.")
    return {"research_id": research_id, "attempt_number": row[0]}
