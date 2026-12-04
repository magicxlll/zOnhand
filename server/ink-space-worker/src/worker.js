// SPDX-License-Identifier: Apache-2.0
// Cloudflare Worker + D1 + R2 implementation for zOnhand Ink Space v1.

const FORBIDDEN_V1_PREFIXES = ['/v1/users', '/v1/profiles', '/v1/follow', '/v1/dm', '/v1/search/users'];
const DEFAULT_DAILY_POST_CAP = 5;
const POST_MIN_COOLDOWN_S = 15;
const VALID_REACTIONS = new Set(['want_to_read', 'finished', 'thanks_rec']);

function jsonResponse(data, status = 200, extraHeaders = {}) {
  return new Response(JSON.stringify(data), {
    status,
    headers: {
      'content-type': 'application/json; charset=utf-8',
      'cache-control': 'no-store',
      ...extraHeaders,
    },
  });
}

async function sha256Hex(input) {
  const bytes = new TextEncoder().encode(String(input || ''));
  const digest = await crypto.subtle.digest('SHA-256', bytes);
  return Array.from(new Uint8Array(digest))
    .map((b) => b.toString(16).padStart(2, '0'))
    .join('');
}

function nowSec() {
  return Math.floor(Date.now() / 1000);
}

function currentSeasonId(ts = nowSec()) {
  const d = new Date(ts * 1000);
  const q = Math.floor(d.getUTCMonth() / 3) + 1;
  return `${d.getUTCFullYear()}Q${q}`;
}

function sanitizeStr(val, maxCp) {
  const s = String(val || '').replace(/[\u0000-\u001F\u007F]/g, ' ').trim();
  const cps = Array.from(s);
  return cps.slice(0, maxCp).join('');
}

function canonicalBookRef(isbn, title, author) {
  const cleanIsbn = String(isbn || '').replace(/[^0-9Xx]/g, '').toUpperCase();
  if (cleanIsbn.length >= 10) return `isbn_${cleanIsbn}`;
  const raw = `${String(title || '').trim().toLowerCase()}|${String(author || '').trim().toLowerCase()}`;
  let h = 2166136261 >>> 0;
  for (const ch of raw) {
    h ^= ch.codePointAt(0) & 0xff;
    h = Math.imul(h, 16777619) >>> 0;
  }
  return `bk_${h.toString(16).padStart(8, '0')}`;
}

async function authDevice(request, env) {
  const auth = request.headers.get('authorization') || '';
  if (!auth.startsWith('Bearer ')) return null;
  const tok = auth.slice(7).trim();
  if (!tok) return null;
  const thash = await sha256Hex(`tok:${tok}`);
  const row = await env.DB.prepare('SELECT * FROM installations WHERE token_hash = ?').bind(thash).first();
  if (!row || row.banned) return null;
  return row;
}

function formatPost(row, likedByMe = false, viewerHash = '') {
  return {
    post_id: row.post_id,
    book_ref: row.book_ref,
    title_snapshot: row.title_snapshot,
    author_snapshot: row.author_snapshot,
    cover_ref: row.cover_ref || '',
    category: row.category || 'văn học',
    status: row.status === 'finished' ? 'finished' : 'currently_reading',
    post_kind: row.post_kind === 'quote' ? 'quote' : 'book',
    quote_text: row.quote_text || '',
    commentary: row.commentary || '',
    display_name_snapshot: row.display_name_snapshot || 'Một người đọc',
    created_at: Number(row.created_at_s || 0),
    like_count: Number(row.like_count || 0),
    want_count: Number(row.want_count || 0),
    finished_count: Number(row.finished_count || 0),
    thanks_count: Number(row.thanks_count || 0),
    liked_by_me: Boolean(likedByMe),
    is_mine: Boolean(viewerHash && row.device_hash === viewerHash),
    content_version: Number(row.content_version || 1),
  };
}

function checkModeration(text) {
  const lower = String(text || '').toLowerCase();
  const blocked = ['http://', 'https://', '.com/', 't.me/', 'zalo.me/'];
  for (const b of blocked) {
    if (lower.includes(b)) return 'Liên kết ngoài không được phép';
  }
  return null;
}

