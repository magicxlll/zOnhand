// SPDX-License-Identifier: Apache-2.0
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import worker from './src/worker.js';
import { createLocalEnv } from './src/local_d1_r2.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PORT = Number(process.env.PORT || 8788);
const DATA_DIR = process.env.INK_SPACE_DATA_DIR || path.join(__dirname, '.wrangler_local');
const USE_MEMORY = process.env.INK_SPACE_MEMORY === '1';

const local = createLocalEnv({
  dbPath: USE_MEMORY ? ':memory:' : path.join(DATA_DIR, 'ink_space.sqlite'),
  r2Dir: USE_MEMORY ? null : path.join(DATA_DIR, 'r2_covers'),
  schemaSqlPath: path.join(__dirname, 'migrations', '0001_init.sql'),
  disableCooldown: process.env.INK_SPACE_DISABLE_COOLDOWN === '1',
});

if (!USE_MEMORY) {
  import('node:fs').then((fs) => {
    fs.mkdirSync(DATA_DIR, { recursive: true });
  });
}

// Re-init DB file on disk cleanly if schema wasn't created yet
const server = http.createServer(async (req, res) => {
  const chunks = [];
  for await (const chunk of req) chunks.push(chunk);
  const body = chunks.length > 0 ? Buffer.concat(chunks) : undefined;
  const fullUrl = `http://127.0.0.1:${PORT}${req.url || '/'}`;
  const webReq = new Request(fullUrl, {
    method: req.method,
    headers: req.headers,
    body: (req.method === 'GET' || req.method === 'HEAD') ? undefined : body,
  });

  try {
    const webRes = await worker.fetch(webReq, local.env);
    res.statusCode = webRes.status;
    webRes.headers.forEach((v, k) => res.setHeader(k, v));
    const ab = await webRes.arrayBuffer();
    res.end(Buffer.from(ab));
  } catch (err) {
    res.statusCode = 500;
    res.setHeader('content-type', 'application/json');
    res.end(JSON.stringify({ error: 'internal_error', detail: String(err) }));
  }
});

// Ensure data dir exists synchronously before listen
import fs from 'node:fs';
if (!USE_MEMORY) fs.mkdirSync(DATA_DIR, { recursive: true });

server.listen(PORT, '127.0.0.1', () => {
  console.log(`[ink-space-local] listening on http://127.0.0.1:${PORT}`);
});
