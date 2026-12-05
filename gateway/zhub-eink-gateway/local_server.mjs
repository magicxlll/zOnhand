/**
 * Local Node 20+ HTTP server for Z-Hub E-Ink Gateway (`127.0.0.1:8787`).
 * Bridges Node `http` server directly into the Web-standard Cloudflare Worker router.
 */

import http from "node:http";
import fs from "node:fs/promises";
import path from "node:path";
import { Readable } from "node:stream";
import { fileURLToPath, pathToFileURL } from "node:url";
import { createGatewayApp } from "./worker.js";

const DEFAULT_PACKS_DIST_DIR = path.resolve(
  path.dirname(fileURLToPath(import.meta.url)),
  "../../content-packs/dist"
);

function toWebHeaders(nodeHeaders) {
  const headers = new Headers();
  for (const [key, value] of Object.entries(nodeHeaders)) {
    if (value === undefined) continue;
    if (Array.isArray(value)) {
      for (const item of value) headers.append(key, item);
    } else {
      headers.set(key, String(value));
    }
  }
  return headers;
}

export async function startLocalServer({
  port = Number(process.env.PORT || 8787),
  host = "127.0.0.1",
  fetchFn = globalThis.fetch,
  wsFactory = null,
  bridgeBaseUrl = process.env.LAN_BRIDGE_URL || "",
  packsDistDir = process.env.PACKS_DIST_DIR || DEFAULT_PACKS_DIST_DIR,
} = {}) {
  const resolvedDistDir = path.resolve(packsDistDir);
  async function readPackDistFile(filename) {
    if (!filename || filename.includes("/") || filename.includes("\\") || filename.includes("..")) {
      return null;
    }
    const target = path.resolve(resolvedDistDir, filename);
    if (!target.startsWith(resolvedDistDir + path.sep)) return null;
    try {
      return new Uint8Array(await fs.readFile(target));
    } catch {
      return null;
    }
  }

  const app = createGatewayApp({
    fetchFn,
    wsFactory,
    runtime: "node",
    bridgeBaseUrl,
    readPackDistFile,
  });

  const server = http.createServer(async (req, res) => {
    try {
      const origin = `http://${req.headers.host || `${host}:${port}`}`;
      const url = new URL(req.url || "/", origin).toString();
      const method = (req.method || "GET").toUpperCase();

      const hasBody = method !== "GET" && method !== "HEAD";
      const bodyChunks = [];
      if (hasBody) {
        for await (const chunk of req) {
          bodyChunks.push(chunk);
        }
      }

      const webReq = new Request(url, {
        method,
        headers: toWebHeaders(req.headers),
        body: hasBody ? Buffer.concat(bodyChunks) : undefined,
      });

      const webRes = await app.fetch(webReq, process.env);
      const outHeaders = {};
      webRes.headers.forEach((value, key) => {
        outHeaders[key] = value;
      });
      res.writeHead(webRes.status, outHeaders);

      if (!webRes.body) {
        res.end();
        return;
      }

      const nodeStream = Readable.fromWeb(webRes.body);
      nodeStream.on("error", () => {
        if (!res.writableEnded) res.end();
      });
      nodeStream.pipe(res);
    } catch (err) {
      if (!res.headersSent) {
        res.writeHead(500, { "Content-Type": "application/json; charset=utf-8" });
      }
      res.end(
        JSON.stringify({
          success: false,
          error: { code: "SERVER_ERROR", message: err?.message || "Internal server error" },
        })
      );
    }
  });

  await new Promise((resolve, reject) => {
    server.once("error", reject);
    server.listen(port, host, () => {
      server.removeListener("error", reject);
      resolve();
    });
  });

  const addr = server.address();
  const boundPort = typeof addr === "object" && addr ? addr.port : port;
  return { server, host, port: boundPort };
}

const isEntrypoint =
  process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href;

if (isEntrypoint) {
  startLocalServer()
    .then(({ host, port }) => {
      console.log(`Z-Hub E-Ink Gateway listening on http://${host}:${port}`);
    })
    .catch((err) => {
      console.error("Failed to start Z-Hub E-Ink Gateway:", err);
      process.exitCode = 1;
    });
}
