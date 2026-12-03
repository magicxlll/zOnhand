/**
 * E-Ink Content Sources Adapter for Z-Hub E-Ink Gateway.
 * - Strict SSRF protection (`isBlockedSsrfHost`)
 * - Built-in offline `demo_ztruyen` provider (Vietnamese novels + 3-page grayscale comic)
 * - WordPress REST (`wp-json/wp/v2`) & clean HTML novel/comic + relay adapters
 * - Pure JS Grayscale BMP generator for E-Ink comic strips (zero dependencies)
 */

import { decodeHtmlEntities } from "./edge_tts.js";

export const GATEWAY_VERSION = "1.0.0";

function parseIpv4Octets(host) {
  const parts = host.split(".");
  if (parts.length !== 4) return null;
  const nums = [];
  for (const part of parts) {
    if (!/^\d{1,3}$/.test(part)) return null;
    const n = Number(part);
    if (!Number.isInteger(n) || n < 0 || n > 255) return null;
    nums.push(n);
  }
  return nums;
}

function isBlockedIpv4Octets([a, b]) {
  if (a === 0) return true; // 0.0.0.0/8
  if (a === 10) return true; // 10.0.0.0/8
  if (a === 127) return true; // 127.0.0.0/8
  if (a === 169 && b === 254) return true; // 169.254.0.0/16 link-local / metadata
  if (a === 172 && b >= 16 && b <= 31) return true; // 172.16.0.0/12
  if (a === 192 && b === 168) return true; // 192.168.0.0/16
  if (a === 100 && b >= 64 && b <= 127) return true; // 100.64.0.0/10 CGNAT
  if (a >= 224) return true; // Multicast / Reserved / Broadcast
  return false;
}

function isBlockedIpv6Host(host) {
  const clean = host.replace(/^\[|\]$/g, "").split("%")[0].toLowerCase();
  if (!clean.includes(":")) return false;

  if (clean === "::" || clean === "::1") return true;
  if (/^(0+:){7}0*[01]$/.test(clean)) return true;

  // IPv4-mapped IPv6 in dotted form: ::ffff:127.0.0.1
  const mappedDotted = clean.match(/^::ffff:(\d+\.\d+\.\d+\.\d+)$/);
  if (mappedDotted) {
    const octets = parseIpv4Octets(mappedDotted[1]);
    return !octets || isBlockedIpv4Octets(octets);
  }

  // IPv4-mapped IPv6 in normalized hex form (Node/WHATWG URL): ::ffff:7f00:1
  const mappedHex = clean.match(/^::ffff:([0-9a-f]{1,4}):([0-9a-f]{1,4})$/);
  if (mappedHex) {
    const hi = Number.parseInt(mappedHex[1], 16);
    const lo = Number.parseInt(mappedHex[2], 16);
    const octets = [(hi >> 8) & 0xff, hi & 0xff, (lo >> 8) & 0xff, lo & 0xff];
    return isBlockedIpv4Octets(octets);
  }

  const firstSegment = clean.split(":")[0];
  if (firstSegment) {
    const padded = firstSegment.padStart(4, "0");
    const firstByte = Number.parseInt(padded.slice(0, 2), 16);
    const firstWord = Number.parseInt(padded, 16);
    // ULA fc00::/7 (fc00..fdff)
    if ((firstByte & 0xfe) === 0xfc) return true;
    // Link-local fe80::/10
    if ((firstWord & 0xffc0) === 0xfe80) return true;
    // Multicast ff00::/8
    if (firstByte === 0xff) return true;
  }

  return false;
}

/**
 * Strict SSRF guard. Returns `true` when host/URL MUST be blocked.
 * - Allows only http/https
 * - Blocks ports != 80/443
 * - Blocks localhost, .local, .internal, loopback, private IPv4, link-local, CGNAT, IPv6 ULA/loopback
 */
