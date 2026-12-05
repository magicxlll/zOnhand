import test from "node:test";
import assert from "node:assert/strict";

import {
  normalizeTtsText,
  splitTtsChunks,
  generateSecMsGec,
  buildSsml,
  synthesizeEdgeTts,
  romanToInt,
} from "../src/edge_tts.js";
import {
  isValidDriveId,
  isUnsafeMime,
  validateMagicBytes,
  parseEmbeddedFolderHtml,
  parseDriveConfirmUrl,
  downloadDriveFile,
} from "../src/gdrive_proxy.js";
import {
  isBlockedSsrfHost,
  generateDemoComicStripBmp,
} from "../src/sources_adapter.js";
import {
  normalizeShelfHealth,
  normalizeOpdsFeed,
  normalizeOpdsGdrive,
  normalizeKosyncAuth,
} from "../src/plan_c_bridge.js";
import { createGatewayApp } from "../worker.js";
import { startLocalServer } from "../local_server.mjs";

// ---------------------------------------------------------------------------
// 1. Edge TTS Normalizer, Chunker, Sec-MS-GEC, SSML & Synthesis
// ---------------------------------------------------------------------------

test("Edge TTS: romanToInt & Vietnamese text normalizer", () => {
  assert.equal(romanToInt("IV"), 4);
  assert.equal(romanToInt("IX"), 9);
  assert.equal(romanToInt("XIV"), 14);
  assert.equal(romanToInt("INVALID"), null);

  const raw =
    `<p>[IMG:cover.jpg] Chương IV: TS. Nguyễn và PGS. Trần tại NXB Trẻ.</p>` +
    `<script>alert('xss')</script>` +
    ` Xem thêm https://example.com/doc?id=123 hoặc www.demo.vn v.v.`;

  const normalized = normalizeTtsText(raw);
  assert.ok(!normalized.includes("[IMG"));
  assert.ok(!normalized.includes("<p>"));
  assert.ok(!normalized.includes("alert"));
  assert.ok(!normalized.includes("https://"));
  assert.ok(!normalized.includes("www.demo.vn"));
  assert.ok(normalized.includes("Chương 4:"));
  assert.ok(normalized.includes("Tiến sĩ Nguyễn"));
  assert.ok(normalized.includes("Phó giáo sư Trần"));
  assert.ok(normalized.includes("Nhà xuất bản Trẻ"));
  assert.ok(normalized.includes("vân vân"));
});

test("Edge TTS: splitTtsChunks enforces <= 240 chars per chunk", () => {
  const longText = Array.from(
    { length: 18 },
    (_, i) => `Câu số ${i + 1} kể về hành trình đọc sách trên màn hình mực điện tử rất dễ chịu.`
  ).join(" ");

  const chunks = splitTtsChunks(longText, 240);
  assert.ok(chunks.length >= 4);
  for (const chunk of chunks) {
    assert.ok(chunk.length > 0 && chunk.length <= 240, `Chunk too long: ${chunk.length}`);
  }
});

test("Edge TTS: generateSecMsGec aligns 5-minute windows & builds escaped SSML", async () => {
  // 2026-01-01T00:01:00Z and 2026-01-01T00:04:30Z fall in the same 5-minute bucket
  const t1 = Date.UTC(2026, 0, 1, 0, 1, 0);
  const t2 = Date.UTC(2026, 0, 1, 0, 4, 30);
  const t3 = Date.UTC(2026, 0, 1, 0, 6, 0);

  const g1 = await generateSecMsGec(t1);
  const g2 = await generateSecMsGec(t2);
  const g3 = await generateSecMsGec(t3);

  assert.match(g1, /^[0-9A-F]{64}$/);
  assert.equal(g1, g2);
  assert.notEqual(g1, g3);

  const ssml = buildSsml({
    text: `Đọc "Chương 1" & <test>`,
    voice: "vi-VN-NamMinhNeural",
    rate: "+10%",
    pitch: "-5Hz",
  });
  assert.ok(ssml.includes("xml:lang='vi-VN'"));
  assert.ok(ssml.includes("voice name='vi-VN-NamMinhNeural'"));
  assert.ok(ssml.includes("rate='+10%'"));
  assert.ok(ssml.includes("&amp; &lt;test&gt;"));
});

