# Ink Space Beta Capacity & Cost Assessment (`v3.0.0-ink`)

Measured directly from [`server/ink-space-worker/test/load_500.mjs`](../server/ink-space-worker/test/load_500.mjs) running [`src/worker.js`](../server/ink-space-worker/src/worker.js) against local D1 (`node:sqlite` via `src/local_d1_r2.mjs`) and R2 shims.

## 1. Benchmark Scenarios & Measured Results (500 Beta Accounts)

Each active DAU performs **2 posts + 4 feed polls (limit=20) + 3 likes** per day (`9 requests/DAU/day`), plus 40 deduplicated cover thumbnails (`~6 KB` each = `240 KB` R2 total).

| Metric | 100 DAU (Normal Beta) | 500 DAU (100% Burst) | Cloudflare Free Tier Limit | Utilization (500 DAU) |
| :--- | ---: | ---: | ---: | ---: |
| Total requests | 900 | 4,500 | 100,000 req / day | **4.5%** |
| Total wall time (local) | 265.4 ms | 1,925.2 ms | — | — |
| Sustained throughput | 3,391.7 req/s | 2,337.4 req/s | — | — |
| Latency p50 / p95 | 5.96 ms / 9.04 ms | 9.59 ms / 14.12 ms | — | — |
| D1 row reads | 9,400 / day | 47,000 / day | 5,000,000 rows / day | **0.94%** |
| D1 row writes | 1,000 / day | 5,000 / day | 100,000 rows / day | **5.00%** |
| R2 storage (40..500 covers) | ~240 KB | ~3 MB | 10 GB / month | **< 0.03%** |
| R2 Class A / B ops | Bounded by CDN + ETag | Bounded by CDN + ETag | 1M A / 10M B per month | **< 0.5%** |

## 2. Safeguards Preventing Runaway Quota / Abuse
1. **Per-device rate limiting (`worker.js`)**: max `10 posts/day` and `15s` cooldown (`429`) per `device_hash`.
2. **Idempotent writes**: `UNIQUE (device_hash, idempotency_key)` prevents retry amplification on spotty Wi-Fi.
3. **Reader-First isolation**: Firmware strictly blocks any Ink Space network calls while ReadingEngine is in foreground.
4. **CDN + ETag 304 caching**: `GET /v1/feed` and `GET /v1/covers/:key` return `ETag` (`304 Not Modified`), cutting repeated D1 reads and R2 egress.
5. **180-day auto-retention + moderation**: `posts.expires_at_s` purged by `POST /v1/admin/retention-sweep`; auto-hide at `report_count >= 3`.
6. **Zero-PII schema (`0001_init.sql`)**: no email, phone, IP address, location, social graph, follower count, or DM tables; forbidden routes (`/v1/users*`, `/v1/profiles*`, `/v1/follow*`, `/v1/dm*`) return `404`.