export function isBlockedSsrfHost(urlOrHost) {
  if (typeof urlOrHost !== "string" && !(urlOrHost instanceof URL)) return true;

  let parsed;
  try {
    if (urlOrHost instanceof URL) {
      parsed = urlOrHost;
    } else {
      const trimmed = urlOrHost.trim();
      if (!trimmed) return true;
      const candidate = /^[a-zA-Z][a-zA-Z0-9+.-]*:\/\//.test(trimmed)
        ? trimmed
        : `https://${trimmed}`;
      parsed = new URL(candidate);
    }
  } catch {
    return true;
  }

  if (parsed.protocol !== "http:" && parsed.protocol !== "https:") return true;

  // Enforce strict port allowlist (empty = default 80/443, or explicit 80/443)
  if (parsed.port !== "" && parsed.port !== "80" && parsed.port !== "443") {
    return true;
  }

  const host = parsed.hostname.replace(/^\[|\]$/g, "").toLowerCase();
  if (!host) return true;

  if (
    host === "localhost" ||
    host.endsWith(".localhost") ||
    host.endsWith(".local") ||
    host.endsWith(".internal") ||
    host.endsWith(".localdomain")
  ) {
    return true;
  }

  // Block integer/hex/octal obfuscated IPv4 literals if not normalized
  if (/^\d+$/.test(host) || /^0x[0-9a-f]+$/i.test(host)) return true;

  const ipv4 = parseIpv4Octets(host);
  if (ipv4) {
    return isBlockedIpv4Octets(ipv4);
  }

  if (host.includes(":") || isBlockedIpv6Host(host)) {
    return isBlockedIpv6Host(host);
  }

  return false;
}

// ---------------------------------------------------------------------------
// Built-in Offline Deterministic Demo Provider: demo_ztruyen
// ---------------------------------------------------------------------------

const DEMO_BOOKS = [
  {
    id: "demo-kiem-lai",
    title: "Kiếm Lai (Bản Thử Nghiệm E-Ink)",
    author: "Phong Hỏa Hí Chư Hầu",
    kind: "novel",
    tab: "hot",
    cover: "/api/eink/comic/strip?source=demo_ztruyen&page=0&w=300&h=420&bpp=4",
    url: "demo://book/demo-kiem-lai",
    latestChapter: "Chương 3: Đèn Lồng Giấy Xám",
    summary:
      "Truyện tiên hiệp mẫu phục vụ kiểm thử đọc chữ UTF-8 và giọng đọc TTS tiếng Việt trên máy đọc sách zOnhand.",
    chapters: [
      {
        index: 1,
        id: "ch-1",
        title: "Chương 1: Ngõ Nê Bình",
        url: "demo://chapter/demo-kiem-lai/ch-1",
        content:
          "Thị trấn nhỏ bên bờ sông Ly Thủy buổi sớm mai phủ một lớp sương mỏng.\n\n" +
          "Trần Bình An đặt đôi giày rơm mới bện xuống bậc thềm đá xanh, ngẩng đầu nhìn dãy mái ngói ẩm ướt hơi sương. " +
          "Trong hẻm Nê Bình yên tĩnh chỉ còn tiếng bước chân khẽ khàng và mùi khói bếp thoang thoảng từ nhà đối diện.\n\n" +
          "Cậu thiếu niên cất chiếc đèn lồng nhỏ vào tay áo, khẽ nói: \"Hôm nay trời quang, có thể đi xa thêm vài dặm.\"",
      },
      {
        index: 2,
        id: "ch-2",
        title: "Chương 2: Tiệm Sách Cũ Phía Đông",
        url: "demo://chapter/demo-kiem-lai/ch-2",
        content:
          "Cuối con phố lát đá là tiệm sách cũ chỉ mở cửa vào lúc quá trưa.\n\n" +
          "Trên giá gỗ lim xếp ngay ngắn hàng trăm quyển sách chép tay, giấy trúc ngả màu vàng nhạt nhưng nét mực vẫn sắc nét lạ thường. " +
          "Ông chủ tiệm lau cặp kính đồng, gật đầu ra hiệu cho Bình An ngồi xuống bên khung cửa sổ đón ánh sáng dịu.",
      },
      {
        index: 3,
        id: "ch-3",
        title: "Chương 3: Đèn Lồng Giấy Xám",
        url: "demo://chapter/demo-kiem-lai/ch-3",
        content:
          "Đêm xuống, ánh đèn dầu hắt lên mặt giấy xám những vệt sáng ấm áp.\n\n" +
          "Từng trang chữ hiện ra rõ ràng như giọt mực thấm vào tuyết trắng. Dù gió sông thổi mạnh ngoài hiên, ngọn lửa nhỏ vẫn giữ nhịp đều đặn suốt canh ba.",
      },
    ],
  },
  {
    id: "demo-eink-diary",
    title: "Nhật Ký Mực Điện Tử",
    author: "Z-Ecosystem Studio",
    kind: "novel",
    tab: "latest",
    cover: "/api/eink/comic/strip?source=demo_ztruyen&page=1&w=300&h=420&bpp=4",
    url: "demo://book/demo-eink-diary",
    latestChapter: "Chương 2: Nhịp Lật Trang 684px",
    summary:
      "Tuyển tập ghi chép ngắn tối ưu cho màn hình E-Ink 4.7 inch độ phân giải 684×1216.",
    chapters: [
      {
        index: 1,
        id: "ch-1",
        title: "Chương 1: Hạt Mực Vi Mô",
        url: "demo://chapter/demo-eink-diary/ch-1",
        content:
          "Mỗi trang sách trên màn hình mực điện tử là một khoảnh khắc tĩnh lặng.\n\n" +
          "Không có ánh sáng xanh chói gắt, chỉ có hai kênh đèn nền ấm và lạnh hòa dịu theo giờ trong ngày, giúp đôi mắt đọc hàng giờ liền không mỏi.",
      },
      {
        index: 2,
        id: "ch-2",
        title: "Chương 2: Nhịp Lật Trang 684px",
        url: "demo://chapter/demo-eink-diary/ch-2",
        content:
          "Chỉ với một cú chạm nhẹ vào thanh phím bên phải hoặc bấm nút vật lý, trang sách mới hiện lên gọn gàng.\n\n" +
          "Khi cần nghe truyện lúc nghỉ mắt, Edge Neural TTS chuyển từng đoạn văn thành âm thanh ấm áp qua tai nghe Bluetooth.",
      },
    ],
  },
  {
    id: "demo-hiep-khach",
    title: "Hiệp Khách Mực Xám (Truyện Tranh Demo)",
    author: "Z-Art Lab",
    kind: "comic",
    tab: "hot",
    cover: "/api/eink/comic/strip?source=demo_ztruyen&page=0&w=300&h=420&bpp=4",
    url: "demo://book/demo-hiep-khach",
    latestChapter: "Hồi 1: Trận Tuyết Đầu Mùa (3 trang)",
    summary:
      "Truyện tranh 3 trang grayscale 4-bit sinh động bằng JS thuần, kiểm thử pipeline đọc CBZ/strip 684px.",
    chapters: [
      {
        index: 1,
        id: "comic-ch-1",
        title: "Hồi 1: Trận Tuyết Đầu Mùa",
        url: "demo://comic/demo-hiep-khach/ch-1",
        pages: 3,
      },
    ],
  },
];