test("Edge TTS: mock synthesis and WebSocket binary frame parsing", async () => {
  const mockRes = await synthesizeEdgeTts({
    text: "Chương II: Xin chào zOnhand.",
    voice: "vi-VN-HoaiMyNeural",
    mock: true,
  });
  assert.equal(mockRes.contentType, "audio/mpeg");
  assert.equal(mockRes.mock, true);
  assert.equal(mockRes.audio[0], 0xff);
  assert.equal(mockRes.audio[1], 0xf3);

  // Mock WebSocket returning 1 binary audio frame + turn.end
  class FakeEdgeWebSocket extends EventTarget {
    constructor() {
      super();
      this.readyState = 0;
      setTimeout(() => {
        this.readyState = 1;
        this.dispatchEvent(new Event("open"));
      }, 5);
    }
    send(msg) {
      if (String(msg).includes("Path:ssml")) {
        const header = new TextEncoder().encode("Path:audio\r\nContent-Type:audio/mpeg\r\n\r\n");
        const mp3 = new Uint8Array([0xff, 0xf3, 0x64, 0xc4, 0x01, 0x02]);
        const frame = new Uint8Array(2 + header.length + mp3.length);
        frame[0] = (header.length >> 8) & 0xff;
        frame[1] = header.length & 0xff;
        frame.set(header, 2);
        frame.set(mp3, 2 + header.length);
        this.dispatchEvent(new MessageEvent("message", { data: frame.buffer }));
        this.dispatchEvent(
          new MessageEvent("message", { data: "Path:turn.end\r\nContent-Type:application/json\r\n\r\n{}" })
        );
      }
    }
    close() {
      this.readyState = 3;
    }
  }

  const wsRes = await synthesizeEdgeTts({
    text: "Thử nghiệm luồng âm thanh WebSocket.",
    voice: "en-US-AriaNeural",
    wsFactory: FakeEdgeWebSocket,
  });
  assert.equal(wsRes.mock, false);
  assert.deepEqual(Array.from(wsRes.audio), [0xff, 0xf3, 0x64, 0xc4, 0x01, 0x02]);
});

// ---------------------------------------------------------------------------
// 2. Google Drive Proxy: Validation, Folder Parser, Confirm Flow, Magic Bytes
// ---------------------------------------------------------------------------

test("Google Drive: ID validation, unsafe MIME, and Magic Bytes", () => {
  assert.equal(isValidDriveId("1AbCdEfGhIjKlMnOpQrStUvWxYz"), true);
  assert.equal(isValidDriveId("../etc/passwd"), false);
  assert.equal(isValidDriveId("short"), false);

  assert.equal(isUnsafeMime("text/html; charset=utf-8"), true);
  assert.equal(isUnsafeMime("image/svg+xml"), true);
  assert.equal(isUnsafeMime("application/javascript"), true);
  assert.equal(isUnsafeMime("application/epub+zip"), false);
  assert.equal(isUnsafeMime("application/pdf"), false);

  assert.deepEqual(validateMagicBytes(new Uint8Array([0x50, 0x4b, 0x03, 0x04, 0x14])), {
    valid: true,
    format: "zip",
  });
  assert.deepEqual(validateMagicBytes(new TextEncoder().encode("%PDF-1.7\n")), {
    valid: true,
    format: "pdf",
  });

  // PalmDB MOBI magic at offset 60
  const mobi = new Uint8Array(72);
  mobi.set(new TextEncoder().encode("BOOKMOBI"), 60);
  assert.deepEqual(validateMagicBytes(mobi), { valid: true, format: "mobi" });

  // Invalid / HTML spoofed bytes
  assert.equal(validateMagicBytes(new TextEncoder().encode("<html>bad</html>")).valid, false);
});

