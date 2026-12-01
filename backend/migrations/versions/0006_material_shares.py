"""Temporary study material links."""

from alembic import op

revision = "0006_material_shares"
down_revision = "0005_spaced_reviews"


def upgrade():
    op.execute("""
        CREATE TABLE material_shares (
            id uuid PRIMARY KEY,
            owner_id uuid NOT NULL,
            topic_id text NOT NULL,
            token_hash bytea NOT NULL UNIQUE,
            material jsonb NOT NULL,
            expires_at timestamptz NOT NULL,
            FOREIGN KEY (owner_id, topic_id) REFERENCES topics ON DELETE CASCADE
        )
    """)
    op.execute("CREATE INDEX material_shares_owner_topic ON material_shares (owner_id, topic_id)")


def downgrade():
    op.drop_table("material_shares")