export const BUILTIN_SOURCES = Object.freeze([
  {
    id: "demo_ztruyen",
    name: "Z-Truyen Demo (Offline)",
    type: "builtin",
    kind: "novel+comic",
    builtin: true,
    enabled: true,
    description: "Nguồn mẫu offline tiếng Việt (truyện chữ + truyện tranh 3 trang 16 mức xám).",
  },
  {
    id: "wp_public",
    name: "WordPress REST v2 Adapter",
    type: "wp-rest",
    kind: "novel",
    builtin: false,
    enabled: true,
    description: "Adapter đọc bài viết từ endpoint wp-json/wp/v2 công khai (kiểm tra SSRF).",
  },
  {
    id: "html_novel",
    name: "Public HTML Novel Adapter",
    type: "html",
    kind: "novel",
    builtin: false,
    enabled: true,
    description: "Parser HTML sạch cho trang truyện chữ công khai (kiểm tra SSRF).",
  },
  {
    id: "html_comic",
    name: "Public HTML Comic Adapter",
    type: "html",
    kind: "comic",
    builtin: false,
    enabled: true,
    description: "Adapter tách dải ảnh truyện tranh chuẩn bị cho dither 684px E-Ink.",
  },
]);

/**
 * Generate a valid Windows Grayscale BMP image in pure JS (zero dependencies).
 * Supports bpp = 1, 4 (default 16-level E-Ink grayscale), or 8.
 */