test("Google Drive: embeddedfolderview parser & >25MB confirm token download", async () => {
  const sampleFolderHtml = `
    <html><body>
      <div class="flip-entry" id="entry-1FolderFileIdABCDEF123">
        <div class="flip-entry-title">Kiem_Lai_Tap_1.epub</div>
        <div class="flip-entry-info">3.2 MB</div>
      </div>
      <div class="flip-entry" id="entry-2FolderFileIdXYZ789012">
        <div class="flip-entry-title">Truyen_Tranh_Eink.cbz</div>
        <div class="flip-entry-info">28.5 MB</div>
      </div>
    </body></html>
  `;

  const parsed = parseEmbeddedFolderHtml(sampleFolderHtml, "1SampleFolderId987654");
  assert.equal(parsed.success, true);
  assert.equal(parsed.files.length, 2);
  assert.deepEqual(parsed.files[0], {
    id: "1FolderFileIdABCDEF123",
    name: "Kiem_Lai_Tap_1.epub",
    ext: "epub",
    sizeHint: "3.2 MB",
  });
  assert.equal(parsed.files[1].ext, "cbz");

  const confirmHtml = `
    <form id="download-form" action="https://drive.usercontent.google.com/download" method="get">
      <input type="hidden" name="id" value="1BigFileIdABCDEF12345">
      <input type="hidden" name="export" value="download">
      <input type="hidden" name="confirm" value="t">
      <input type="hidden" name="uuid" value="uuid-12345">
    </form>
  `;
  const confirmUrl = parseDriveConfirmUrl(confirmHtml, "1BigFileIdABCDEF12345");
  assert.ok(confirmUrl.includes("confirm=t"));
  assert.ok(confirmUrl.includes("uuid=uuid-12345"));

  // Simulate 2-step Drive >25MB download with Set-Cookie forwarding
  let step = 0;
  let capturedCookie = "";
  const mockFetch = async (_url, init = {}) => {
    step += 1;
    if (step === 1) {
      return new Response(confirmHtml, {
        status: 200,
        headers: {
          "Content-Type": "text/html; charset=utf-8",
          "Set-Cookie": "NID=abc123; Path=/; HttpOnly",
        },
      });
    }
    capturedCookie = init.headers?.Cookie || "";
    const payload = new Uint8Array(80);
    payload.set([0x50, 0x4b, 0x03, 0x04, 0x14, 0x00], 0);
    return new Response(payload, {
      status: 200,
      headers: {
        "Content-Type": "application/epub+zip",
        "Content-Length": "80",
      },
    });
  };

  const dl = await downloadDriveFile("1BigFileIdABCDEF12345", { fetchFn: mockFetch });
  assert.equal(dl.status, 200);
  assert.equal(dl.format, "zip");
  assert.equal(capturedCookie, "NID=abc123");
  const outBytes = new Uint8Array(await new Response(dl.body).arrayBuffer());
  assert.equal(outBytes.byteLength, 80);

  // Reject unsafe MIME (SVG)
  await assert.rejects(
    () =>
      downloadDriveFile("1SvgFileIdABCDEF12345", {
        fetchFn: async () =>
          new Response("<svg></svg>", {
            status: 200,
            headers: { "Content-Type": "image/svg+xml" },
          }),
      }),
    (err) => err.status === 415 && err.code === "UNSAFE_MIME"
  );
});

// ---------------------------------------------------------------------------
// 3. SSRF Protection & Comic Strip Image Generation
// ---------------------------------------------------------------------------

