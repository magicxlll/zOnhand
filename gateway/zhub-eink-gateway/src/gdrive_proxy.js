/**
 * Google Drive Proxy for Z-Hub E-Ink Gateway.
 * - Folder listing via Google Drive `embeddedfolderview`
 * - Binary download with >25MB confirm token + cookie handling,
 *   unsafe MIME blocking, magic-byte validation, and streaming response.
 */

import { decodeHtmlEntities } from "./edge_tts.js";

export const GDRIVE_ID_REGEX = /^[a-zA-Z0-9_-]{10,128}$/;

const UNSAFE_MIMES = new Set([
  "text/html",
  "application/xhtml+xml",
  "image/svg+xml",
  "application/javascript",
  "text/javascript",
  "application/x-javascript",
  "application/ecmascript",
  "text/ecmascript",
]);

export function isValidDriveId(id) {
  return typeof id === "string" && GDRIVE_ID_REGEX.test(id);
}

/**
 * Block dangerous active/markup MIME types even if proxied through Drive.
 */
export function isUnsafeMime(contentType) {
  if (typeof contentType !== "string" || !contentType.trim()) return false;
  const mediaType = contentType.split(";")[0].trim().toLowerCase();
  if (UNSAFE_MIMES.has(mediaType)) return true;
  if (mediaType.endsWith("+xml") && mediaType.includes("svg")) return true;
  return false;
}

/**
 * Validate known ebook/document magic bytes on the leading chunk:
 * - PK\x03\x04 (ZIP / EPUB / CBZ)
 * - %PDF (PDF)
 * - BOOKMOBI (PalmDB offset 60 or direct offset 0)
 */
export function validateMagicBytes(bytes) {
  if (!(bytes instanceof Uint8Array) || bytes.byteLength < 4) {
    return { valid: false, format: null };
  }

  // PK\x03\x04 (ZIP, EPUB, CBZ)
  if (
    bytes[0] === 0x50 &&
    bytes[1] === 0x4b &&
    bytes[2] === 0x03 &&
    bytes[3] === 0x04
  ) {
    return { valid: true, format: "zip" };
  }

  // %PDF
  if (
    bytes[0] === 0x25 &&
    bytes[1] === 0x50 &&
    bytes[2] === 0x44 &&
    bytes[3] === 0x46
  ) {
    return { valid: true, format: "pdf" };
  }

  // BOOKMOBI at offset 60 (standard PalmDB header) or offset 0
  const checkAsciiAt = (offset, needle) => {
    if (bytes.byteLength < offset + needle.length) return false;
    for (let i = 0; i < needle.length; i += 1) {
      if (bytes[offset + i] !== needle.charCodeAt(i)) return false;
    }
    return true;
  };

  if (checkAsciiAt(60, "BOOKMOBI") || checkAsciiAt(0, "BOOKMOBI")) {
    return { valid: true, format: "mobi" };
  }

  return { valid: false, format: null };
}

function extractExtension(filename) {
  if (!filename || typeof filename !== "string") return "";
  const idx = filename.lastIndexOf(".");
  if (idx <= 0 || idx === filename.length - 1) return "";
  const ext = filename.slice(idx + 1).trim().toLowerCase();
  return /^[a-z0-9]{1,10}$/.test(ext) ? ext : "";
}

function stripTags(html) {
  return decodeHtmlEntities(String(html || "").replace(/<[^>]+>/g, " "))
    .replace(/\s+/g, " ")
    .trim();
}

/**
 * Parse Google Drive `embeddedfolderview?id=<id>#list` HTML into structured file list.
 */