export function generateDemoComicStripBmp({
  page = 0,
  width = 684,
  height = 960,
  bpp = 4,
} = {}) {
  const safeW = Math.max(64, Math.min(1440, Number(width) || 684));
  const safeH = Math.max(64, Math.min(2048, Number(height) || 960));
  const safeBpp = bpp === 1 || bpp === 8 ? bpp : 4;
  const safePage = Math.max(0, Number(page) || 0);

  const numColors = 1 << safeBpp;
  const paletteSize = numColors * 4;
  const rowBytes = Math.floor((safeW * safeBpp + 31) / 32) * 4;
  const pixelArraySize = rowBytes * safeH;
  const pixelOffset = 14 + 40 + paletteSize;
  const fileSize = pixelOffset + pixelArraySize;

  const buf = new Uint8Array(fileSize);
  const view = new DataView(buf.buffer);

  // BITMAPFILEHEADER (14 bytes)
  buf[0] = 0x42; // 'B'
  buf[1] = 0x4d; // 'M'
  view.setUint32(2, fileSize, true);
  view.setUint32(6, 0, true);
  view.setUint32(10, pixelOffset, true);

  // BITMAPINFOHEADER (40 bytes)
  view.setUint32(14, 40, true); // biSize
  view.setInt32(18, safeW, true); // biWidth
  view.setInt32(22, safeH, true); // biHeight (positive = bottom-up standard BMP)
  view.setUint16(26, 1, true); // biPlanes
  view.setUint16(28, safeBpp, true); // biBitCount
  view.setUint32(30, 0, true); // biCompression = BI_RGB
  view.setUint32(34, pixelArraySize, true); // biSizeImage
  view.setInt32(38, 2835, true); // biXPelsPerMeter (~72 DPI)
  view.setInt32(42, 2835, true); // biYPelsPerMeter
  view.setUint32(46, numColors, true); // biClrUsed
  view.setUint32(50, numColors, true); // biClrImportant

  // Grayscale palette (RGBQUAD: B, G, R, 0)
  for (let i = 0; i < numColors; i += 1) {
    const gray = Math.round((i * 255) / (numColors - 1));
    const pOff = 54 + i * 4;
    buf[pOff] = gray;
    buf[pOff + 1] = gray;
    buf[pOff + 2] = gray;
    buf[pOff + 3] = 0;
  }

  const maxIndex = numColors - 1;
  const setPixel = (x, yTopDown, level01) => {
    const y = safeH - 1 - yTopDown; // BMP bottom-up
    const rowStart = pixelOffset + y * rowBytes;
    const val = Math.max(0, Math.min(maxIndex, Math.round(level01 * maxIndex)));

    if (safeBpp === 8) {
      buf[rowStart + x] = val;
    } else if (safeBpp === 4) {
      const byteIdx = rowStart + (x >> 1);
      if ((x & 1) === 0) {
        buf[byteIdx] = (buf[byteIdx] & 0x0f) | (val << 4);
      } else {
        buf[byteIdx] = (buf[byteIdx] & 0xf0) | val;
      }
    } else {
      const byteIdx = rowStart + (x >> 3);
      const bit = 7 - (x & 7);
      if (val > 0) buf[byteIdx] |= 1 << bit;
      else buf[byteIdx] &= ~(1 << bit);
    }
  };

  // Render crisp comic strip artwork: outer margin, 3 stacked panels, halftone tone & speech bubble
  const margin = 20;
  const panelGap = 16;
  const innerH = safeH - margin * 2 - panelGap * 2;
  const p1End = margin + Math.floor(innerH * 0.34);
  const p2Start = p1End + panelGap;
  const p2End = p2Start + Math.floor(innerH * 0.34);
  const p3Start = p2End + panelGap;
  const p3End = safeH - margin;

  const bubbleCx = Math.floor(safeW * (0.35 + (safePage % 3) * 0.15));
  const bubbleCy = Math.floor((margin + p1End) / 2);

  for (let y = 0; y < safeH; y += 1) {
    for (let x = 0; x < safeW; x += 1) {
      // Paper white background
      let lum = 1.0;

      const inX = x >= margin && x < safeW - margin;
      const inP1 = inX && y >= margin && y < p1End;
      const inP2 = inX && y >= p2Start && y < p2End;
      const inP3 = inX && y >= p3Start && y < p3End;

      const isBorder = (y0, y1) =>
        inX &&
        y >= y0 &&
        y < y1 &&
        (x - margin < 3 ||
          safeW - margin - 1 - x < 3 ||
          y - y0 < 3 ||
          y1 - 1 - y < 3);

      if (isBorder(margin, p1End) || isBorder(p2Start, p2End) || isBorder(p3Start, p3End)) {
        lum = 0.0;
      } else if (inP1) {
        // Panel 1: sky gradient + speech bubble
        const dx = (x - bubbleCx) / 110;
        const dy = (y - bubbleCy) / 48;
        const dist = dx * dx + dy * dy;
        if (dist <= 1.0) {
          lum = dist > 0.88 ? 0.05 : 0.96;
        } else {
          const grad = (y - margin) / Math.max(1, p1End - margin);
          lum = 0.72 + 0.2 * Math.sin((x + safePage * 40) * 0.025) * (1 - grad);
        }
      } else if (inP2) {
        // Panel 2: diagonal comic speed lines
        const band = ((x + y * 2 + safePage * 29) % 28) < 4;
        lum = band ? 0.25 : 0.88;
      } else if (inP3) {
        // Panel 3: 16-level E-Ink grayscale calibration strip + page marker blocks
        const normX = (x - margin) / Math.max(1, safeW - margin * 2);
        lum = Math.floor(normX * 16) / 15;
        // Page indicator squares at bottom-right of panel 3
        const idxBlock = Math.floor((x - (safeW - margin - 120)) / 32);
        if (
          y > p3End - 44 &&
          y < p3End - 16 &&
          idxBlock >= 0 &&
          idxBlock < 3
        ) {
          lum = idxBlock === safePage % 3 ? 0.0 : 0.75;
        }
      }

      setPixel(x, y, lum);
    }
  }

  return buf;
}

