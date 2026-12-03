/**
 * Plan C Hybrid LAN Bridge Adapter for Z-Truyen (`shelf_server.dart`).
 * Normalizes Z-Truyen LAN endpoints:
 *   - GET  /api/health
 *   - GET  /opds/*
 *   - GET  /opds/gdrive
 *   - POST /kosync/users/auth
 * into unified `/api/eink/*` JSON format.
 */

import { decodeHtmlEntities } from "./edge_tts.js";

/**
 * Validate a Plan C bridge target URL.
 * Unlike public Mode A sources, Plan C explicitly permits LAN private IPv4/local hosts
 * when `allowLan` is enabled, while still blocking non-HTTP(S) schemes and invalid URLs.
 */
export function isValidPlanCBridgeUrl(rawUrl, { allowLan = true } = {}) {
  if (typeof rawUrl !== "string" || !rawUrl.trim()) return false;
  try {
    const parsed = new URL(rawUrl.trim());
    if (parsed.protocol !== "http:" && parsed.protocol !== "https:") return false;
    if (!parsed.hostname) return false;
    if (!allowLan) {
      const h = parsed.hostname.toLowerCase();
      if (
        h === "localhost" ||
        h.startsWith("127.") ||
        h.startsWith("10.") ||
        h.startsWith("192.168.")
      ) {
        return false;
      }
    }
    return true;
  } catch {
    return false;
  }
}

function stripXmlTags(str) {
  return decodeHtmlEntities(String(str || "").replace(/<[^>]+>/g, " "))
    .replace(/\s+/g, " ")
    .trim();
}

function extractXmlTag(block, tag) {
  const re = new RegExp(`<${tag}\\b[^>]*>([\\s\\S]*?)<\\/${tag}>`, "i");
  const m = block.match(re);
  return m ? stripXmlTags(m[1]) : "";
}

function extractAttr(tagString, attrName) {
  const re = new RegExp(`${attrName}=["']([^"']+)["']`, "i");
  const m = tagString.match(re);
  return m ? decodeHtmlEntities(m[1]) : "";
}

/**
 * Normalize Z-Truyen `shelf_server.dart` `/api/health` payload into `/api/eink/health` format.
 */
export function normalizeShelfHealth(payload = {}) {
  const raw = payload && typeof payload === "object" ? payload : {};
  const statusStr = String(raw.status || raw.state || "ok").toLowerCase();
  const ok = raw.ok === true || statusStr === "ok" || statusStr === "healthy" || statusStr === "running";

  const sourcesCount = Number.isFinite(raw.sourcesCount)
    ? raw.sourcesCount
    : Array.isArray(raw.sources)
      ? raw.sources.length
      : Number(raw.sources || 0);

  return {
    ok,
    service: "zhub-eink-gateway",
    mode: "plan-c-lan-bridge",
    bridge: {
      upstreamApp: String(raw.app || raw.name || "Z-Truyen shelf_server"),
      upstreamStatus: statusStr,
      version: String(raw.version || "unknown"),
      sourcesCount,
      features: Array.isArray(raw.features) ? raw.features : ["opds", "gdrive", "kosync"],
    },
  };
}

/**
 * Normalize OPDS 1.2 Atom XML (or JSON feed) from `shelf_server.dart` `/opds/*`
 * into `/api/eink/books` JSON shape.
 */
export function normalizeOpdsFeed(xmlOrJson, { source = "ztruyen_lan" } = {}) {
  if (xmlOrJson && typeof xmlOrJson === "object" && !Array.isArray(xmlOrJson)) {
    const rawEntries = Array.isArray(xmlOrJson.books)
      ? xmlOrJson.books
      : Array.isArray(xmlOrJson.entries)
        ? xmlOrJson.entries
        : [];
    const books = rawEntries.map((item, idx) => ({
      id: String(item.id || `opds-${idx + 1}`),
      title: String(item.title || "Untitled"),
      author: String(item.author || "Unknown"),
      cover: item.cover || item.thumbnail || null,
      url: String(item.url || item.href || ""),
      kind: item.kind || "novel",
      latestChapter: item.latestChapter || null,
      summary: String(item.summary || ""),
    }));
    return {
      success: true,
      source,
      feedTitle: String(xmlOrJson.title || "Z-Truyen OPDS"),
      total: books.length,
      books,
    };
  }

  const xml = String(xmlOrJson || "");
  const feedTitle = extractXmlTag(xml, "title") || "Z-Truyen OPDS";
  const books = [];
  const entryRegex = /<entry\b[^>]*>([\s\S]*?)<\/entry>/gi;
  let m;

  while ((m = entryRegex.exec(xml)) !== null) {
    const block = m[1];
    const id = extractXmlTag(block, "id") || `opds-${books.length + 1}`;
    const title = extractXmlTag(block, "title") || "Untitled";
    const authorBlock = block.match(/<author\b[^>]*>([\s\S]*?)<\/author>/i)?.[1] || "";
    const author = extractXmlTag(authorBlock, "name") || extractXmlTag(block, "author") || "Unknown";
    const summary = extractXmlTag(block, "summary") || extractXmlTag(block, "content") || "";

    let url = "";
    let cover = null;
    const linkRe = /<link\b([^>]+)\/?\s*>/gi;
    let lm;
    while ((lm = linkRe.exec(block)) !== null) {
      const attrs = lm[1];
      const href = extractAttr(attrs, "href");
      const rel = extractAttr(attrs, "rel").toLowerCase();
      const type = extractAttr(attrs, "type").toLowerCase();

      if (!href) continue;
      if (rel.includes("image") || rel.includes("thumbnail") || type.startsWith("image/")) {
        if (!cover) cover = href;
      } else if (
        rel.includes("acquisition") ||
        rel.includes("subsection") ||
        rel.includes("alternate") ||
        !url
      ) {
        url = href;
      }
    }

    books.push({
      id,
      title,
      author,
      cover,
      url,
      kind: "novel",
      latestChapter: null,
      summary,
    });
  }

  return {
    success: true,
    source,
    feedTitle,
    total: books.length,
    books,
  };
}

