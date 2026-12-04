// SPDX-License-Identifier: Apache-2.0
import assert from 'node:assert/strict';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import worker from '../src/worker.js';
import { createLocalEnv } from '../src/local_d1_r2.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const SCHEMA = path.join(__dirname, '..', 'migrations', '0001_init.sql');

async function call(env, method, urlPath, body, headers = {}) {
  const req = new Request(`https://ink.zonhand.local${urlPath}`, {
    method,
    headers: {
      ...(body !== undefined ? { 'content-type': 'application/json' } : {}),
      ...headers,
    },
    body: body !== undefined ? (typeof body === 'string' ? body : JSON.stringify(body)) : undefined,
  });
  const res = await worker.fetch(req, env);
  const text = await res.text();
  let json = null;
  try { json = text ? JSON.parse(text) : null; } catch { json = text; }
  return { status: res.status, headers: res.headers, json };
}

test('Privacy: forbidden user/profile/owner routes always return 404', async () => {
  const local = createLocalEnv({ schemaSqlPath: SCHEMA });
  for (const p of ['/v1/users/u1', '/v1/users/search', '/v1/profiles/me', '/v1/follow', '/v1/dm', '/v1/feed?owner=abc']) {
    const r = await call(local.env, 'GET', p);
    assert.equal(r.status, 404, `Expected 404 on ${p}`);
  }
  local.close();
});

test('Bootstrap, auth refresh, book post & quote post sharing, idempotency, like, react, report, delete', async () => {
  const local = createLocalEnv({ schemaSqlPath: SCHEMA, disableCooldown: true });

  const b1 = await call(local.env, 'POST', '/v1/bootstrap', {
    installation_secret: 'secret_device_alpha_01',
    display_name: 'Người đọc đêm',
  });
  assert.equal(b1.status, 200);
  assert.ok(b1.json.token);
  assert.equal(b1.json.account_id, undefined);

  const authH = { authorization: `Bearer ${b1.json.token}` };

  // Create book post with idempotency key
  const p1 = await call(local.env, 'POST', '/v1/posts', {
    title: 'Dế Mèn Phiêu Lưu Ký',
    author: 'Tô Hoài',
    category: 'Văn học',
    status: 'currently_reading',
    post_kind: 'book',
    commentary: 'Một chương sách bình yên trên màn hình mực điện tử.',
    display_name: 'Người đọc đêm',
  }, { ...authH, 'idempotency-key': 'idem-book-1' });
  assert.equal(p1.status, 201);
  assert.equal(p1.json.post.post_kind, 'book');
  assert.equal(p1.json.post.is_mine, true);
  assert.equal(p1.json.post.device_hash, undefined);
  assert.equal(p1.json.post.account_id, undefined);

  // Replay with same idempotency-key returns 200 without duplicating
  const p1Replay = await call(local.env, 'POST', '/v1/posts', {
    title: 'Dế Mèn Phiêu Lưu Ký',
    author: 'Tô Hoài',
    post_kind: 'book',
    commentary: 'Một chương sách bình yên trên màn hình mực điện tử.',
  }, { ...authH, 'idempotency-key': 'idem-book-1' });
  assert.equal(p1Replay.status, 200);
  assert.equal(p1Replay.json.idempotent_replay, true);

  // Create quote post
  const q1 = await call(local.env, 'POST', '/v1/posts', {
    title: 'Dế Mèn Phiêu Lưu Ký',
    author: 'Tô Hoài',
    category: 'Văn học',
    status: 'currently_reading',
    post_kind: 'quote',
    quote_text: 'Tôi sống độc lập từ thuở bé. Ấy là tục lệ lâu đời trong họ nhà dế chúng tôi.',
    commentary: 'Câu mở đầu gợi cảm giác tự do mạnh mẽ.',
    display_name: 'Bạn đọc ẩn danh',
  }, { ...authH, 'idempotency-key': 'idem-quote-1' });
  assert.equal(q1.status, 201);
  assert.equal(q1.json.post.post_kind, 'quote');
  assert.ok(q1.json.post.quote_text.includes('Tôi sống độc lập'));

  // Feed limit bounded <= 8
  const feed = await call(local.env, 'GET', '/v1/feed?mode=new&limit=50', undefined, authH);
  assert.equal(feed.status, 200);
  assert.equal(feed.json.posts.length, 2);

  // Quote-only filter
  const quoteFeed = await call(local.env, 'GET', '/v1/feed?mode=quote&limit=8', undefined, authH);
  assert.equal(quoteFeed.status, 200);
  assert.equal(quoteFeed.json.posts.length, 1);
  assert.equal(quoteFeed.json.posts[0].post_kind, 'quote');

  // Book posts lookup
  const bkFeed = await call(local.env, 'GET', `/v1/books/${encodeURIComponent(p1.json.post.book_ref)}/posts`, undefined, authH);
  assert.equal(bkFeed.status, 200);
  assert.equal(bkFeed.json.posts.length, 2);

  // Like & Unlike idempotency
  const postId = p1.json.post.post_id;
  await call(local.env, 'POST', `/v1/posts/${postId}/like`, {}, authH);
  await call(local.env, 'POST', `/v1/posts/${postId}/like`, {}, authH);
  let checkFeed = await call(local.env, 'GET', '/v1/feed?limit=8', undefined, authH);
  let found = checkFeed.json.posts.find((x) => x.post_id === postId);
  assert.equal(found.like_count, 1);
  assert.equal(found.liked_by_me, true);

  await call(local.env, 'DELETE', `/v1/posts/${postId}/like`, undefined, authH);
  checkFeed = await call(local.env, 'GET', '/v1/feed?limit=8', undefined, authH);
  found = checkFeed.json.posts.find((x) => x.post_id === postId);
  assert.equal(found.like_count, 0);
  assert.equal(found.liked_by_me, false);

  // Bounded reaction
  const reactRes = await call(local.env, 'POST', `/v1/posts/${postId}/react`, { reaction: 'want_to_read' }, authH);
  assert.equal(reactRes.status, 200);

  // Auth refresh rotates token and invalidates old token
  const ref = await call(local.env, 'POST', '/v1/auth/refresh', {}, authH);
  assert.equal(ref.status, 200);
  assert.ok(ref.json.token && ref.json.token !== b1.json.token);
  const oldDel = await call(local.env, 'DELETE', `/v1/posts/${postId}`, undefined, authH);
  assert.equal(oldDel.status, 401);

  const newAuthH = { authorization: `Bearer ${ref.json.token}` };
  const newDel = await call(local.env, 'DELETE', `/v1/posts/${postId}`, undefined, newAuthH);
  assert.equal(newDel.status, 200);

  local.close();
});