// ---------------------------------------------------------------------------
// Live Public Adapters (WP REST + Clean HTML)
// ---------------------------------------------------------------------------

function stripHtmlClean(html) {
  return decodeHtmlEntities(
    String(html || "")
      .replace(/<(script|style|noscript|iframe)\b[^>]*>[\s\S]*?<\/\1>/gi, " ")
      .replace(/<\/?(p|div|br|li|h[1-6]|blockquote|tr)\b[^>]*>/gi, "\n")
      .replace(/<[^>]+>/g, " ")
  )
    .replace(/[ \t]+/g, " ")
    .replace(/\n{3,}/g, "\n\n")
    .trim();
}

async function safePublicFetch(url, { fetchFn = globalThis.fetch, timeoutMs = 15000 } = {}) {
  if (isBlockedSsrfHost(url)) {
    const err = new Error(`Blocked target URL by SSRF policy: ${url}`);
    err.status = 403;
    err.code = "SSRF_BLOCKED";
    throw err;
  }

  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const resp = await fetchFn(url, {
      headers: {
        "User-Agent": "Mozilla/5.0 (compatible; ZHubEinkGateway/1.0)",
        Accept: "application/json,text/html,application/xhtml+xml,*/*",
      },
      redirect: "manual",
      signal: controller.signal,
    });

    // Guard redirects against SSRF to internal networks
    if (resp.status >= 300 && resp.status < 400) {
      const location = resp.headers.get("location");
      if (!location) {
        const err = new Error("Redirect without Location header");
        err.status = 502;
        err.code = "UPSTREAM_REDIRECT_ERROR";
        throw err;
      }
      const nextUrl = new URL(location, url).toString();
      if (isBlockedSsrfHost(nextUrl)) {
        const err = new Error(`Blocked redirect target by SSRF policy: ${nextUrl}`);
        err.status = 403;
        err.code = "SSRF_BLOCKED";
        throw err;
      }
      return await fetchFn(nextUrl, {
        headers: {
          "User-Agent": "Mozilla/5.0 (compatible; ZHubEinkGateway/1.0)",
          Accept: "application/json,text/html,application/xhtml+xml,*/*",
        },
        redirect: "error",
        signal: controller.signal,
      });
    }

    return resp;
  } finally {
    clearTimeout(timer);
  }
}

function parseWpPostsToBooks(posts, baseUrl) {
  if (!Array.isArray(posts)) return [];
  return posts.map((post, idx) => ({
    id: String(post.id ?? idx + 1),
    title: stripHtmlClean(post.title?.rendered ?? post.title ?? `Post #${idx + 1}`),
    author: String(post.author_name || post.author || "WordPress"),
    cover: post.jetpack_featured_media_url || null,
    url: post.link || `${baseUrl.replace(/\/$/, "")}/?p=${post.id}`,
    kind: "novel",
    latestChapter: stripHtmlClean(post.title?.rendered ?? "").slice(0, 80),
    summary: stripHtmlClean(post.excerpt?.rendered ?? "").slice(0, 220),
  }));
}

function extractHtmlTagContent(html, regex) {
  const m = String(html || "").match(regex);
  return m ? stripHtmlClean(m[1]) : "";
}

function extractComicImagesFromHtml(html, pageUrl) {
  const images = [];
  const seen = new Set();
  const imgRegex = /<img\b([^>]+)>/gi;
  let m;
  while ((m = imgRegex.exec(String(html || ""))) !== null) {
    const attrs = m[1];
    const srcMatch =
      attrs.match(/data-src=["']([^"']+)["']/i) ||
      attrs.match(/src=["']([^"']+)["']/i);
    if (!srcMatch) continue;
    try {
      const absUrl = new URL(decodeHtmlEntities(srcMatch[1]), pageUrl).toString();
      if (isBlockedSsrfHost(absUrl) || seen.has(absUrl)) continue;
      seen.add(absUrl);
      images.push(absUrl);
    } catch {
      // skip invalid image URL
    }
  }
  return images;
}