export function parseEmbeddedFolderHtml(html, folderId) {
  const files = [];
  const seen = new Set();
  const source = String(html || "");

  // Pattern 1: Standard Drive flip-entry elements (any attribute order)
  const entryStartRegex =
    /<div\b([^>]*\bid=["']entry-([a-zA-Z0-9_-]{10,128})["'][^>]*)>/gi;
  const starts = [];
  let match;
  while ((match = entryStartRegex.exec(source)) !== null) {
    if (!/\bflip-entry(?=\s|["']|$)/i.test(match[1]) && !/entry-/i.test(match[0])) continue;
    starts.push({
      id: match[2],
      contentStart: match.index + match[0].length,
      tagStart: match.index,
    });
  }

  for (let i = 0; i < starts.length; i += 1) {
    const { id, contentStart } = starts[i];
    const nextStart = i + 1 < starts.length ? starts[i + 1].tagStart : source.length;
    const block = source.slice(contentStart, nextStart);
    if (!isValidDriveId(id) || seen.has(id)) continue;
    // Skip subfolders if marked
    if (/\/drive\/folders\//i.test(block)) continue;

    const titleMatch = block.match(
      /<div[^>]*class=["'][^"']*flip-entry-title[^"']*["'][^>]*>([\s\S]*?)<\/div>/i
    );
    const linkMatch = block.match(/<a[^>]*>([\s\S]*?)<\/a>/i);
    const name = stripTags(titleMatch?.[1] ?? linkMatch?.[1] ?? "");
    if (!name) continue;

    const sizeMatch = block.match(/\b(\d+(?:[.,]\d+)?\s*(?:B|KB|MB|GB))\b/i);
    const sizeHint = sizeMatch ? sizeMatch[1].replace(/\s+/g, " ").trim() : null;

    seen.add(id);
    files.push({
      id,
      name,
      ext: extractExtension(name),
      sizeHint,
    });
  }

  // Pattern 2: Fallback anchor extraction for simpler/alternate Drive views
  if (files.length === 0) {
    const linkRegex =
      /<a[^>]+href=["']https?:\/\/(?:drive|docs)\.google\.com\/(?:file\/d\/|open\?id=)([a-zA-Z0-9_-]{10,128})[^"']*["'][^>]*>([\s\S]*?)<\/a>/gi;
    while ((match = linkRegex.exec(source)) !== null) {
      const id = match[1];
      const name = stripTags(match[2]);
      if (!isValidDriveId(id) || !name || seen.has(id)) continue;
      seen.add(id);
      files.push({
        id,
        name,
        ext: extractExtension(name),
        sizeHint: null,
      });
    }
  }

  return {
    success: true,
    folderId,
    files,
  };
}

/**
 * Extract cookies from Fetch Response Headers (`set-cookie`) for subsequent requests.
 */
export function extractCookieHeader(headers) {
  if (!headers) return "";
  let rawCookies = [];
  if (typeof headers.getSetCookie === "function") {
    rawCookies = headers.getSetCookie();
  } else {
    const single = headers.get("set-cookie");
    if (single) {
      rawCookies = single.split(/,(?=[^;]+=[^;]+)/);
    }
  }
  const pairs = [];
  for (const entry of rawCookies) {
    const firstPart = String(entry).split(";")[0]?.trim();
    if (firstPart && firstPart.includes("=")) {
      pairs.push(firstPart);
    }
  }
  return pairs.join("; ");
}

/**
 * Parse Google Drive >25MB virus scan confirm HTML form or link.
 */
export function parseDriveConfirmUrl(html, fileId) {
  const source = String(html || "");
  const formMatch = source.match(
    /<form[^>]*id=["']download-form["'][^>]*action=["']([^"']+)["'][^>]*>([\s\S]*?)<\/form>/i
  );

  if (formMatch) {
    const action = decodeHtmlEntities(formMatch[1]);
    const formBody = formMatch[2];
    const url = new URL(
      action.startsWith("http")
        ? action
        : `https://drive.usercontent.google.com${action.startsWith("/") ? "" : "/"}${action}`
    );

    const inputRegex = /<input\b([^>]+)>/gi;
    let inputMatch;
    while ((inputMatch = inputRegex.exec(formBody)) !== null) {
      const attrs = inputMatch[1];
      const nameMatch = attrs.match(/name=["']([^"']+)["']/i);
      const valMatch = attrs.match(/value=["']([^"']*)["']/i);
      if (nameMatch) {
        url.searchParams.set(nameMatch[1], decodeHtmlEntities(valMatch?.[1] ?? ""));
      }
    }
    if (!url.searchParams.has("id")) url.searchParams.set("id", fileId);
    if (!url.searchParams.has("export")) url.searchParams.set("export", "download");
    return url.toString();
  }

  // Fallback confirm token/uuid patterns
  const confirmMatch = source.match(/[?&;]confirm=([0-9A-Za-z_-]+)/i);
  const uuidMatch = source.match(/[?&;]uuid=([0-9A-Za-z_-]+)/i);
  if (confirmMatch) {
    const url = new URL("https://drive.usercontent.google.com/download");
    url.searchParams.set("id", fileId);
    url.searchParams.set("export", "download");
    url.searchParams.set("confirm", confirmMatch[1]);
    if (uuidMatch) url.searchParams.set("uuid", uuidMatch[1]);
    return url.toString();
  }

  return null;
}

async function fetchWithTimeout(fetchFn, url, options = {}, timeoutMs = 15000) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), timeoutMs);
  try {
    return await fetchFn(url, { ...options, signal: controller.signal });
  } finally {
    clearTimeout(timer);
  }
}

/**
 * List files in a public Google Drive folder.
 */
export async function listDriveFolder(
  folderId,
  { fetchFn = globalThis.fetch, timeoutMs = 15000 } = {}
) {
  if (!isValidDriveId(folderId)) {
    const err = new Error("Invalid Google Drive folder id");
    err.status = 400;
    err.code = "INVALID_FOLDER_ID";
    throw err;
  }

  const targetUrl = `https://drive.google.com/embeddedfolderview?id=${encodeURIComponent(
    folderId
  )}#list`;
  const resp = await fetchWithTimeout(
    fetchFn,
    targetUrl,
    {
      headers: {
        "User-Agent": "Mozilla/5.0 (compatible; ZHubEinkGateway/1.0)",
        Accept: "text/html,application/xhtml+xml",
      },
      redirect: "follow",
    },
    timeoutMs
  );

  if (!resp.ok) {
    const err = new Error(`Google Drive folder request failed (${resp.status})`);
    err.status = resp.status >= 400 && resp.status < 500 ? 404 : 502;
    err.code = "GDRIVE_UPSTREAM_ERROR";
    throw err;
  }

  const html = await resp.text();
  return parseEmbeddedFolderHtml(html, folderId);
}

function concatChunks(chunks) {
  let total = 0;
  for (const c of chunks) total += c.byteLength;
  const out = new Uint8Array(total);
  let pos = 0;
  for (const c of chunks) {
    out.set(c, pos);
    pos += c.byteLength;
  }
  return out;
}

/**
 * Download a Google Drive file safely:
 * - Handles >25MB confirm interstitial + cookies
 * - Rejects unsafe MIME types
 * - Validates magic bytes on leading bytes before streaming remainder
 */
export async function downloadDriveFile(
  fileId,
  { fetchFn = globalThis.fetch, timeoutMs = 20000 } = {}
) {
  if (!isValidDriveId(fileId)) {
    const err = new Error("Invalid Google Drive file id");
    err.status = 400;
    err.code = "INVALID_FILE_ID";
    throw err;
  }

  const initialUrl = `https://drive.usercontent.google.com/download?id=${encodeURIComponent(
    fileId
  )}&export=download`;

  const baseHeaders = {
    "User-Agent": "Mozilla/5.0 (compatible; ZHubEinkGateway/1.0)",
    Accept: "*/*",
  };

  let resp = await fetchWithTimeout(
    fetchFn,
    initialUrl,
    { headers: baseHeaders, redirect: "follow" },
    timeoutMs
  );

  if (!resp.ok) {
    const err = new Error(`Google Drive download failed (${resp.status})`);
    err.status = resp.status >= 400 && resp.status < 500 ? 404 : 502;
    err.code = "GDRIVE_UPSTREAM_ERROR";
    throw err;
  }

  let contentType = resp.headers.get("content-type") || "";
  if (contentType.toLowerCase().includes("text/html")) {
    const cookieHeader = extractCookieHeader(resp.headers);
    const html = await resp.text();
    const confirmUrl = parseDriveConfirmUrl(html, fileId);
    if (!confirmUrl) {
      const err = new Error("Blocked unsafe HTML response from Google Drive");
      err.status = 415;
      err.code = "UNSAFE_MIME";
      throw err;
    }

    const followHeaders = { ...baseHeaders };
    if (cookieHeader) followHeaders.Cookie = cookieHeader;

    resp = await fetchWithTimeout(
      fetchFn,
      confirmUrl,
      { headers: followHeaders, redirect: "follow" },
      timeoutMs
    );

    if (!resp.ok) {
      const err = new Error(`Google Drive confirmed download failed (${resp.status})`);
      err.status = resp.status >= 400 && resp.status < 500 ? 404 : 502;
      err.code = "GDRIVE_UPSTREAM_ERROR";
      throw err;
    }
    contentType = resp.headers.get("content-type") || "";
  }

  if (isUnsafeMime(contentType)) {
    try {
      await resp.body?.cancel?.();
    } catch {
      // ignore cancel errors
    }
    const err = new Error(`Blocked unsafe MIME type: ${contentType}`);
    err.status = 415;
    err.code = "UNSAFE_MIME";
    throw err;
  }

  if (!resp.body) {
    const bytes = new Uint8Array(await resp.arrayBuffer());
    const magic = validateMagicBytes(bytes);
    if (!magic.valid) {
      const err = new Error("Blocked file with unrecognized or unsafe magic bytes");
      err.status = 415;
      err.code = "INVALID_MAGIC_BYTES";
      throw err;
    }
    return buildBinaryStreamResponse(
      new ReadableStream({
        start(controller) {
          controller.enqueue(bytes);
          controller.close();
        },
      }),
      resp,
      magic.format
    );
  }

  // Read leading chunks (up to >= 68 bytes) to validate Magic Bytes without buffering huge files
  const reader = resp.body.getReader();
  const headChunks = [];
  let headBytesLen = 0;

  while (headBytesLen < 68) {
    const { value, done } = await reader.read();
    if (done) break;
    if (value && value.byteLength > 0) {
      headChunks.push(value);
      headBytesLen += value.byteLength;
    }
  }

  const head = concatChunks(headChunks);
  const magic = validateMagicBytes(head);
  if (!magic.valid) {
    try {
      await reader.cancel();
    } catch {
      // ignore cancel errors
    }
    const err = new Error("Blocked file with unrecognized or unsafe magic bytes");
    err.status = 415;
    err.code = "INVALID_MAGIC_BYTES";
    throw err;
  }

  const stream = new ReadableStream({
    start(controller) {
      if (head.byteLength > 0) controller.enqueue(head);
    },
    async pull(controller) {
      const { value, done } = await reader.read();
      if (done) {
        controller.close();
        return;
      }
      if (value) controller.enqueue(value);
    },
    cancel(reason) {
      return reader.cancel(reason);
    },
  });

  return buildBinaryStreamResponse(stream, resp, magic.format);
}

function buildBinaryStreamResponse(stream, upstreamResp, format) {
  const headers = new Headers();
  const mimeByFormat = {
    zip: "application/zip",
    pdf: "application/pdf",
    mobi: "application/x-mobipocket-ebook",
  };
  const upstreamType = upstreamResp.headers.get("content-type");
  headers.set(
    "Content-Type",
    upstreamType && !isUnsafeMime(upstreamType)
      ? upstreamType
      : mimeByFormat[format] || "application/octet-stream"
  );

  const disposition = upstreamResp.headers.get("content-disposition");
  if (disposition) headers.set("Content-Disposition", disposition);
  const contentLength = upstreamResp.headers.get("content-length");
  if (contentLength) headers.set("Content-Length", contentLength);
  headers.set("X-Content-Type-Options", "nosniff");
  headers.set("X-Detected-Format", format);

  return {
    status: 200,
    headers,
    body: stream,
    format,
  };
}