test("Sources: strict SSRF host/port blocking", () => {
  const blocked = [
    "http://localhost/api",
    "http://127.0.0.1/secret",
    "http://10.0.0.5/admin",
    "http://172.16.0.1/internal",
    "http://172.31.255.4/internal",
    "http://192.168.1.50/router",
    "http://169.254.169.254/latest/meta-data/",
    "http://[::1]/",
    "http://[::ffff:127.0.0.1]/",
    "http://[fd00::1]/",
    "http://[fc00::1]/",
    "http://[fe80::1]/",
    "https://example.com:8080/wp-json",
    "http://example.com:22/",
    "file:///etc/passwd",
  ];
  for (const target of blocked) {
    assert.equal(isBlockedSsrfHost(target), true, `Expected SSRF block for: ${target}`);
  }

  const allowed = [
    "https://example.com/wp-json/wp/v2/posts",
    "http://public-novel.example.org:80/ch1",
    "https://public-novel.example.org:443/ch2",
    "https://172.32.0.1/public-ok",
  ];
  for (const target of allowed) {
    assert.equal(isBlockedSsrfHost(target), false, `Expected SSRF allow for: ${target}`);
  }
});

test("Sources: pure JS 4-bit grayscale BMP comic strip generator", () => {
  const bmp = generateDemoComicStripBmp({ page: 1, width: 684, height: 120, bpp: 4 });
  assert.equal(bmp[0], 0x42); // 'B'
  assert.equal(bmp[1], 0x4d); // 'M'

  const view = new DataView(bmp.buffer);
  const declaredSize = view.getUint32(2, true);
  const pixelOffset = view.getUint32(10, true);
  const biWidth = view.getInt32(18, true);
  const biHeight = view.getInt32(22, true);
  const biBitCount = view.getUint16(28, true);

  assert.equal(declaredSize, bmp.byteLength);
  assert.equal(pixelOffset, 14 + 40 + 16 * 4);
  assert.equal(biWidth, 684);
  assert.equal(biHeight, 120);
  assert.equal(biBitCount, 4);
});

// ---------------------------------------------------------------------------
// 4. Plan C Bridge Normalization (Z-Truyen shelf_server.dart)
// ---------------------------------------------------------------------------

test("Plan C Bridge: normalizes /api/health, /opds/*, /opds/gdrive, /kosync/users/auth", () => {
  const health = normalizeShelfHealth({
    status: "ok",
    app: "Z-Truyen Mobile",
    version: "2.4.0",
    sources: ["truyenfull", "nettruyen"],
  });
  assert.equal(health.ok, true);
  assert.equal(health.mode, "plan-c-lan-bridge");
  assert.equal(health.bridge.sourcesCount, 2);

  const opdsXml = `<?xml version="1.0" encoding="UTF-8"?>
    <feed xmlns="http://www.w3.org/2005/Atom">
      <title>Z-Truyen LAN Library</title>
      <entry>
        <id>urn:book:42</id>
        <title>Đại Phụng Đả Canh Nhân</title>
        <author><name>Mại Báo Tiểu Lang Quân</name></author>
        <summary>Truyện tiên hiệp phá án</summary>
        <link rel="http://opds-spec.org/image" type="image/jpeg" href="http://192.168.1.50:8080/cover/42.jpg"/>
        <link rel="http://opds-spec.org/acquisition" type="application/epub+zip" href="http://192.168.1.50:8080/book/42.epub"/>
      </entry>
    </feed>`;

  const books = normalizeOpdsFeed(opdsXml);
  assert.equal(books.success, true);
  assert.equal(books.books.length, 1);
  assert.equal(books.books[0].title, "Đại Phụng Đả Canh Nhân");
  assert.equal(books.books[0].author, "Mại Báo Tiểu Lang Quân");
  assert.equal(books.books[0].url, "http://192.168.1.50:8080/book/42.epub");
  assert.equal(books.books[0].cover, "http://192.168.1.50:8080/cover/42.jpg");

  const gdrive = normalizeOpdsGdrive({
    folderId: "1LanDriveFolder123",
    files: [{ id: "1FileIdAbcDefGh123", name: "Sach_Hay.epub", size: "1.8 MB" }],
  });
  assert.equal(gdrive.success, true);
  assert.equal(gdrive.files[0].ext, "epub");
  assert.equal(gdrive.files[0].sizeHint, "1.8 MB");

  const authOk = normalizeKosyncAuth({ authorized: true, username: "reader01" }, 200);
  assert.equal(authOk.authorized, true);
  assert.equal(authOk.username, "reader01");

  const authFail = normalizeKosyncAuth({ message: "Invalid key" }, 401);
  assert.equal(authFail.authorized, false);
});