// ---------------------------------------------------------------------------
// Public Endpoint Handlers
// ---------------------------------------------------------------------------

export function listSources() {
  return {
    success: true,
    sources: BUILTIN_SOURCES,
  };
}

export async function getBooks({
  source = "demo_ztruyen",
  tab = "hot",
  q = "",
  page = 1,
  limit = 12,
  baseUrl = "",
  fetchFn = globalThis.fetch,
} = {}) {
  const safePage = Math.max(1, Number.parseInt(page, 10) || 1);
  const safeLimit = Math.max(1, Math.min(50, Number.parseInt(limit, 10) || 12));
  const query = String(q || "").trim().toLowerCase();

  if (source === "demo_ztruyen") {
    let items = DEMO_BOOKS.slice();
    if (query) {
      items = items.filter(
        (b) =>
          b.title.toLowerCase().includes(query) ||
          b.author.toLowerCase().includes(query) ||
          b.summary.toLowerCase().includes(query)
      );
    } else if (tab === "latest") {
      items.sort((a, b) => (a.tab === "latest" ? -1 : b.tab === "latest" ? 1 : 0));
    }

    const total = items.length;
    const start = (safePage - 1) * safeLimit;
    const sliced = items.slice(start, start + safeLimit).map((b) => ({
      id: b.id,
      title: b.title,
      author: b.author,
      cover: b.cover,
      url: b.url,
      kind: b.kind,
      latestChapter: b.latestChapter,
      summary: b.summary,
    }));

    return {
      success: true,
      source,
      tab,
      query: q,
      page: safePage,
      limit: safeLimit,
      total,
      books: sliced,
    };
  }

  if (source === "wp_public") {
    if (!baseUrl) {
      const err = new Error("Missing `baseUrl` parameter for wp_public source");
      err.status = 400;
      err.code = "MISSING_BASE_URL";
      throw err;
    }
    const api = new URL(baseUrl);
    api.pathname = `${api.pathname.replace(/\/$/, "")}/wp-json/wp/v2/posts`;
    api.searchParams.set("page", String(safePage));
    api.searchParams.set("per_page", String(safeLimit));
    if (query) api.searchParams.set("search", q);

    const resp = await safePublicFetch(api.toString(), { fetchFn });
    if (!resp.ok) {
      const err = new Error(`WordPress REST upstream returned ${resp.status}`);
      err.status = 502;
      err.code = "UPSTREAM_ERROR";
      throw err;
    }
    const posts = await resp.json();
    const books = parseWpPostsToBooks(posts, baseUrl);
    return {
      success: true,
      source,
      tab,
      query: q,
      page: safePage,
      limit: safeLimit,
      total: books.length,
      books,
    };
  }

  const err = new Error(`Unknown source '${source}'`);
  err.status = 404;
  err.code = "UNKNOWN_SOURCE";
  throw err;
}

