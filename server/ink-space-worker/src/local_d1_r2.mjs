// SPDX-License-Identifier: Apache-2.0
// Local D1 (node:sqlite) + R2 shim with exact read/write telemetry.
import fs from 'node:fs';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';

export function createLocalEnv(opts = {}) {
  const dbPath = opts.dbPath || ':memory:';
  const r2Dir = opts.r2Dir || null;
  const db = new DatabaseSync(dbPath);
  const telemetry = { d1Reads: 0, d1Writes: 0, r2Puts: 0, r2Gets: 0, r2Bytes: 0 };

  if (opts.schemaSqlPath) {
    const sql = fs.readFileSync(opts.schemaSqlPath, 'utf8');
    db.exec(sql);
  }

  const DB = {
    prepare(query) {
      const stmt = db.prepare(query);
      const isSelect = /^\s*SELECT/i.test(query);
      let params = [];
      const bound = {
        bind(...args) {
          params = args;
          return bound;
        },
        async first() {
          const row = stmt.get(...params);
          if (isSelect) telemetry.d1Reads += row ? 1 : 0;
          else telemetry.d1Writes += 1;
          return row || null;
        },
        async all() {
          const rows = stmt.all(...params);
          if (isSelect) telemetry.d1Reads += Math.max(1, rows.length);
          else telemetry.d1Writes += 1;
          return { results: rows };
        },
        async run() {
          const info = stmt.run(...params);
          if (!isSelect) telemetry.d1Writes += Math.max(1, Number(info.changes || 1));
          return { success: true, meta: { changes: info.changes } };
        },
      };
      return bound;
    },
  };

  const memObjects = new Map();
  const COVERS = {
    async put(key, bytes) {
      const buf = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes);
      telemetry.r2Puts += 1;
      telemetry.r2Bytes += buf.byteLength;
      if (r2Dir) {
        fs.mkdirSync(r2Dir, { recursive: true });
        fs.writeFileSync(path.join(r2Dir, key), buf);
      } else {
        memObjects.set(key, buf);
      }
    },
    async get(key) {
      telemetry.r2Gets += 1;
      let buf = null;
      if (r2Dir) {
        const p = path.join(r2Dir, key);
        if (fs.existsSync(p)) buf = new Uint8Array(fs.readFileSync(p));
      } else {
        buf = memObjects.get(key) || null;
      }
      if (!buf) return null;
      return {
        size: buf.byteLength,
        async arrayBuffer() {
          return buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.byteLength);
        },
      };
    },
  };

  return {
    env: {
      DB,
      COVERS,
      DEFAULT_RETENTION_DAYS: opts.retentionDays || '180',
      FEED_LIMIT: '8',
      DAILY_POST_CAP: opts.dailyPostCap || '5',
      AUTO_HIDE_REPORT_THRESHOLD: opts.reportThreshold || '3',
      ADMIN_SECRET: opts.adminSecret || 'zonhand_dev_admin',
      DISABLE_POST_COOLDOWN: opts.disableCooldown ? '1' : '',
    },
    db,
    telemetry,
    resetTelemetry() {
      telemetry.d1Reads = 0;
      telemetry.d1Writes = 0;
      telemetry.r2Puts = 0;
      telemetry.r2Gets = 0;
      telemetry.r2Bytes = 0;
    },
    close() {
      db.close();
    },
  };
}
