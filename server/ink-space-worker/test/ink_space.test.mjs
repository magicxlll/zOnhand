import assert from 'node:assert/strict';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import worker from '../src/worker.js';
import { createLocalEnv } from '../src/local_d1_r2.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const SCHEMA = path.join(__dirname, '..', 'migrations', '0001_init.sql');

function mkReq(p, opts = {}) {
  return new Request(`https://ink.example${p}`, {
    method: opts.method || 'GET',
    headers: opts.headers || {},
    body: opts.body,
  });
}

test('Ink Space worker: bootstrap, post, idempotency, like, react, report auto-hide, privacy 404, covers & cleanup', async () => {
  const local = createLocalEnv({ schemaSqlPath: SCHEMA, disableCooldown: true });
  const env = local.env;

  // 1. Forbidden v1 endpoints must return 404
  for (const p of ['/v1/users/abc', '/v1/profiles/1', '/v1/follow', '/v1/dm', '/v1/search/users?q=a']) {
    const r = await worker.fetch(mkReq(p), env);
    assert.equal(r.status, 404, `Expected 404 for ${p}`);
  }

  // 2. Bootstrap 2 devices (drifting + fixed alias)
  const b1 = await worker.fetch(mkReq('/v1/bootstrap', {
    method: 'POST',
    body: JSON.stringify({ installation_secret: 'dev_secret_alpha_01', display_name: 'Lữ khách 12' }),
  }), env);
  assert.equal(b1.status, 200);
  const d1 = await b1.json();
  assert.ok(d1.token);

  const b2 = await worker.fetch(mkReq('/v1/devices/register', {
    method: 'POST',
    body: JSON.stringify({ installation_secret: 'dev_secret_beta_02', display_name: 'Hạc Giấy' }),
  }), env);
  const d2 = await b2.json();

  // 3. Cover R2 upload & ETag 304
  const fakeCover = new Uint8Array([0xAA, 0x55, 0x0F, 0xF0, 1, 2, 3, 4]);
  const cPut = await worker.fetch(mkReq('/v1/covers/bk_demo.bin', {
    method: 'PUT',
    headers: { authorization: `Bearer ${d1.token}` },
    body: fakeCover,
  }), env);
  assert.equal(cPut.status, 200);
  const cGet = await worker.fetch(mkReq('/v1/covers/bk_demo.bin'), env);
  assert.equal(cGet.status, 200);
  const etag = cGet.headers.get('etag');
  assert.ok(etag);
  const c304 = await worker.fetch(mkReq('/v1/covers/bk_demo.bin', {
    headers: { 'if-none-match': etag },
  }), env);
  assert.equal(c304.status, 304);

  // 4. Create post + idempotent replay
  const pRes = await worker.fetch(mkReq('/v1/posts', {
    method: 'POST',
    headers: {
      authorization: `Bearer ${d1.token}`,
      'idempotency-key': 'idem-post-1',
    },
    body: JSON.stringify({
      title: 'Dế Mèn Phiêu Lưu Ký',
      author: 'Tô Hoài',
      isbn: '9786042100001',
      category: 'thiếu nhi',
      status: 'finished',
      commentary: 'Một chương mở đầu giàu sức sống trên giấy E-Ink.',
      display_name: 'Lữ khách 12',
      cover_ref: 'bk_demo.bin',
    }),
  }), env);
  assert.equal(pRes.status, 201);
  const pData = await pRes.json();
  const postId = pData.post.post_id;
  assert.equal(pData.post.title_snapshot, 'Dế Mèn Phiêu Lưu Ký');

  const pReplay = await worker.fetch(mkReq('/v1/posts', {
    method: 'POST',
    headers: {
      authorization: `Bearer ${d1.token}`,
      'idempotency-key': 'idem-post-1',
    },
    body: JSON.stringify({
      title: 'Dế Mèn Phiêu Lưu Ký',
      commentary: 'Replay must not double insert',
    }),
  }), env);
  assert.equal(pReplay.status, 200);
  assert.equal((await pReplay.json()).post.post_id, postId);

  // 5. Reject external URL spam
  const modRes = await worker.fetch(mkReq('/v1/posts', {
    method: 'POST',
    headers: { authorization: `Bearer ${d1.token}`, 'idempotency-key': 'idem-spam' },
    body: JSON.stringify({ title: 'Test', commentary: 'Click https://spam.com/abc ngay!' }),
  }), env);
  assert.equal(modRes.status, 422);

  // 6. Like + React + Book posts + ETag 304 on feed
  const lk = await worker.fetch(mkReq(`/v1/posts/${postId}/like`, {
    method: 'POST',
    headers: { authorization: `Bearer ${d2.token}` },
  }), env);
  assert.equal(lk.status, 200);
  const rx = await worker.fetch(mkReq(`/v1/posts/${postId}/react`, {
    method: 'POST',
    headers: { authorization: `Bearer ${d2.token}` },
    body: JSON.stringify({ reaction: 'want_to_read' }),
  }), env);
  assert.equal(rx.status, 200);

  const feed1 = await worker.fetch(mkReq('/v1/feed?mode=new&limit=20', {
    headers: { authorization: `Bearer ${d2.token}` },
  }), env);
  assert.equal(feed1.status, 200);
  const feedEtag = feed1.headers.get('etag');
  const feedJson = await feed1.json();
  assert.equal(feedJson.posts.length, 1);
  assert.equal(feedJson.posts[0].like_count, 1);
  assert.equal(feedJson.posts[0].want_count, 1);
  assert.equal(feedJson.posts[0].liked_by_me, true);
  assert.equal('device_hash' in feedJson.posts[0], false);

  const feed304 = await worker.fetch(mkReq('/v1/feed?mode=new&limit=20', {
    headers: { authorization: `Bearer ${d2.token}`, 'if-none-match': feedEtag },
  }), env);
  assert.equal(feed304.status, 304);

  // 7. Report threshold = 3 hides post automatically
  for (let i = 3; i <= 5; i++) {
    const bx = await (await worker.fetch(mkReq('/v1/bootstrap', {
      method: 'POST',
      body: JSON.stringify({ installation_secret: `reporter_secret_${i}` }),
    }), env)).json();
    await worker.fetch(mkReq(`/v1/posts/${postId}/report`, {
      method: 'POST',
      headers: { authorization: `Bearer ${bx.token}` },
      body: JSON.stringify({ reason: 'spam' }),
    }), env);
  }
  const feedAfterReport = await (await worker.fetch(mkReq('/v1/feed?mode=new'), env)).json();
  assert.equal(feedAfterReport.posts.length, 0);

  // 8. Non-owner DELETE must 403
  const delWrong = await worker.fetch(mkReq(`/v1/posts/${postId}`, {
    method: 'DELETE',
    headers: { authorization: `Bearer ${d2.token}` },
  }), env);
  assert.equal(delWrong.status, 403);

  // 9. Owner DELETE works
  const delOwn = await worker.fetch(mkReq(`/v1/posts/${postId}`, {
    method: 'DELETE',
    headers: { authorization: `Bearer ${d1.token}` },
  }), env);
  assert.equal(delOwn.status, 200);

  local.close();
});