export async function getBookDetail({
  source = "demo_ztruyen",
  url = "",
  fetchFn = globalThis.fetch,
} = {}) {
  if (!url) {
    const err = new Error("Missing `url` parameter");
    err.status = 400;
    err.code = "MISSING_URL";
    throw err;
  }

  if (source === "demo_ztruyen") {
    const found = DEMO_BOOKS.find((b) => b.url === url || b.id === url);
    if (!found) {
      const err = new Error(`Demo book not found: ${url}`);
      err.status = 404;
      err.code = "BOOK_NOT_FOUND";
      throw err;
    }
    return {
      success: true,
      source,
      book: {
        id: found.id,
        title: found.title,
        author: found.author,
        url: found.url,
        kind: found.kind,
        description: found.summary,
        cover: found.cover,
        chapters: found.chapters.map((c) => ({
          index: c.index,
          id: c.id,
          title: c.title,
          url: c.url,
        })),
      },
    };
  }

  const resp = await safePublicFetch(url, { fetchFn });
  if (!resp.ok) {
    const err = new Error(`Book upstream returned ${resp.status}`);
    err.status = 502;
    err.code = "UPSTREAM_ERROR";
    throw err;
  }

  const contentType = resp.headers.get("content-type") || "";
  if (contentType.includes("application/json")) {
    const data = await resp.json();
    return {
      success: true,
      source,
      book: {
        id: String(data.id ?? url),
        title: stripHtmlClean(data.title?.rendered ?? data.title ?? "Untitled"),
        author: String(data.author_name || data.author || "Unknown"),
        url,
        kind: "novel",
        description: stripHtmlClean(data.excerpt?.rendered ?? data.description ?? ""),
        cover: data.cover || null,
        chapters: Array.isArray(data.chapters)
          ? data.chapters
          : [{ index: 1, id: "1", title: stripHtmlClean(data.title?.rendered ?? "Chapter 1"), url }],
      },
    };
  }

  const html = await resp.text();
  const title =
    extractHtmlTagContent(html, /<h1[^>]*>([\s\S]*?)<\/h1>/i) ||
    extractHtmlTagContent(html, /<title[^>]*>([\s\S]*?)<\/title>/i) ||
    "Untitled";

  const chapters = [];
  const seen = new Set();
  const linkRe = /<a[^>]+href=["']([^"']+)["'][^>]*>([\s\S]*?)<\/a>/gi;
  let m;
  while ((m = linkRe.exec(html)) !== null && chapters.length < 200) {
    const label = stripHtmlClean(m[2]);
    if (!label || !/(chương|chapter|hồi|tập|chap)/i.test(label)) continue;
    try {
      const abs = new URL(decodeHtmlEntities(m[1]), url).toString();
      if (isBlockedSsrfHost(abs) || seen.has(abs)) continue;
      seen.add(abs);
      chapters.push({
        index: chapters.length + 1,
        id: `ch-${chapters.length + 1}`,
        title: label,
        url: abs,
      });
    } catch {
      // ignore invalid URL
    }
  }

  return {
    success: true,
    source,
    book: {
      id: url,
      title,
      author: "Public Source",
      url,
      kind: source === "html_comic" ? "comic" : "novel",
      description: "",
      cover: null,
      chapters,
    },
  };
}