// ---------------------------------------------------------------------------
// 5. Full Router Integration + Local Node HTTP Server Smoke Test
// ---------------------------------------------------------------------------

test("Gateway Router: all /api/eink/*, /api/gdrive/*, SSRF, CORS & Plan C routes", async () => {
  const mockFetch = async (url) => {
    const u = String(url);
    if (u.startsWith("http://192.168.1.50:8080/api/health")) {
      return new Response(JSON.stringify({ status: "ok", version: "3.0.0", sources: ["a"] }), {
        headers: { "Content-Type": "application/json" },
      });
    }
    if (u.startsWith("https://drive.google.com/embeddedfolderview")) {
      return new Response(
        `<div class="flip-entry" id="entry-1TestFileId123456"><div class="flip-entry-title">Demo.pdf</div></div>`,
        { status: 200, headers: { "Content-Type": "text/html" } }
      );
    }
    return new Response("Not found", { status: 404 });
  };

  const app = createGatewayApp({
    fetchFn: mockFetch,
    bridgeBaseUrl: "http://192.168.1.50:8080",
  });

  // CORS preflight
  const preflight = await app.fetch(new Request("http://localhost/api/eink/books", { method: "OPTIONS" }));
  assert.equal(preflight.status, 204);
  assert.equal(preflight.headers.get("access-control-allow-origin"), "*");

  // Health & Sources
  const health = await (await app.fetch(new Request("http://localhost/api/eink/health"))).json();
  assert.equal(health.ok, true);
  assert.equal(health.service, "zhub-eink-gateway");

  const sources = await (await app.fetch(new Request("http://localhost/api/eink/sources"))).json();
  assert.ok(sources.sources.some((s) => s.id === "demo_ztruyen"));

  // Demo books -> book -> chapter
  const books = await (
    await app.fetch(new Request("http://localhost/api/eink/books?source=demo_ztruyen&q=Kiếm"))
  ).json();
  assert.equal(books.books.length, 1);
  assert.equal(books.books[0].id, "demo-kiem-lai");

  const book = await (
    await app.fetch(
      new Request(
        `http://localhost/api/eink/book?source=demo_ztruyen&url=${encodeURIComponent(books.books[0].url)}`
      )
    )
  ).json();
  assert.equal(book.book.chapters.length, 3);

  const chapter = await (
    await app.fetch(
      new Request(
        `http://localhost/api/eink/chapter?source=demo_ztruyen&url=${encodeURIComponent(
          book.book.chapters[0].url
        )}`
      )
    )
  ).json();
  assert.ok(chapter.chapter.content.includes("Trần Bình An"));

  // Demo comic chapter + strip
  const comic = await (
    await app.fetch(
      new Request(
        "http://localhost/api/eink/comic/chapter?source=demo_ztruyen&url=demo://comic/demo-hiep-khach/ch-1&w=684&bpp=4"
      )
    )
  ).json();
  assert.equal(comic.strips.length, 3);

  const stripResp = await app.fetch(new Request(`http://localhost${comic.strips[0].url}`));
  assert.equal(stripResp.status, 200);
  assert.equal(stripResp.headers.get("content-type"), "image/bmp");
  const stripBytes = new Uint8Array(await stripResp.arrayBuffer());
  assert.equal(stripBytes[0], 0x42);
  assert.equal(stripBytes[1], 0x4d);

  // SSRF block via router
  const ssrfResp = await app.fetch(
    new Request(
      "http://localhost/api/eink/chapter?source=html_novel&url=http://169.254.169.254/latest/meta-data/"
    )
  );
  assert.equal(ssrfResp.status, 403);
  const ssrfJson = await ssrfResp.json();
  assert.equal(ssrfJson.error.code, "SSRF_BLOCKED");

  // TTS POST mock
  const ttsResp = await app.fetch(
    new Request("http://localhost/api/eink/tts", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        text: "Chương IV: TS. Minh đọc sách NXB Kim Đồng.",
        voice: "vi-VN-HoaiMyNeural",
        mock: true,
      }),
    })
  );
  assert.equal(ttsResp.status, 200);
  assert.equal(ttsResp.headers.get("content-type"), "audio/mpeg");
  const ttsBytes = new Uint8Array(await ttsResp.arrayBuffer());
  assert.equal(ttsBytes[0], 0xff);
  assert.equal(ttsBytes[1], 0xf3);

  // Alias /api/gdrive/folder
  const gdriveResp = await (
    await app.fetch(new Request("http://localhost/api/gdrive/folder?id=1SampleFolderId12345"))
  ).json();
  assert.equal(gdriveResp.success, true);
  assert.equal(gdriveResp.files[0].name, "Demo.pdf");

  // Plan C bridge health
  const bridgeHealth = await (
    await app.fetch(new Request("http://localhost/api/eink/bridge/health"))
  ).json();
  assert.equal(bridgeHealth.ok, true);
  assert.equal(bridgeHealth.mode, "plan-c-lan-bridge");

  // Unknown route -> 404 JSON
  const notFound = await app.fetch(new Request("http://localhost/api/eink/does-not-exist"));
  assert.equal(notFound.status, 404);
});

