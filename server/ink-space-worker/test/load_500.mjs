// SPDX-License-Identifier: Apache-2.0
// Simulate 500 registered accounts and 100-DAU daily traffic against Cloudflare D1/Workers limits.
import assert from 'node:assert/strict';
import path from 'node:path';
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
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
  const res = await worker.fetch(req, env);
  const json = await res.json().catch(() => null);
  return { status: res.status, json };
}

async function main() {
  const local = createLocalEnv({ schemaSqlPath: SCHEMA, disableCooldown: true });
  const tokens = [];

  for (let i = 0; i < 500; i++) {
    const res = await call(local.env, 'POST', '/v1/bootstrap', {
      installation_secret: `load_device_${String(i).padStart(4, '0')}_secret`,
      display_name: `Bạn đọc ${i}`,
    });
    assert.equal(res.status, 200);
    tokens.push(res.json.token);
  }

  local.resetTelemetry();

  // Simulate 100 DAU: 30 posts (half book, half quote), 300 likes, 500 feed reads
  const postIds = [];
  for (let i = 0; i < 30; i++) {
    const isQuote = (i % 2) === 1;
    const res = await call(local.env, 'POST', '/v1/posts', {
      title: `Tác phẩm ${i % 10}`,
      author: `Tác giả ${i % 5}`,
      category: i % 2 === 0 ? 'Văn học' : 'Triết lý',
      status: i % 3 === 0 ? 'finished' : 'currently_reading',
      post_kind: isQuote ? 'quote' : 'book',
      quote_text: isQuote ? `Câu trích dẫn đáng nhớ số ${i} từ trang sách.` : '',
      commentary: `Cảm nhận đọc sách ngắn gọn số ${i}.`,
    }, {
      authorization: `Bearer ${tokens[i]}`,
      'idempotency-key': `load_p_${i}`,
    });
    assert.equal(res.status, 201);
    postIds.push(res.json.post.post_id);
  }

  for (let i = 0; i < 300; i++) {
    const tok = tokens[i % 100];
    const pid = postIds[i % postIds.length];
    const res = await call(local.env, 'POST', `/v1/posts/${pid}/like`, {}, { authorization: `Bearer ${tok}` });
    assert.equal(res.status, 200);
  }

  for (let i = 0; i < 500; i++) {
    const res = await call(local.env, 'GET', '/v1/feed?mode=new&limit=8', undefined, {
      authorization: `Bearer ${tokens[i % 100]}`,
    });
    assert.equal(res.status, 200);
    assert.ok(res.json.posts.length <= 8);
  }

  console.log('[load_500] 500 accounts + 100 DAU simulation PASS:', local.telemetry);
  assert.ok(local.telemetry.d1Reads < 100000, 'D1 reads far below 5M free tier');
  assert.ok(local.telemetry.d1Writes < 50000, 'D1 writes below 100k free tier');
  local.close();
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