export async function getChapterContent({
  source = "demo_ztruyen",
  url = "",
  fetchFn = globalThis.fetch,
} = {}) {
  if (!url) {
    const err = new Error("Missing `url` parameter");
    err.status = 400;
    err.code = "MISSING_URL";
    throw err;
  }

  if (source === "demo_ztruyen") {
    for (const book of DEMO_BOOKS) {
      const idx = book.chapters.findIndex((c) => c.url === url || c.id === url);
      if (idx !== -1) {
        const ch = book.chapters[idx];
        const content =
          ch.content ??
          `[Truyện tranh] ${ch.title} — sử dụng /api/eink/comic/chapter để lấy dải ảnh.`;
        return {
          success: true,
          source,
          chapter: {
            id: ch.id,
            title: ch.title,
            url: ch.url,
            content,
            prevUrl: idx > 0 ? book.chapters[idx - 1].url : null,
            nextUrl: idx < book.chapters.length - 1 ? book.chapters[idx + 1].url : null,
            charCount: content.length,
          },
        };
      }
    }
    const err = new Error(`Demo chapter not found: ${url}`);
    err.status = 404;
    err.code = "CHAPTER_NOT_FOUND";
    throw err;
  }

  const resp = await safePublicFetch(url, { fetchFn });
  if (!resp.ok) {
    const err = new Error(`Chapter upstream returned ${resp.status}`);
    err.status = 502;
    err.code = "UPSTREAM_ERROR";
    throw err;
  }

  const contentType = resp.headers.get("content-type") || "";
  if (contentType.includes("application/json")) {
    const json = await resp.json();
    const content = stripHtmlClean(json.content?.rendered ?? json.content ?? "");
    return {
      success: true,
      source,
      chapter: {
        id: String(json.id ?? url),
        title: stripHtmlClean(json.title?.rendered ?? json.title ?? "Chapter"),
        url,
        content,
        prevUrl: null,
        nextUrl: null,
        charCount: content.length,
      },
    };
  }

  const html = await resp.text();
  const title =
    extractHtmlTagContent(html, /<h1[^>]*>([\s\S]*?)<\/h1>/i) ||
    extractHtmlTagContent(html, /<title[^>]*>([\s\S]*?)<\/title>/i) ||
    "Chapter";
  const bodyHtml =
    html.match(/<article\b[^>]*>([\s\S]*?)<\/article>/i)?.[1] ||
    html.match(
      /<div[^>]*class=["'][^"']*(?:chapter-content|entry-content|reading-content|content)[^"']*["'][^>]*>([\s\S]*?)<\/div>/i
    )?.[1] ||
    html;

  const content = stripHtmlClean(bodyHtml);
  return {
    success: true,
    source,
    chapter: {
      id: url,
      title,
      url,
      content,
      prevUrl: null,
      nextUrl: null,
      charCount: content.length,
    },
  };
}

export async function getComicChapter({
  source = "demo_ztruyen",
  url = "",
  w = 684,
  bpp = 4,
  fetchFn = globalThis.fetch,
} = {}) {
  if (!url) {
    const err = new Error("Missing `url` parameter");
    err.status = 400;
    err.code = "MISSING_URL";
    throw err;
  }

  const width = Math.max(64, Math.min(1440, Number.parseInt(w, 10) || 684));
  const safeBpp = Number.parseInt(bpp, 10) === 1 ? 1 : Number.parseInt(bpp, 10) === 8 ? 8 : 4;
  const height = 960;

  if (source === "demo_ztruyen") {
    const book = DEMO_BOOKS.find((b) => b.kind === "comic");
    const chapter =
      book?.chapters.find((c) => c.url === url || c.id === url) || book?.chapters[0];
    const pageCount = chapter?.pages || 3;
    const strips = [];
    for (let i = 0; i < pageCount; i += 1) {
      strips.push({
        index: i,
        w: width,
        h: height,
        url: `/api/eink/comic/strip?source=demo_ztruyen&url=${encodeURIComponent(
          chapter.url
        )}&page=${i}&w=${width}&h=${height}&bpp=${safeBpp}`,
      });
    }
    return {
      success: true,
      source,
      url: chapter.url,
      title: chapter.title,
      width,
      bpp: safeBpp,
      strips,
    };
  }

  const resp = await safePublicFetch(url, { fetchFn });
  if (!resp.ok) {
    const err = new Error(`Comic chapter upstream returned ${resp.status}`);
    err.status = 502;
    err.code = "UPSTREAM_ERROR";
    throw err;
  }

  const html = await resp.text();
  const images = extractComicImagesFromHtml(html, url);
  const strips = images.map((imgUrl, index) => ({
    index,
    w: width,
    h: height,
    url: `/api/eink/comic/strip?source=${encodeURIComponent(
      source
    )}&img=${encodeURIComponent(imgUrl)}&w=${width}&bpp=${safeBpp}`,
  }));

  return {
    success: true,
    source,
    url,
    width,
    bpp: safeBpp,
    strips,
  };
}

export async function getComicStrip({
  source = "demo_ztruyen",
  page = 0,
  w = 684,
  h = 960,
  bpp = 4,
  img = "",
  fetchFn = globalThis.fetch,
} = {}) {
  if (source === "demo_ztruyen" && !img) {
    const width = Math.max(64, Math.min(1440, Number.parseInt(w, 10) || 684));
    const height = Math.max(64, Math.min(2048, Number.parseInt(h, 10) || 960));
    const safeBpp = Number.parseInt(bpp, 10) === 1 ? 1 : Number.parseInt(bpp, 10) === 8 ? 8 : 4;
    const bmp = generateDemoComicStripBmp({
      page: Number.parseInt(page, 10) || 0,
      width,
      height,
      bpp: safeBpp,
    });
    return {
      status: 200,
      contentType: "image/bmp",
      body: bmp,
      headers: {
        "X-Image-Width": String(width),
        "X-Image-Height": String(height),
        "X-Image-Bpp": String(safeBpp),
        "Cache-Control": "public, max-age=3600",
      },
    };
  }

  if (!img) {
    const err = new Error("Missing `img` parameter for comic strip");
    err.status = 400;
    err.code = "MISSING_IMAGE_URL";
    throw err;
  }

  const resp = await safePublicFetch(img, { fetchFn });
  if (!resp.ok) {
    const err = new Error(`Comic strip upstream returned ${resp.status}`);
    err.status = 502;
    err.code = "UPSTREAM_ERROR";
    throw err;
  }

  const contentType = (resp.headers.get("content-type") || "").split(";")[0].trim().toLowerCase();
  const allowedImageTypes = new Set(["image/png", "image/jpeg", "image/jpg", "image/bmp", "image/webp"]);
  if (!allowedImageTypes.has(contentType)) {
    const err = new Error(`Unsupported comic strip MIME type: ${contentType || "unknown"}`);
    err.status = 415;
    err.code = "UNSUPPORTED_IMAGE_TYPE";
    throw err;
  }

  return {
    status: 200,
    contentType,
    body: resp.body || new Uint8Array(await resp.arrayBuffer()),
    headers: {
      "Cache-Control": "public, max-age=1800",
      "X-Content-Type-Options": "nosniff",
    },
  };
}