test("Local Server: live HTTP server responds on 127.0.0.1 ephemeral port", async () => {
  const { server, host, port } = await startLocalServer({ port: 0, host: "127.0.0.1" });
  try {
    const base = `http://${host}:${port}`;
    const healthRes = await fetch(`${base}/api/eink/health`);
    assert.equal(healthRes.status, 200);
    const healthJson = await healthRes.json();
    assert.equal(healthJson.ok, true);
    assert.equal(healthJson.runtime, "node");

    const ttsRes = await fetch(`${base}/api/eink/tts`, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ text: "Kiểm tra server local.", mock: true }),
    });
    assert.equal(ttsRes.status, 200);
    assert.equal(ttsRes.headers.get("content-type"), "audio/mpeg");
    const mp3 = new Uint8Array(await ttsRes.arrayBuffer());
    assert.ok(mp3.byteLength >= 576);

    // Content Packs Catalog (6 packs, 108 total items)
    const catRes = await fetch(`${base}/api/eink/packs/catalog`);
    assert.equal(catRes.status, 200);
    const catJson = await catRes.json();
    assert.equal(catJson.ok, true);
    assert.equal(catJson.schema_ver, 1);
    assert.equal(catJson.total_packs, 6);
    assert.equal(catJson.total_items, 108);
    assert.equal(catJson.packs.length, 6);

    // Download binary .zpk pack and verify ZPK1 magic + size + SHA-256
    const genresMeta = catJson.packs.find((p) => p.pack_id === "books.genres.v1");
    assert.ok(genresMeta);
    const packRes = await fetch(`${base}${genresMeta.download_path}`);
    assert.equal(packRes.status, 200);
    assert.equal(packRes.headers.get("content-type"), "application/octet-stream");
    assert.equal(packRes.headers.get("x-pack-sha256"), genresMeta.sha256);
    const packBuf = new Uint8Array(await packRes.arrayBuffer());
    assert.equal(packBuf.byteLength, genresMeta.bytes);
    assert.equal(String.fromCharCode(packBuf[0], packBuf[1], packBuf[2], packBuf[3]), "ZPK1");

    // Path traversal & missing pack checks
    const travRes = await fetch(`${base}/api/eink/packs/..%2Fcatalog.json`);
    assert.equal(travRes.status, 400);
    const missRes = await fetch(`${base}/api/eink/packs/nonexistent.v1.zpk`);
    assert.equal(missRes.status, 404);
  } finally {
    await new Promise((resolve) => server.close(resolve));
  }
});