/**
 * Normalize `/opds/gdrive` XML or JSON payload into `/api/eink/gdrive/folder` shape.
 */
export function normalizeOpdsGdrive(payload, { folderId = "" } = {}) {
  if (typeof payload === "string" && payload.trim().startsWith("<")) {
    const feed = normalizeOpdsFeed(payload, { source: "ztruyen_gdrive" });
    const files = feed.books.map((b) => {
      const name = b.title;
      const dotIdx = name.lastIndexOf(".");
      const ext = dotIdx > 0 ? name.slice(dotIdx + 1).toLowerCase() : "";
      const idMatch = (b.id || b.url).match(/([a-zA-Z0-9_-]{10,128})$/);
      return {
        id: idMatch ? idMatch[1] : b.id,
        name,
        ext,
        sizeHint: null,
      };
    });
    return {
      success: true,
      folderId: folderId || "lan-gdrive",
      files,
    };
  }

  const raw = payload && typeof payload === "object" ? payload : {};
  const list = Array.isArray(raw.files) ? raw.files : Array.isArray(raw.items) ? raw.items : [];
  return {
    success: true,
    folderId: String(raw.folderId || folderId || "lan-gdrive"),
    files: list.map((f) => {
      const name = String(f.name || f.title || "unknown");
      const dotIdx = name.lastIndexOf(".");
      const ext = f.ext
        ? String(f.ext).toLowerCase()
        : dotIdx > 0
          ? name.slice(dotIdx + 1).toLowerCase()
          : "";
      return {
        id: String(f.id || ""),
        name,
        ext,
        sizeHint: f.sizeHint ?? f.size ?? null,
      };
    }),
  };
}

/**
 * Normalize `/kosync/users/auth` response from Z-Truyen LAN server.
 */
export function normalizeKosyncAuth(payload = {}, statusCode = 200) {
  const raw = payload && typeof payload === "object" ? payload : {};
  const authorized =
    statusCode >= 200 &&
    statusCode < 300 &&
    (raw.authorized === true || raw.ok === true || Boolean(raw.username || raw.userkey || raw.token));

  return {
    success: authorized,
    authorized,
    username: raw.username ? String(raw.username) : null,
    message: String(raw.message || (authorized ? "Authorized" : "Unauthorized")),
  };
}

/**
 * Create a Plan C bridge client bound to a Z-Truyen LAN `shelf_server.dart` base URL.
 */
export function createPlanCBridge({
  baseUrl,
  fetchFn = globalThis.fetch,
  timeoutMs = 10000,
} = {}) {
  const assertBaseUrl = () => {
    if (!isValidPlanCBridgeUrl(baseUrl, { allowLan: true })) {
      const err = new Error("Invalid or missing Plan C Z-Truyen LAN bridge URL");
      err.status = 400;
      err.code = "INVALID_BRIDGE_URL";
      throw err;
    }
    return baseUrl.replace(/\/$/, "");
  };

  const request = async (path, init = {}) => {
    const root = assertBaseUrl();
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), timeoutMs);
    try {
      return await fetchFn(`${root}${path}`, { ...init, signal: controller.signal });
    } finally {
      clearTimeout(timer);
    }
  };

  return {
    async health() {
      const resp = await request("/api/health");
      const json = await resp.json().catch(() => ({}));
      return normalizeShelfHealth(json);
    },

    async opds(subPath = "/opds/catalog") {
      const cleanPath = subPath.startsWith("/opds") ? subPath : `/opds/${subPath.replace(/^\//, "")}`;
      const resp = await request(cleanPath);
      const ct = (resp.headers.get("content-type") || "").toLowerCase();
      const body = ct.includes("json") ? await resp.json() : await resp.text();
      return normalizeOpdsFeed(body);
    },

    async gdrive(folderId = "") {
      const query = folderId ? `?id=${encodeURIComponent(folderId)}` : "";
      const resp = await request(`/opds/gdrive${query}`);
      const ct = (resp.headers.get("content-type") || "").toLowerCase();
      const body = ct.includes("json") ? await resp.json() : await resp.text();
      return normalizeOpdsGdrive(body, { folderId });
    },

    async kosyncAuth({ username, userkey } = {}) {
      const resp = await request("/kosync/users/auth", {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
          ...(username ? { "x-auth-user": username } : {}),
          ...(userkey ? { "x-auth-key": userkey } : {}),
        },
        body: JSON.stringify({ username, userkey }),
      });
      const json = await resp.json().catch(() => ({}));
      return normalizeKosyncAuth(json, resp.status);
    },
  };
}
