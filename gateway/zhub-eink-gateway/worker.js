/**
 * Z-Hub E-Ink Gateway Shared Router & Cloudflare Worker Entrypoint.
 * Zero external dependencies — Web Standards Request/Response (Node 20+ & CF Workers).
 */

import { synthesizeEdgeTts, SUPPORTED_VOICES, DEFAULT_VOICE } from "./src/edge_tts.js";
import { listDriveFolder, downloadDriveFile } from "./src/gdrive_proxy.js";
import {
  GATEWAY_VERSION,
  listSources,
  getBooks,
  getBookDetail,
  getChapterContent,
  getComicChapter,
  getComicStrip,
} from "./src/sources_adapter.js";
import { createPlanCBridge } from "./src/plan_c_bridge.js";
import { createPacksAdapter } from "./src/packs_adapter.js";

const CORS_HEADERS = Object.freeze({
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
  "Access-Control-Allow-Headers":
    "Content-Type, Authorization, X-User-Name, X-User-Key, X-Auth-User, X-Auth-Key",
  "Access-Control-Max-Age": "86400",
});

function withCors(headers = {}) {
  const merged = new Headers(headers);
  for (const [k, v] of Object.entries(CORS_HEADERS)) {
    if (!merged.has(k)) merged.set(k, v);
  }
  return merged;
}

function jsonResponse(payload, status = 200, extraHeaders = {}) {
  const headers = withCors({
    "Content-Type": "application/json; charset=utf-8",
    ...extraHeaders,
  });
  return new Response(JSON.stringify(payload), { status, headers });
}

function errorResponse(err, fallbackStatus = 500) {
  const status = Number.isInteger(err?.status) ? err.status : fallbackStatus;
  const code = err?.code || (status === 400 ? "BAD_REQUEST" : "INTERNAL_ERROR");
  const message = err?.message || "Unexpected gateway error";
  return jsonResponse({ success: false, error: { code, message } }, status);
}

function parseBoolParam(val) {
  if (val === true || val === 1) return true;
  if (typeof val !== "string") return false;
  const v = val.trim().toLowerCase();
  return v === "1" || v === "true" || v === "yes";
}

