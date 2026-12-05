/**
 * Content Pack (`.zpk`) distribution adapter for Z-Hub E-Ink Gateway.
 * Web-standard core with optional Node dist reader, CF R2 bucket (`PACKS_R2`), or upstream proxy.
 */

const SAFE_PACK_FILE_RE = /^[a-z0-9][a-z0-9._-]{0,38}\.zpk$/i;

export function isValidPackFilename(filename) {
  if (typeof filename !== "string") return false;
  if (!filename || filename.includes("..") || filename.includes("/") || filename.includes("\\")) {
    return false;
  }
  return SAFE_PACK_FILE_RE.test(filename);
}

export function createPacksAdapter({
  readDistFile = null,
  upstreamBase = "",
  fetchFn = globalThis.fetch,
} = {}) {
  async function readCatalog(env = {}) {
    if (readDistFile) {
      const raw = await readDistFile("catalog.json");
      if (raw) {
        return JSON.parse(new TextDecoder().decode(raw));
      }
    }
    if (env.PACKS_R2 && typeof env.PACKS_R2.get === "function") {
      const obj = await env.PACKS_R2.get("catalog.json");
      if (obj) {
        return await obj.json();
      }
    }
    const base = (env.PACKS_UPSTREAM_URL || upstreamBase || "").replace(/\/+$/, "");
    if (base && fetchFn) {
      const resp = await fetchFn(`${base}/catalog.json`);
      if (resp.ok) {
        return await resp.json();
      }
    }
    const err = new Error("Content pack catalog is not available on this gateway");
    err.status = 404;
    err.code = "PACK_CATALOG_NOT_FOUND";
    throw err;
  }

  async function getCatalog(env = {}) {
    const doc = await readCatalog(env);
    return {
      ok: true,
      schema_ver: doc.schema_ver ?? 1,
      key_id: doc.key_id || "zonhand-pack-2026-v1",
      pubkey_hex: doc.pubkey_hex || "",
      total_packs: doc.total_packs ?? (Array.isArray(doc.packs) ? doc.packs.length : 0),
      total_items: doc.total_items ?? 0,
      total_bytes: doc.total_bytes ?? 0,
      packs: Array.isArray(doc.packs) ? doc.packs : [],
    };
  }

  async function getPackBinary(rawFilename, env = {}) {
    let filename = rawFilename;
    try {
      filename = decodeURIComponent(String(rawFilename || ""));
    } catch {
      const err = new Error("Malformed pack filename encoding");
      err.status = 400;
      err.code = "INVALID_PACK_NAME";
      throw err;
    }
    if (!isValidPackFilename(filename)) {
      const err = new Error("Invalid pack filename");
      err.status = 400;
      err.code = "INVALID_PACK_NAME";
      throw err;
    }

    let bytes = null;
    if (readDistFile) {
      bytes = await readDistFile(filename);
    }
    if (!bytes && env.PACKS_R2 && typeof env.PACKS_R2.get === "function") {
      const obj = await env.PACKS_R2.get(filename);
      if (obj) {
        bytes = new Uint8Array(await obj.arrayBuffer());
      }
    }
    const base = (env.PACKS_UPSTREAM_URL || upstreamBase || "").replace(/\/+$/, "");
    if (!bytes && base && fetchFn) {
      const resp = await fetchFn(`${base}/${encodeURIComponent(filename)}`);
      if (resp.ok) {
        bytes = new Uint8Array(await resp.arrayBuffer());
      }
    }

    if (!bytes || bytes.byteLength === 0) {
      const err = new Error(`Pack not found: ${filename}`);
      err.status = 404;
      err.code = "PACK_NOT_FOUND";
      throw err;
    }

    let shaHex = "";
    try {
      const cat = await readCatalog(env);
      const entry = Array.isArray(cat?.packs)
        ? cat.packs.find((p) => p && p.filename === filename)
        : null;
      if (entry?.sha256) shaHex = entry.sha256;
    } catch {
      /* optional metadata header */
    }

    const headers = {
      "Content-Type": "application/octet-stream",
      "Content-Length": String(bytes.byteLength),
      "Cache-Control": "public, max-age=3600",
    };
    if (shaHex) headers["X-Pack-SHA256"] = shaHex;

    return { status: 200, body: bytes, headers };
  }

  return { getCatalog, getPackBinary };
}
