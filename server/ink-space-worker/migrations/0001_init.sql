-- Migration 0001: zOnhand Ink Space v1 (Privacy-first D1 schema, zero PII / zero social graph)
CREATE TABLE IF NOT EXISTS installations (
    device_hash TEXT PRIMARY KEY,
    token_hash TEXT NOT NULL UNIQUE,
    created_at_s INTEGER NOT NULL,
    last_post_s INTEGER NOT NULL DEFAULT 0,
    posts_today INTEGER NOT NULL DEFAULT 0,
    posts_day INTEGER NOT NULL DEFAULT 0,
    banned INTEGER NOT NULL DEFAULT 0,
    report_score INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS season_aliases (
    device_hash TEXT NOT NULL,
    season_id TEXT NOT NULL,
    alias_name TEXT NOT NULL,
    fixed_alias INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (device_hash, season_id)
);

CREATE TABLE IF NOT EXISTS books (
    book_ref TEXT PRIMARY KEY,
    isbn TEXT NOT NULL DEFAULT '',
    title TEXT NOT NULL,
    author TEXT NOT NULL DEFAULT '',
    cover_key TEXT NOT NULL DEFAULT '',
    created_at_s INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS posts (
    post_id TEXT PRIMARY KEY,
    device_hash TEXT NOT NULL,
    idempotency_key TEXT NOT NULL,
    book_ref TEXT NOT NULL,
    title_snapshot TEXT NOT NULL,
    author_snapshot TEXT NOT NULL DEFAULT '',
    isbn TEXT NOT NULL DEFAULT '',
    cover_ref TEXT NOT NULL DEFAULT '',
    category TEXT NOT NULL DEFAULT 'văn học',
    status TEXT NOT NULL DEFAULT 'currently_reading',
    post_kind TEXT NOT NULL DEFAULT 'book',
    quote_text TEXT NOT NULL DEFAULT '',
    commentary TEXT NOT NULL DEFAULT '',
    display_name_snapshot TEXT NOT NULL,
    season_id TEXT NOT NULL DEFAULT '2026Q4',
    like_count INTEGER NOT NULL DEFAULT 0,
    want_count INTEGER NOT NULL DEFAULT 0,
    finished_count INTEGER NOT NULL DEFAULT 0,
    thanks_count INTEGER NOT NULL DEFAULT 0,
    report_count INTEGER NOT NULL DEFAULT 0,
    moderation_status TEXT NOT NULL DEFAULT 'active',
    content_version INTEGER NOT NULL DEFAULT 1,
    created_at_s INTEGER NOT NULL,
    expires_at_s INTEGER NOT NULL,
    UNIQUE (device_hash, idempotency_key)
);

CREATE INDEX IF NOT EXISTS idx_posts_feed_new ON posts (moderation_status, created_at_s DESC, post_id DESC);
CREATE INDEX IF NOT EXISTS idx_posts_feed_liked ON posts (moderation_status, like_count DESC, created_at_s DESC);
CREATE INDEX IF NOT EXISTS idx_posts_book_ref ON posts (book_ref, moderation_status, created_at_s DESC);
CREATE INDEX IF NOT EXISTS idx_posts_category ON posts (category, moderation_status, created_at_s DESC);
CREATE INDEX IF NOT EXISTS idx_posts_kind ON posts (post_kind, moderation_status, created_at_s DESC);
CREATE INDEX IF NOT EXISTS idx_posts_expires ON posts (expires_at_s);

CREATE TABLE IF NOT EXISTS post_likes (
    post_id TEXT NOT NULL,
    device_hash TEXT NOT NULL,
    created_at_s INTEGER NOT NULL,
    PRIMARY KEY (post_id, device_hash)
);

CREATE TABLE IF NOT EXISTS post_reactions (
    post_id TEXT NOT NULL,
    device_hash TEXT NOT NULL,
    reaction TEXT NOT NULL,
    created_at_s INTEGER NOT NULL,
    PRIMARY KEY (post_id, device_hash, reaction)
);

CREATE TABLE IF NOT EXISTS reports (
    report_id TEXT PRIMARY KEY,
    post_id TEXT NOT NULL,
    reporter_hash TEXT NOT NULL,
    reason TEXT NOT NULL,
    created_at_s INTEGER NOT NULL,
    UNIQUE (post_id, reporter_hash)
);

CREATE TABLE IF NOT EXISTS audit_log (
    audit_id TEXT PRIMARY KEY,
    action TEXT NOT NULL,
    target_id TEXT NOT NULL,
    meta_json TEXT NOT NULL,
    created_at_s INTEGER NOT NULL
);