async function readJson(request, maxBytes = 16384) {
  const txt = await request.text();
  if (txt.length > maxBytes) throw new Error('PAYLOAD_TOO_LARGE');
  return txt ? JSON.parse(txt) : {};
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const path = url.pathname;
    const method = request.method.toUpperCase();

    if (path === '/health' || path === '/v1/health') {
      return jsonResponse({ ok: true, service: 'zonhand-ink-space', version: 'v1' });
    }

    for (const prefix of FORBIDDEN_V1_PREFIXES) {
      if (path.startsWith(prefix)) {
        return jsonResponse({ error: 'not_supported_in_v1', privacy_policy: 'anonymous_by_design' }, 404);
      }
    }
    if (url.searchParams.has('owner') || url.searchParams.has('user_id') || url.searchParams.has('account_id')) {
      return jsonResponse({ error: 'owner_lookup_forbidden', privacy_policy: 'anonymous_by_design' }, 404);
    }

    // Bootstrap / Device Register
    if (method === 'POST' && (path === '/v1/bootstrap' || path === '/v1/devices/register')) {
      let body;
      try { body = await readJson(request, 2048); } catch { return jsonResponse({ error: 'invalid_json' }, 400); }
      const secret = sanitizeStr(body.installation_secret || body.device_id || '', 64);
      if (secret.length < 8) return jsonResponse({ error: 'invalid_installation_secret' }, 400);

      const deviceHash = await sha256Hex(`dev:${secret}`);
      const token = `${deviceHash.slice(0, 24)}_${(await sha256Hex(`${secret}:salt_v1`)).slice(0, 24)}`;
      const tokenHash = await sha256Hex(`tok:${token}`);
      const ts = nowSec();

      const existing = await env.DB.prepare('SELECT * FROM installations WHERE device_hash = ?').bind(deviceHash).first();
      if (!existing) {
        await env.DB.prepare(
          'INSERT INTO installations (device_hash, token_hash, created_at_s, last_post_s, posts_today, posts_day, banned, report_score) VALUES (?, ?, ?, 0, 0, ?, 0, 0)'
        ).bind(deviceHash, tokenHash, ts, Math.floor(ts / 86400)).run();
      } else if (existing.banned) {
        return jsonResponse({ error: 'device_suspended' }, 403);
      }

      const season = currentSeasonId(ts);
      const aliasName = sanitizeStr(body.display_name || 'Một người đọc', 24) || 'Một người đọc';
      return jsonResponse({
        ok: true,
        token,
        season_id: season,
        alias_name: aliasName,
      });
    }

    // Auth Refresh (rotate/re-issue opaque token for active installation)
    if (method === 'POST' && path === '/v1/auth/refresh') {
      const dev = await authDevice(request, env);
      if (!dev) return jsonResponse({ error: 'unauthorized' }, 401);
      const ts = nowSec();
      const nextToken = `${dev.device_hash.slice(0, 24)}_${(await sha256Hex(`${dev.device_hash}:${ts}:refresh`)).slice(0, 24)}`;
      const nextHash = await sha256Hex(`tok:${nextToken}`);
      await env.DB.prepare('UPDATE installations SET token_hash = ? WHERE device_hash = ?')
        .bind(nextHash, dev.device_hash).run();
      return jsonResponse({ ok: true, token: nextToken });
    }

    // R2 Cover upload/get
    if (path.startsWith('/v1/covers/')) {
      const key = path.slice('/v1/covers/'.length).replace(/[^a-zA-Z0-9._-]/g, '');
      if (!key || key.length > 96) return jsonResponse({ error: 'bad_cover_key' }, 400);

      if (method === 'PUT') {
        const dev = await authDevice(request, env);
        if (!dev) return jsonResponse({ error: 'unauthorized' }, 401);
        const bytes = new Uint8Array(await request.arrayBuffer());
        if (bytes.byteLength === 0 || bytes.byteLength > 65536) {
          return jsonResponse({ error: 'cover_size_invalid', max_bytes: 65536 }, 400);
        }
        await env.COVERS.put(key, bytes, { httpMetadata: { contentType: 'application/octet-stream' } });
        return jsonResponse({ ok: true, key, bytes: bytes.byteLength });
      }

      if (method === 'GET') {
        const obj = await env.COVERS.get(key);
        if (!obj) return jsonResponse({ error: 'cover_not_found' }, 404);
        const etag = `"${key}-${obj.size}"`;
        if (request.headers.get('if-none-match') === etag) {
          return new Response(null, { status: 304, headers: { etag, 'cache-control': 'public, max-age=86400' } });
        }
        const ab = await obj.arrayBuffer();
        return new Response(ab, {
          status: 200,
          headers: {
            'content-type': 'application/octet-stream',
            'cache-control': 'public, max-age=86400',
            etag,
          },
        });
      }
    }

    // Feed & Book Posts (bounded limit <= 8 per Spec §10.2 / §16.1)
    if (method === 'GET' && (path === '/v1/feed' || (path.startsWith('/v1/books/') && path.endsWith('/posts')))) {
      const dev = await authDevice(request, env);
      const viewerHash = dev ? dev.device_hash : '';
      const cfgMax = Math.min(8, parseInt(env.FEED_LIMIT || '8', 10) || 8);
      const rawLimit = parseInt(url.searchParams.get('limit') || String(cfgMax), 10);
      const limit = Math.max(1, Math.min(8, Number.isFinite(rawLimit) ? rawLimit : cfgMax));
      const mode = url.searchParams.get('mode') || 'new';
      const cursor = parseInt(url.searchParams.get('cursor') || '0', 10) || 0;
      const category = sanitizeStr(url.searchParams.get('category') || '', 24);
      const kind = url.searchParams.get('kind') || '';

      let bookRef = null;
      if (path.startsWith('/v1/books/')) {
        bookRef = decodeURIComponent(path.slice('/v1/books/'.length, -'/posts'.length));
      }

      const ts = nowSec();
      let sql = "SELECT * FROM posts WHERE moderation_status = 'active' AND expires_at_s > ?";
      const args = [ts];
      if (bookRef) {
        sql += ' AND book_ref = ?';
        args.push(bookRef);
      }
      if (kind === 'quote' || mode === 'quote') {
        sql += " AND post_kind = 'quote'";
      } else if (kind === 'book') {
        sql += " AND post_kind = 'book'";
      }
      if (mode === 'reading') {
        sql += " AND status = 'currently_reading'";
      } else if (mode === 'finished') {
        sql += " AND status = 'finished'";
      } else if (mode === 'category' && category) {
        sql += ' AND category = ?';
        args.push(category);
      }

      if (cursor > 0 && mode !== 'liked' && mode !== 'random') {
        sql += ' AND created_at_s < ?';
        args.push(cursor);
      }

      if (mode === 'liked') {
        sql += ' ORDER BY like_count DESC, created_at_s DESC LIMIT ?';
      } else {
        sql += ' ORDER BY created_at_s DESC, rowid DESC LIMIT ?';
      }
      args.push(limit);

      const res = await env.DB.prepare(sql).bind(...args).all();
      let rows = res.results || [];
      if (mode === 'random' && rows.length > 1) {
        rows = [...rows].sort((a, b) => ((a.post_id.charCodeAt(3) ^ ts) - (b.post_id.charCodeAt(3) ^ ts)));
      }

      const likedSet = new Set();
      if (viewerHash && rows.length > 0) {
        for (const r of rows) {
          const lk = await env.DB.prepare('SELECT 1 AS ok FROM post_likes WHERE post_id = ? AND device_hash = ?')
            .bind(r.post_id, viewerHash).first();
          if (lk) likedSet.add(r.post_id);
        }
      }

      const posts = rows.map((r) => formatPost(r, likedSet.has(r.post_id), viewerHash));
      const nextCursor = rows.length === limit ? String(rows[rows.length - 1].created_at_s) : '';
      const etagPayload = posts.map((p) => `${p.post_id}:${p.like_count}:${p.want_count}:${p.finished_count}:${p.thanks_count}`).join('|');
      const etag = `"feed-${await sha256Hex(etagPayload).then((s) => s.slice(0, 16))}"`;

      if (request.headers.get('if-none-match') === etag) {
        return new Response(null, { status: 304, headers: { etag } });
      }
      return jsonResponse({ next_cursor: nextCursor, posts }, 200, { etag });
    }

    // Create post (supports both Tin sách 'book' and Tin trích dẫn 'quote')
    if (method === 'POST' && path === '/v1/posts') {
      const dev = await authDevice(request, env);
      if (!dev) return jsonResponse({ error: 'unauthorized' }, 401);

      let body;
      try { body = await readJson(request, 8192); } catch { return jsonResponse({ error: 'invalid_json' }, 400); }

      const idemKey = sanitizeStr(request.headers.get('idempotency-key') || body.idempotency_key || `auto_${nowSec()}_${Math.random()}`, 64);
      const existing = await env.DB.prepare('SELECT * FROM posts WHERE device_hash = ? AND idempotency_key = ?')
        .bind(dev.device_hash, idemKey).first();
      if (existing) {
        return jsonResponse({ ok: true, idempotent_replay: true, post: formatPost(existing, false, dev.device_hash) }, 200);
      }

      const ts = nowSec();
      const today = Math.floor(ts / 86400);
      const dailyCap = parseInt(env.DAILY_POST_CAP || String(DEFAULT_DAILY_POST_CAP), 10) || DEFAULT_DAILY_POST_CAP;
      const countToday = (Number(dev.posts_day) === today) ? Number(dev.posts_today) : 0;
      if (countToday >= dailyCap) {
        return jsonResponse({ error: 'daily_rate_limit', max_per_day: dailyCap }, 429);
      }
      if (!env.DISABLE_POST_COOLDOWN && Number(dev.last_post_s) > 0 && (ts - Number(dev.last_post_s)) < POST_MIN_COOLDOWN_S) {
        return jsonResponse({ error: 'cooldown_active' }, 429);
      }

      const title = sanitizeStr(body.title || body.title_snapshot, 120);
      const author = sanitizeStr(body.author || body.author_snapshot || '', 80);
      const isbn = sanitizeStr(body.isbn || '', 32);
      const category = sanitizeStr(body.category || 'văn học', 24) || 'văn học';
      const status = body.status === 'finished' ? 'finished' : 'currently_reading';
      const postKind = body.post_kind === 'quote' ? 'quote' : 'book';
      const quoteText = sanitizeStr(body.quote_text || '', 280);
      const commentary = sanitizeStr(body.commentary || body.status_quote || '', 280);
      const displayName = sanitizeStr(body.display_name || 'Một người đọc', 24) || 'Một người đọc';
      const coverRef = sanitizeStr(body.cover_ref || '', 96);

      if (!title) {
        return jsonResponse({ error: 'title_required' }, 400);
      }
      if (postKind === 'quote' && !quoteText) {
        return jsonResponse({ error: 'quote_text_required' }, 400);
      }
      if (postKind === 'book' && !commentary) {
        return jsonResponse({ error: 'title_and_commentary_required' }, 400);
      }

      const modErr = checkModeration(`${title} ${quoteText} ${commentary} ${displayName}`);
      if (modErr) {
        return jsonResponse({ error: 'moderation_rejected', detail: modErr }, 422);
      }

      const postId = `p_${ts}_${(await sha256Hex(`${dev.device_hash}:${idemKey}`)).slice(0, 12)}`;
      const bookRef = sanitizeStr(body.book_ref || '', 64) || canonicalBookRef(isbn, title, author);
      const retentionDays = parseInt(env.DEFAULT_RETENTION_DAYS || '180', 10) || 180;
      const expiresAt = ts + retentionDays * 86400;
      const season = currentSeasonId(ts);

      await env.DB.prepare(
        `INSERT INTO books (book_ref, isbn, title, author, cover_key, created_at_s)
         VALUES (?, ?, ?, ?, ?, ?)
         ON CONFLICT(book_ref) DO NOTHING`
      ).bind(bookRef, isbn, title, author, coverRef, ts).run();

      await env.DB.prepare(
        `INSERT INTO posts (
          post_id, device_hash, idempotency_key, book_ref, title_snapshot, author_snapshot, isbn,
          cover_ref, category, status, post_kind, quote_text, commentary, display_name_snapshot, season_id,
          like_count, want_count, finished_count, thanks_count, report_count,
          moderation_status, content_version, created_at_s, expires_at_s
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 0, 0, 0, 0, 0, 'active', 1, ?, ?)`
      ).bind(
        postId, dev.device_hash, idemKey, bookRef, title, author, isbn,
        coverRef, category, status, postKind, quoteText, commentary, displayName, season, ts, expiresAt
      ).run();

      await env.DB.prepare('UPDATE installations SET last_post_s = ?, posts_today = ?, posts_day = ? WHERE device_hash = ?')
        .bind(ts, countToday + 1, today, dev.device_hash).run();

      const created = await env.DB.prepare('SELECT * FROM posts WHERE post_id = ?').bind(postId).first();
      return jsonResponse({ ok: true, post: formatPost(created, false, dev.device_hash) }, 201);
    }

    // Post actions: like, unlike, react, report, delete
    if (path.startsWith('/v1/posts/')) {
      const rest = path.slice('/v1/posts/'.length);
      const parts = rest.split('/').filter(Boolean);
      const postId = parts[0];
      const sub = parts[1] || '';

      const dev = await authDevice(request, env);
      if (!dev) return jsonResponse({ error: 'unauthorized' }, 401);

      const post = await env.DB.prepare("SELECT * FROM posts WHERE post_id = ? AND moderation_status != 'deleted'").bind(postId).first();
      if (!post) return jsonResponse({ error: 'post_not_found' }, 404);

      if (sub === 'like' && (method === 'POST' || method === 'DELETE')) {
        if (method === 'POST') {
          const exists = await env.DB.prepare('SELECT 1 FROM post_likes WHERE post_id = ? AND device_hash = ?')
            .bind(postId, dev.device_hash).first();
          if (!exists) {
            await env.DB.prepare('INSERT INTO post_likes (post_id, device_hash, created_at_s) VALUES (?, ?, ?)')
              .bind(postId, dev.device_hash, nowSec()).run();
            await env.DB.prepare('UPDATE posts SET like_count = like_count + 1 WHERE post_id = ?').bind(postId).run();
          }
          return jsonResponse({ ok: true, liked_by_me: true });
        } else {
          const exists = await env.DB.prepare('SELECT 1 FROM post_likes WHERE post_id = ? AND device_hash = ?')
            .bind(postId, dev.device_hash).first();
          if (exists) {
            await env.DB.prepare('DELETE FROM post_likes WHERE post_id = ? AND device_hash = ?')
              .bind(postId, dev.device_hash).run();
            await env.DB.prepare('UPDATE posts SET like_count = CASE WHEN like_count > 0 THEN like_count - 1 ELSE 0 END WHERE post_id = ?').bind(postId).run();
          }
          return jsonResponse({ ok: true, liked_by_me: false });
        }
      }

      if (sub === 'react' && method === 'POST') {
        let body = {};
        try { body = await readJson(request, 512); } catch { return jsonResponse({ error: 'invalid_json' }, 400); }
        const reaction = String(body.reaction || '');
        if (!VALID_REACTIONS.has(reaction)) return jsonResponse({ error: 'invalid_reaction' }, 400);
        const exists = await env.DB.prepare('SELECT 1 FROM post_reactions WHERE post_id = ? AND device_hash = ? AND reaction = ?')
          .bind(postId, dev.device_hash, reaction).first();
        if (!exists) {
          await env.DB.prepare('INSERT INTO post_reactions (post_id, device_hash, reaction, created_at_s) VALUES (?, ?, ?, ?)')
            .bind(postId, dev.device_hash, reaction, nowSec()).run();
          const col = reaction === 'want_to_read' ? 'want_count' : reaction === 'finished' ? 'finished_count' : 'thanks_count';
          await env.DB.prepare(`UPDATE posts SET ${col} = ${col} + 1 WHERE post_id = ?`).bind(postId).run();
        }
        return jsonResponse({ ok: true, reaction });
      }

      if (sub === 'report' && method === 'POST') {
        let body = {};
        try { body = await readJson(request, 512); } catch { return jsonResponse({ error: 'invalid_json' }, 400); }
        const reason = sanitizeStr(body.reason || 'inappropriate', 64);
        const exists = await env.DB.prepare('SELECT 1 FROM reports WHERE post_id = ? AND reporter_hash = ?')
          .bind(postId, dev.device_hash).first();
        if (!exists) {
          const rid = `rep_${nowSec()}_${(await sha256Hex(`${postId}:${dev.device_hash}`)).slice(0, 8)}`;
          await env.DB.prepare('INSERT INTO reports (report_id, post_id, reporter_hash, reason, created_at_s) VALUES (?, ?, ?, ?, ?)')
            .bind(rid, postId, dev.device_hash, reason, nowSec()).run();
          const newCount = Number(post.report_count || 0) + 1;
          const threshold = parseInt(env.AUTO_HIDE_REPORT_THRESHOLD || '3', 10) || 3;
          const nextMod = newCount >= threshold ? 'hidden' : post.moderation_status;
          await env.DB.prepare('UPDATE posts SET report_count = ?, moderation_status = ? WHERE post_id = ?')
            .bind(newCount, nextMod, postId).run();
          await env.DB.prepare('INSERT INTO audit_log (audit_id, action, target_id, meta_json, created_at_s) VALUES (?, ?, ?, ?, ?)')
            .bind(`aud_${rid}`, 'report_post', postId, JSON.stringify({ reason, auto_hidden: nextMod === 'hidden' }), nowSec()).run();
        }
        return jsonResponse({ ok: true });
      }

      if (!sub && method === 'DELETE') {
        if (post.device_hash !== dev.device_hash) {
          return jsonResponse({ error: 'forbidden_not_owner' }, 403);
        }
        await env.DB.prepare("UPDATE posts SET moderation_status = 'deleted' WHERE post_id = ?").bind(postId).run();
        return jsonResponse({ ok: true, deleted: true });
      }
    }

    // Moderation & Retention Sweep (Admin secret required)
    if (method === 'POST' && path.startsWith('/v1/admin/')) {
      const adminSecret = env.ADMIN_SECRET || 'zonhand_dev_admin';
      if ((request.headers.get('x-admin-secret') || '') !== adminSecret) {
        return jsonResponse({ error: 'admin_unauthorized' }, 403);
      }
      if (path === '/v1/admin/moderation' || path === '/v1/admin/takedown') {
        const body = await readJson(request, 1024);
        const postId = sanitizeStr(body.post_id || '', 64);
        const state = body.state === 'active' ? 'active' : 'hidden';
        await env.DB.prepare('UPDATE posts SET moderation_status = ? WHERE post_id = ?').bind(state, postId).run();
        await env.DB.prepare('INSERT INTO audit_log (audit_id, action, target_id, meta_json, created_at_s) VALUES (?, ?, ?, ?, ?)')
          .bind(`aud_td_${nowSec()}`, 'admin_moderation', postId, JSON.stringify({ state, reason: sanitizeStr(body.reason || 'policy', 64) }), nowSec()).run();
        return jsonResponse({ ok: true, post_id: postId, state });
      }
      if (path === '/v1/admin/retention-sweep') {
        const ts = nowSec();
        await env.DB.prepare('DELETE FROM posts WHERE expires_at_s <= ?').bind(ts).run();
        return jsonResponse({ ok: true, swept_before: ts });
      }
    }

    return jsonResponse({ error: 'not_found' }, 404);
  },
};
