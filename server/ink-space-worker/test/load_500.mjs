// SPDX-License-Identifier: Apache-2.0
// Load & capacity benchmark for Spec §12: 500 accounts across 100 DAU & 500 DAU scenarios.
import assert from 'node:assert/strict';
import path from 'node:path';
import { performance } from 'node:perf_hooks';
import { fileURLToPath } from 'node:url';
import worker from '../src/worker.js';
import { createLocalEnv } from '../src/local_d1_r2.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const SCHEMA = path.join(__dirname, '..', 'migrations', '0001_init.sql');

function req(p, method = 'GET', token = null, body = null, extraHeaders = {}) {
  const headers = { ...extraHeaders };
  if (token) headers.authorization = `Bearer ${token}`;
  return new Request(`https://ink.example${p}`, {
    method,
    headers,
    body: body ? (body instanceof Uint8Array ? body : JSON.stringify(body)) : undefined,
  });
}

function percentile(sorted, p) {
  if (!sorted.length) return 0;
  const idx = Math.min(sorted.length - 1, Math.floor((p / 100) * sorted.length));
  return sorted[idx];
}

async function runScenario({ totalAccounts, activeDau, postsPerDau, feedPollsPerDau, likesPerDau }) {
  const local = createLocalEnv({ schemaSqlPath: SCHEMA, disableCooldown: true });
  const env = local.env;
  const tokens = [];

  for (let i = 0; i < totalAccounts; i++) {
    const r = await worker.fetch(req('/v1/bootstrap', 'POST', null, {
      installation_secret: `load_acct_secret_${String(i).padStart(4, '0')}`,
      display_name: i % 3 === 0 ? `Bút danh ${i}` : 'Lữ khách',
    }), env);
    assert.equal(r.status, 200);
    tokens.push((await r.json()).token);
  }

  // Upload 40 distinct covers (6 KB quantized average)
  const coverBytes = new Uint8Array(6144).fill(0xA5);
  for (let c = 0; c < 40; c++) {
    const r = await worker.fetch(req(`/v1/covers/cov_${c}.bin`, 'PUT', tokens[c], coverBytes), env);
    assert.equal(r.status, 200);
  }

  local.resetTelemetry();
  const latenciesMs = [];
  const createdPostIds = [];
  const tStart = performance.now();

  for (let u = 0; u < activeDau; u++) {
    const tok = tokens[u];
    for (let p = 0; p < postsPerDau; p++) {
      const t0 = performance.now();
      const res = await worker.fetch(req('/v1/posts', 'POST', tok, {
        title: `Sách mẫu ${(u + p) % 40}`,
        author: 'Tác giả thử nghiệm',
        category: 'văn học',
        status: (u + p) % 2 === 0 ? 'currently_reading' : 'finished',
        commentary: `Cảm nghĩ đọc ngày ${u}-${p}: Mực sắc nét, rất dễ tập trung.`,
        cover_ref: `cov_${(u + p) % 40}.bin`,
      }, { 'idempotency-key': `load_${u}_${p}` }), env);
      latenciesMs.push(performance.now() - t0);
      assert.equal(res.status, 201);
      const j = await res.json();
      createdPostIds.push(j.post.post_id);
    }
  }

  // Concurrent batch feed polls + likes + reactions
  const batchSize = 25;
  const ops = [];
  for (let u = 0; u < activeDau; u++) {
    const tok = tokens[u];
    for (let f = 0; f < feedPollsPerDau; f++) {
      ops.push(async () => {
        const t0 = performance.now();
        const r = await worker.fetch(req(`/v1/feed?mode=new&limit=20`, 'GET', tok), env);
        latenciesMs.push(performance.now() - t0);
        assert.equal(r.status, 200);
      });
    }
    for (let l = 0; l < likesPerDau && createdPostIds.length > 0; l++) {
      const pid = createdPostIds[(u * 7 + l) % createdPostIds.length];
      ops.push(async () => {
        const t0 = performance.now();
        const r = await worker.fetch(req(`/v1/posts/${pid}/like`, 'POST', tok), env);
        latenciesMs.push(performance.now() - t0);
        assert.equal(r.status, 200);
      });
    }
  }

  for (let i = 0; i < ops.length; i += batchSize) {
    await Promise.all(ops.slice(i, i + batchSize).map((fn) => fn()));
  }

  const elapsedMs = performance.now() - tStart;
  latenciesMs.sort((a, b) => a - b);

  const summary = {
    totalAccounts,
    activeDau,
    totalRequests: latenciesMs.length,
    postsCreated: createdPostIds.length,
    elapsedMs: Number(elapsedMs.toFixed(1)),
    rps: Number((latenciesMs.length / (elapsedMs / 1000)).toFixed(1)),
    p50Ms: Number(percentile(latenciesMs, 50).toFixed(2)),
    p95Ms: Number(percentile(latenciesMs, 95).toFixed(2)),
    d1ReadsPerDay: local.telemetry.d1Reads,
    d1WritesPerDay: local.telemetry.d1Writes,
    r2Ops: local.telemetry.r2Puts + local.telemetry.r2Gets,
  };
  local.close();
  return summary;
}

const s100 = await runScenario({ totalAccounts: 500, activeDau: 100, postsPerDau: 2, feedPollsPerDau: 4, likesPerDau: 3 });
const s500 = await runScenario({ totalAccounts: 500, activeDau: 500, postsPerDau: 2, feedPollsPerDau: 4, likesPerDau: 3 });

// Verify well inside Cloudflare Free Tier daily quotas (5,000,000 D1 reads/day, 100,000 D1 writes/day, 100,000 Workers req/day)
assert.ok(s100.d1ReadsPerDay < 5_000_000, 's100 D1 reads exceeded free tier');
assert.ok(s100.d1WritesPerDay < 100_000, 's100 D1 writes exceeded free tier');
assert.ok(s500.d1ReadsPerDay < 5_000_000, 's500 D1 reads exceeded free tier');
assert.ok(s500.d1WritesPerDay < 100_000, 's500 D1 writes exceeded free tier');

console.log(JSON.stringify({ scenario_100_dau: s100, scenario_500_dau: s500 }, null, 2));