test('Moderation rejects external links and auto-hides after report threshold', async () => {
  const local = createLocalEnv({ schemaSqlPath: SCHEMA, disableCooldown: true, reportThreshold: '2' });

  const b1 = await call(local.env, 'POST', '/v1/bootstrap', { installation_secret: 'dev_mod_000001' });
  const b2 = await call(local.env, 'POST', '/v1/bootstrap', { installation_secret: 'dev_mod_000002' });
  const h1 = { authorization: `Bearer ${b1.json.token}` };
  const h2 = { authorization: `Bearer ${b2.json.token}` };

  const bad = await call(local.env, 'POST', '/v1/posts', {
    title: 'Test',
    commentary: 'Xem thêm tại https://spam.example.com/',
  }, h1);
  assert.equal(bad.status, 422);

  const ok = await call(local.env, 'POST', '/v1/posts', {
    title: 'Sách Hay',
    post_kind: 'quote',
    quote_text: 'Đọc một trang hay mỗi tối trước giờ ngủ.',
    commentary: 'Rất đáng suy ngẫm.',
  }, h1);
  assert.equal(ok.status, 201);
  const pid = ok.json.post.post_id;

  await call(local.env, 'POST', `/v1/posts/${pid}/report`, { reason: 'spam' }, h1);
  await call(local.env, 'POST', `/v1/posts/${pid}/report`, { reason: 'spam' }, h2);

  const feed = await call(local.env, 'GET', '/v1/feed?limit=8');
  assert.equal(feed.json.posts.length, 0);
  local.close();
});