export function createGatewayApp({
  fetchFn = globalThis.fetch,
  wsFactory = null,
  runtime = "cloudflare-worker",
  bridgeBaseUrl = "",
  readPackDistFile = null,
  packsUpstreamBase = "",
} = {}) {
  const packsAdapter = createPacksAdapter({
    readDistFile: readPackDistFile,
    upstreamBase: packsUpstreamBase,
    fetchFn,
  });
  return {
    async fetch(request, env = {}) {
      const method = request.method.toUpperCase();
      if (method === "OPTIONS") {
        return new Response(null, { status: 204, headers: withCors() });
      }

      const url = new URL(request.url);
      const path = url.pathname.replace(/\/+$/, "") || "/";
      const sp = url.searchParams;

      try {
        // 1. Health check
        if (method === "GET" && (path === "/api/eink/health" || path === "/api/health")) {
          const sources = listSources().sources;
          return jsonResponse({
            ok: true,
            service: "zhub-eink-gateway",
            version: GATEWAY_VERSION,
            mode: env.GATEWAY_MODE || "hybrid",
            runtime,
            sourcesCount: sources.length,
            ttsVoices: Object.keys(SUPPORTED_VOICES),
            timestamp: new Date().toISOString(),
          });
        }

        // 2. Sources list
        if (method === "GET" && path === "/api/eink/sources") {
          return jsonResponse(listSources());
        }

        // 3. Books catalog / search
        if (method === "GET" && path === "/api/eink/books") {
          const result = await getBooks({
            source: sp.get("source") || env.DEFAULT_SOURCE || "demo_ztruyen",
            tab: sp.get("tab") || "hot",
            q: sp.get("q") || "",
            page: sp.get("page") || "1",
            limit: sp.get("limit") || "12",
            baseUrl: sp.get("baseUrl") || "",
            fetchFn,
          });
          return jsonResponse(result);
        }

        // 4. Book detail + chapter list
        if (method === "GET" && path === "/api/eink/book") {
          const result = await getBookDetail({
            source: sp.get("source") || env.DEFAULT_SOURCE || "demo_ztruyen",
            url: sp.get("url") || "",
            fetchFn,
          });
          return jsonResponse(result);
        }

        // 5. Novel chapter text (clean UTF-8 JSON)
        if (method === "GET" && path === "/api/eink/chapter") {
          const result = await getChapterContent({
            source: sp.get("source") || env.DEFAULT_SOURCE || "demo_ztruyen",
            url: sp.get("url") || "",
            fetchFn,
          });
          return jsonResponse(result);
        }

        // 6. Comic chapter strip manifest
        if (method === "GET" && path === "/api/eink/comic/chapter") {
          const result = await getComicChapter({
            source: sp.get("source") || env.DEFAULT_SOURCE || "demo_ztruyen",
            url: sp.get("url") || "",
            w: sp.get("w") || "684",
            bpp: sp.get("bpp") || "4",
            fetchFn,
          });
          return jsonResponse(result);
        }

        // 7. Comic strip binary image
        if (method === "GET" && path === "/api/eink/comic/strip") {
          const strip = await getComicStrip({
            source: sp.get("source") || env.DEFAULT_SOURCE || "demo_ztruyen",
            page: sp.get("page") || "0",
            w: sp.get("w") || "684",
            h: sp.get("h") || "960",
            bpp: sp.get("bpp") || "4",
            img: sp.get("img") || "",
            fetchFn,
          });
          return new Response(strip.body, {
            status: strip.status,
            headers: withCors({
              "Content-Type": strip.contentType,
              ...(strip.headers || {}),
            }),
          });
        }

        // 8. Edge Neural TTS synthesis (POST JSON or GET query)
        if (path === "/api/eink/tts" && (method === "POST" || method === "GET")) {
          let body = {};
          if (method === "POST") {
            const rawBody = await request.text();
            if (rawBody.trim()) {
              try {
                body = JSON.parse(rawBody);
              } catch {
                return jsonResponse(
                  {
                    success: false,
                    error: { code: "INVALID_JSON", message: "Malformed JSON request body" },
                  },
                  400
                );
              }
            }
          }

          const text = body.text ?? sp.get("text") ?? "";
          const voice = body.voice ?? sp.get("voice") ?? DEFAULT_VOICE;
          const rate = body.rate ?? sp.get("rate") ?? "+0%";
          const pitch = body.pitch ?? sp.get("pitch") ?? "+0Hz";
          const volume = body.volume ?? sp.get("volume") ?? "+0%";
          const mock = parseBoolParam(body.mock) || parseBoolParam(sp.get("mock"));

          const tts = await synthesizeEdgeTts({
            text,
            voice,
            rate,
            pitch,
            volume,
            mock,
            wsFactory,
          });

          return new Response(tts.audio, {
            status: 200,
            headers: withCors({
              "Content-Type": tts.contentType,
              "Content-Length": String(tts.audio.byteLength),
              "X-TTS-Voice": tts.voice,
              "X-TTS-Chunks": String(tts.chunks.length),
              "X-TTS-Mock": tts.mock ? "1" : "0",
              "Cache-Control": "no-store",
            }),
          });
        }

        // 9. Google Drive folder listing
        if (
          method === "GET" &&
          (path === "/api/eink/gdrive/folder" || path === "/api/gdrive/folder")
        ) {
          const folderId = sp.get("id") || "";
          const result = await listDriveFolder(folderId, { fetchFn });
          return jsonResponse(result);
        }

        // 10. Google Drive safe binary download
        if (
          method === "GET" &&
          (path === "/api/eink/gdrive/download" || path === "/api/gdrive/download")
        ) {
          const fileId = sp.get("id") || "";
          const result = await downloadDriveFile(fileId, { fetchFn });
          return new Response(result.body, {
            status: result.status,
            headers: withCors(result.headers),
          });
        }

        // 11. External Content Packs (.zpk catalog & binary download -> microSD)
        if (method === "GET" && (path === "/api/eink/packs/catalog" || path === "/v1/packs/catalog")) {
          const result = await packsAdapter.getCatalog(env);
          return jsonResponse(result);
        }
        if (method === "GET" && (path.startsWith("/api/eink/packs/") || path.startsWith("/v1/packs/"))) {
          const prefix = path.startsWith("/api/eink/packs/") ? "/api/eink/packs/" : "/v1/packs/";
          const filePart = path.slice(prefix.length);
          const packRes = await packsAdapter.getPackBinary(filePart, env);
          return new Response(packRes.body, {
            status: packRes.status,
            headers: withCors(packRes.headers),
          });
        }

        // 12. Plan C LAN Bridge endpoints (Z-Truyen shelf_server.dart)
        if (path.startsWith("/api/eink/bridge/")) {
          const targetBridgeUrl =
            sp.get("bridgeUrl") || env.LAN_BRIDGE_URL || bridgeBaseUrl || "";
          const bridge = createPlanCBridge({ baseUrl: targetBridgeUrl, fetchFn });

          if (method === "GET" && path === "/api/eink/bridge/health") {
            return jsonResponse(await bridge.health());
          }
          if (method === "GET" && path === "/api/eink/bridge/opds") {
            return jsonResponse(await bridge.opds(sp.get("path") || "/opds/catalog"));
          }
          if (method === "GET" && path === "/api/eink/bridge/gdrive") {
            return jsonResponse(await bridge.gdrive(sp.get("id") || ""));
          }
          if (method === "POST" && path === "/api/eink/bridge/kosync/auth") {
            const payload = await request.json().catch(() => ({}));
            const result = await bridge.kosyncAuth(payload);
            return jsonResponse(result, result.authorized ? 200 : 401);
          }
        }

        return jsonResponse(
          {
            success: false,
            error: {
              code: "NOT_FOUND",
              message: `Route not found: ${method} ${path}`,
            },
          },
          404
        );
      } catch (err) {
        return errorResponse(err);
      }
    },
  };
}

const defaultWorkerApp = createGatewayApp({ runtime: "cloudflare-worker" });
export default defaultWorkerApp;
