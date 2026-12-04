// SPDX-License-Identifier: Apache-2.0
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import worker from './src/worker.js';
import { createLocalEnv } from './src/local_d1_r2.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PORT = Number(process.env.PORT || 8788);
const DATA_DIR = process.env.INK_SPACE_DATA_DIR || path.join(__dirname, '.wrangler_local');
const USE_MEMORY = process.env.INK_SPACE_MEMORY === '1';

if (!USE_MEMORY) fs.mkdirSync(DATA_DIR, { recursive: true });

const local = createLocalEnv({
  dbPath: USE_MEMORY ? ':memory:' : path.join(DATA_DIR, 'ink_space.sqlite'),
  r2Dir: USE_MEMORY ? null : path.join(DATA_DIR, 'r2_covers'),
  schemaSqlPath: path.join(__dirname, 'migrations', '0001_init.sql'),
  disableCooldown: process.env.INK_SPACE_DISABLE_COOLDOWN === '1',
});

function seedDemoPostsIfEmpty() {
  const row = local.db.prepare('SELECT COUNT(*) AS cnt FROM posts').get();
  if (row && Number(row.cnt) > 0) return;
  const ts = Math.floor(Date.now() / 1000);
  const exp = ts + 180 * 86400;
  const seeds = [
    {
      post_id: 'seed_post_001',
      device_hash: 'seed_dev_01',
      idem: 'seed_01',
      book_ref: 'bk_de_men_001',
      title: 'Dế Mèn Phiêu Lưu Ký',
      author: 'Tô Hoài',
      category: 'Văn học',
      status: 'currently_reading',
      kind: 'quote',
      quote: 'Tôi sống độc lập từ thuở bé. Ấy là tục lệ lâu đời trong họ nhà dế chúng tôi.',
      commentary: 'Đọc lại trên màn hình mực điện tử vào sáng sớm, từng câu chữ tuổi thơ hiện lên tĩnh tại đến lạ.',
      alias: 'Người giữ trang',
      likes: 18,
      wants: 7,
      fin: 9,
      thx: 5,
      age: 420,
    },
    {
      post_id: 'seed_post_002',
      device_hash: 'seed_dev_02',
      idem: 'seed_02',
      book_ref: 'bk_hoang_tu_be_002',
      title: 'Hoàng Tử Bé',
      author: 'Antoine de Saint-Exupéry',
      category: 'Triết lý',
      status: 'finished',
      kind: 'quote',
      quote: 'Người ta chỉ nhìn thấy rõ bằng trái tim. Cái cốt yếu thì mắt thường chẳng thể thấy.',
      commentary: 'Mỗi lần đọc lại ở một tuổi khác nhau lại tìm thấy một nghĩa khác của bông hồng và con cáo.',
      alias: 'Độc giả bên đèn',
      likes: 24,
      wants: 11,
      fin: 15,
      thx: 8,
      age: 1800,
    },
    {
      post_id: 'seed_post_003',
      device_hash: 'seed_dev_03',
      idem: 'seed_03',
      book_ref: 'bk_ca_phe_cung_tony_003',
      title: 'Số Đỏ',
      author: 'Vũ Trọng Phụng',
      category: 'Văn học',
      status: 'finished',
      kind: 'book',
      quote: '',
      commentary: 'Giọng văn trào phúng sắc như dao cạo mà vẫn giữ được nhịp đọc cuốn hút từ chương đầu tới cuối.',
      alias: 'Khách tiệm sách cũ',
      likes: 12,
      wants: 5,
      fin: 6,
      thx: 4,
      age: 3600,
    },
    {
      post_id: 'seed_post_004',
      device_hash: 'seed_dev_04',
      idem: 'seed_04',
      book_ref: 'bk_thiet_ke_cuoc_doi_004',
      title: 'Tĩnh Lặng',
      author: 'Thích Nhất Hạnh',
      category: 'Triết lý',
      status: 'currently_reading',
      kind: 'book',
      quote: '',
      commentary: 'Đọc chậm mỗi tối mười trang trước khi ngủ, tắt đèn nền lạnh và giữ ánh sáng ấm dịu.',
      alias: 'Người đọc đêm',
      likes: 15,
      wants: 9,
      fin: 3,
      thx: 7,
      age: 7200,
    },
  ];
  const insertBook = local.db.prepare(
    `INSERT OR IGNORE INTO books (book_ref, isbn, title, author, cover_key, created_at_s)
     VALUES (?, '', ?, ?, '', ?)`
  );
  const insertPost = local.db.prepare(
    `INSERT INTO posts (
       post_id, device_hash, idempotency_key, book_ref, title_snapshot, author_snapshot, isbn,
       cover_ref, category, status, post_kind, quote_text, commentary, display_name_snapshot, season_id,
       like_count, want_count, finished_count, thanks_count, report_count,
       moderation_status, content_version, created_at_s, expires_at_s
     ) VALUES (?, ?, ?, ?, ?, ?, '', '', ?, ?, ?, ?, ?, ?, '2026Q4', ?, ?, ?, ?, 0, 'active', 1, ?, ?)`
  );
  for (const s of seeds) {
    insertBook.run(s.book_ref, s.title, s.author, ts - s.age);
    insertPost.run(
      s.post_id, s.device_hash, s.idem, s.book_ref, s.title, s.author,
      s.category, s.status, s.kind, s.quote, s.commentary, s.alias,
      s.likes, s.wants, s.fin, s.thx, ts - s.age, exp
    );
  }
}

if (process.env.SEED_DEMO === '1') {
  seedDemoPostsIfEmpty();
}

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

server.listen(PORT, '127.0.0.1', () => {
  console.log(`[ink-space-local] listening on http://127.0.0.1:${PORT}`);
});
