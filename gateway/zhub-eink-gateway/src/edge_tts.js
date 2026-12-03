/**
 * Edge Neural TTS & Vietnamese Text Normalizer for Z-Hub E-Ink Gateway.
 * Pure Web-standard ESM (Node 20+ & Cloudflare Workers compatible, zero external deps).
 */

export const TRUSTED_CLIENT_TOKEN = "6A5AA1D4EAFF4E9FB37E23D68491D6F4";
export const SEC_MS_GEC_VERSION = "1-130.0.2849.68";
export const EDGE_WSS_BASE =
  "wss://speech.platform.bing.com/consumer/speech/synthesize/readaloud/edge/v1";
export const EDGE_OUTPUT_FORMAT = "audio-24khz-48kbitrate-mono-mp3";
export const DEFAULT_VOICE = "vi-VN-HoaiMyNeural";

export const SUPPORTED_VOICES = Object.freeze({
  "vi-VN-HoaiMyNeural": { lang: "vi-VN", gender: "Female", label: "Hoài My (Vi)" },
  "vi-VN-NamMinhNeural": { lang: "vi-VN", gender: "Male", label: "Nam Minh (Vi)" },
  "en-US-AriaNeural": { lang: "en-US", gender: "Female", label: "Aria (En)" },
});

const WIN_EPOCH_OFFSET_SEC = 11644473600n;
const FIVE_MINUTES_SEC = 300n;
const HUNDRED_NS_PER_SEC = 10000000n;

const ROMAN_VALUES = { I: 1, V: 5, X: 10, L: 50, C: 100, D: 500, M: 1000 };
const STRICT_ROMAN_RE =
  /^(?=[MDCLXVI]+$)M{0,3}(CM|CD|D?C{0,3})(XC|XL|L?X{0,3})(IX|IV|V?I{0,3})$/i;

/**
 * Convert a strict Roman numeral string (1..3999) into an integer, or null if invalid.
 */
export function romanToInt(roman) {
  if (typeof roman !== "string" || !STRICT_ROMAN_RE.test(roman)) return null;
  const upper = roman.toUpperCase();
  let total = 0;
  for (let i = 0; i < upper.length; i += 1) {
    const curr = ROMAN_VALUES[upper[i]];
    const next = ROMAN_VALUES[upper[i + 1]] ?? 0;
    total += curr < next ? -curr : curr;
  }
  return total > 0 ? total : null;
}

/**
 * Decode common HTML entities cleanly without external DOM parsers.
 */
export function decodeHtmlEntities(text) {
  if (!text) return "";
  const named = {
    amp: "&",
    lt: "<",
    gt: ">",
    quot: '"',
    apos: "'",
    nbsp: " ",
    ndash: "-",
    mdash: "-",
    hellip: "...",
  };
  return text.replace(/&(#x[0-9a-fA-F]+|#\d+|[a-zA-Z]+);/g, (full, entity) => {
    if (entity[0] === "#") {
      const code =
        entity[1]?.toLowerCase() === "x"
          ? Number.parseInt(entity.slice(2), 16)
          : Number.parseInt(entity.slice(1), 10);
      return Number.isFinite(code) && code > 0 && code <= 0x10ffff
        ? String.fromCodePoint(code)
        : full;
    }
    return named[entity.toLowerCase()] ?? full;
  });
}

/**
 * Normalize Vietnamese/English prose for natural TTS synthesis:
 * - Strip [IMG] markers, HTML tags, and URLs
 * - Expand Vietnamese Roman chapters ("Chương IV" -> "Chương 4")
 * - Expand common abbreviations ("TS.", "PGS.", "NXB", "v.v.")
 */
export function normalizeTtsText(rawText) {
  if (typeof rawText !== "string") return "";

  let out = rawText
    // Remove image placeholders like [IMG], [IMG:cover.jpg], [img 1]
    .replace(/\[\s*img\b[^\]]*\]/gi, " ")
    // Remove script/style blocks completely before stripping generic tags
    .replace(/<(script|style)\b[^>]*>[\s\S]*?<\/\1>/gi, " ")
    // Replace block tags with spaces so words don't fuse together
    .replace(/<\/?(p|div|br|li|h[1-6]|tr|blockquote)\b[^>]*>/gi, " ")
    // Strip remaining HTML tags
    .replace(/<[^>]+>/g, " ");

  out = decodeHtmlEntities(out);

  // Strip URLs (http/https/www)
  out = out
    .replace(/\bhttps?:\/\/[^\s<>()]+/gi, " ")
    .replace(/\bwww\.[^\s<>()]+/gi, " ");

  // Expand Vietnamese Roman chapter/section numbers: Chương IV -> Chương 4
  out = out.replace(
    /\b(Chương|Phần|Tập|Quyển|Hồi)\s+([IVXLCDM]+)\b/gi,
    (match, label, roman) => {
      const num = romanToInt(roman);
      return num === null ? match : `${label} ${num}`;
    }
  );

  // Expand common Vietnamese abbreviations
  out = out
    .replace(/\bPGS\.\s*TS\./gi, "Phó giáo sư Tiến sĩ")
    .replace(/\bPGS\./g, "Phó giáo sư ")
    .replace(/\bGS\.\s*TS\./gi, "Giáo sư Tiến sĩ")
    .replace(/\bGS\./g, "Giáo sư ")
    .replace(/\bTS\./g, "Tiến sĩ ")
    .replace(/\bThS\./g, "Thạc sĩ ")
    .replace(/\bBS\./g, "Bác sĩ ")
    .replace(/\bNXB\b/g, "Nhà xuất bản")
    .replace(/(^|[\s,(;])v\.v\.(?=$|[\s.,;:!?)])/gi, "$1vân vân");

  // Normalize whitespace and punctuation spacing
  return out.replace(/\s+/g, " ").replace(/\s+([,.;:!?])/g, "$1").trim();
}

/**
 * Split normalized text into TTS chunks <= maxLen chars, preserving sentence/word boundaries.
 */
export function splitTtsChunks(text, maxLen = 240) {
  const clean = typeof text === "string" ? text.replace(/\s+/g, " ").trim() : "";
  if (!clean) return [];
  if (clean.length <= maxLen) return [clean];

  const chunks = [];
  const sentences = clean.split(/(?<=[.!?…;])\s+/);

  let current = "";
  const pushSegment = (segment) => {
    if (!segment) return;
    if (!current) {
      current = segment;
    } else if (current.length + 1 + segment.length <= maxLen) {
      current = `${current} ${segment}`;
    } else {
      chunks.push(current);
      current = segment;
    }
  };

  for (const sentence of sentences) {
    if (sentence.length <= maxLen) {
      pushSegment(sentence);
      continue;
    }

    // Sentence exceeds maxLen: split by clauses/words
    const words = sentence.split(/\s+/);
    for (const word of words) {
      if (word.length <= maxLen) {
        pushSegment(word);
      } else {
        if (current) {
          chunks.push(current);
          current = "";
        }
        for (let i = 0; i < word.length; i += maxLen) {
          chunks.push(word.slice(i, i + maxLen));
        }
      }
    }
  }

  if (current) chunks.push(current);
  return chunks;
}

/**
 * Generate Microsoft Edge ReadAloud `Sec-MS-GEC` SHA-256 token.
 * Aligns current time down to 5-minute intervals using Windows file-time ticks (100ns).
 */
export async function generateSecMsGec(timestampMs = Date.now()) {
  const unixSec = BigInt(Math.floor(timestampMs / 1000));
  const winSec = unixSec + WIN_EPOCH_OFFSET_SEC;
  const roundedWinSec = winSec - (winSec % FIVE_MINUTES_SEC);
  const ticks = roundedWinSec * HUNDRED_NS_PER_SEC;
  const payload = `${ticks.toString()}${TRUSTED_CLIENT_TOKEN}`;

  const encoded = new TextEncoder().encode(payload);
  const hashBuffer = await globalThis.crypto.subtle.digest("SHA-256", encoded);
  const hashBytes = new Uint8Array(hashBuffer);
  let hex = "";
  for (let i = 0; i < hashBytes.length; i += 1) {
    hex += hashBytes[i].toString(16).padStart(2, "0");
  }
  return hex.toUpperCase();
}

function escapeXml(str) {
  return String(str)
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;")
    .replace(/'/g, "&apos;");
}

function sanitizeProsodyValue(value, fallback) {
  if (typeof value !== "string") return fallback;
  const trimmed = value.trim();
  return /^[+-]?\d{1,3}(%|Hz|st)$/.test(trimmed) ? trimmed : fallback;
}

/**
 * Resolve requested voice into a supported Edge Neural voice or fallback.
 */
export function resolveVoice(voice) {
  if (typeof voice === "string" && Object.hasOwn(SUPPORTED_VOICES, voice)) {
    return voice;
  }
  return DEFAULT_VOICE;
}

/**
 * Build Edge ReadAloud SSML payload for a chunk.
 */
export function buildSsml({
  text,
  voice = DEFAULT_VOICE,
  rate = "+0%",
  pitch = "+0Hz",
  volume = "+0%",
}) {
  const safeVoice = resolveVoice(voice);
  const lang = SUPPORTED_VOICES[safeVoice]?.lang ?? "vi-VN";
  const safeRate = sanitizeProsodyValue(rate, "+0%");
  const safePitch = sanitizeProsodyValue(pitch, "+0Hz");
  const safeVolume = sanitizeProsodyValue(volume, "+0%");

  return (
    `<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='${lang}'>` +
    `<voice name='${safeVoice}'>` +
    `<prosody pitch='${safePitch}' rate='${safeRate}' volume='${safeVolume}'>` +
    `${escapeXml(text)}` +
    `</prosody></voice></speak>`
  );
}

/**
 * Generate a valid synthetic MPEG-2 Layer III (24 kHz, 48 kbps, mono) silent/tone MP3 stream
 * for deterministic offline testing (`mock=1`) without calling Microsoft Edge servers.
 */
export function generateMockMp3(text = "", chunkCount = 1) {
  // MPEG-2 Layer III, no CRC, 48 kbps (idx 6), 24000 Hz (idx 1), no padding, mono:
  // Header: 0xFF 0xF3 0x64 0xC4 -> frame size = floor(72 * 48000 / 24000) = 144 bytes
  const FRAME_SIZE = 144;
  const framesPerChunk = Math.max(2, Math.min(16, Math.ceil((text.length || 20) / 30)));
  const totalFrames = Math.max(4, framesPerChunk * Math.max(1, chunkCount));
  const out = new Uint8Array(totalFrames * FRAME_SIZE);

  for (let f = 0; f < totalFrames; f += 1) {
    const offset = f * FRAME_SIZE;
    out[offset] = 0xff;
    out[offset + 1] = 0xf3;
    out[offset + 2] = 0x64;
    out[offset + 3] = 0xc4;
    // Leave main_data / side-info zeroed (valid quiet MPEG frame)
  }
  return out;
}

function concatUint8Arrays(arrays) {
  let total = 0;
  for (const arr of arrays) total += arr.byteLength;
  const merged = new Uint8Array(total);
  let offset = 0;
  for (const arr of arrays) {
    merged.set(arr, offset);
    offset += arr.byteLength;
  }
  return merged;
}

function formatEdgeTimestamp(date = new Date()) {
  return date.toISOString().replace("Z", "0000");
}

function generateRequestId() {
  if (typeof globalThis.crypto?.randomUUID === "function") {
    return globalThis.crypto.randomUUID().replace(/-/g, "");
  }
  const bytes = new Uint8Array(16);
  globalThis.crypto.getRandomValues(bytes);
  return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
}

/**
 * Parse binary Edge TTS WebSocket frame:
 * [2-byte big-endian header length][header text][audio payload]
 */
export function extractAudioFromBinaryFrame(buffer) {
  const bytes = buffer instanceof Uint8Array ? buffer : new Uint8Array(buffer);
  if (bytes.byteLength < 2) return null;
  const headerLen = (bytes[0] << 8) | bytes[1];
  const payloadStart = 2 + headerLen;
  if (payloadStart > bytes.byteLength) return null;
  const header = new TextDecoder().decode(bytes.subarray(2, payloadStart));
  if (!header.includes("Path:audio")) return null;
  return bytes.subarray(payloadStart);
}

async function synthesizeChunkViaWs(
  chunk,
  { voice, rate, pitch, volume, timeoutMs = 15000, wsFactory }
) {
  const WebSocketCtor = wsFactory ?? globalThis.WebSocket;
  if (typeof WebSocketCtor !== "function") {
    throw new Error("WebSocket is not available in this runtime; use mock=1 for offline test");
  }

  const requestId = generateRequestId();
  const secMsGec = await generateSecMsGec();
  const wssUrl =
    `${EDGE_WSS_BASE}?TrustedClientToken=${TRUSTED_CLIENT_TOKEN}` +
    `&Sec-MS-GEC=${secMsGec}` +
    `&Sec-MS-GEC-Version=${SEC_MS_GEC_VERSION}` +
    `&ConnectionId=${requestId}`;

  const ssml = buildSsml({ text: chunk, voice, rate, pitch, volume });
  const ts = formatEdgeTimestamp();

  const speechConfigMsg =
    `X-Timestamp:${ts}\r\n` +
    `Content-Type:application/json; charset=utf-8\r\n` +
    `Path:speech.config\r\n\r\n` +
    JSON.stringify({
      context: {
        synthesis: {
          audio: {
            metadataoptions: {
              sentenceBoundaryEnabled: "false",
              wordBoundaryEnabled: "false",
            },
            outputFormat: EDGE_OUTPUT_FORMAT,
          },
        },
      },
    });

  const ssmlMsg =
    `X-RequestId:${requestId}\r\n` +
    `Content-Type:application/ssml+xml\r\n` +
    `X-Timestamp:${ts}Z\r\n` +
    `Path:ssml\r\n\r\n` +
    ssml;

  return new Promise((resolve, reject) => {
    const audioParts = [];
    let settled = false;
    const ws = new WebSocketCtor(wssUrl);
    if ("binaryType" in ws) {
      ws.binaryType = "arraybuffer";
    }

    const timer = setTimeout(() => {
      if (settled) return;
      settled = true;
      try {
        ws.close();
      } catch {
        // ignore close errors
      }
      reject(new Error(`Edge TTS synthesis timed out after ${timeoutMs}ms`));
    }, timeoutMs);

    const finish = (err) => {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      try {
        if (ws.readyState === 1 || ws.readyState === 0) ws.close();
      } catch {
        // ignore close errors
      }
      if (err) reject(err);
      else resolve(concatUint8Arrays(audioParts));
    };

    ws.addEventListener("open", () => {
      try {
        ws.send(speechConfigMsg);
        ws.send(ssmlMsg);
      } catch (err) {
        finish(err);
      }
    });

    ws.addEventListener("message", async (event) => {
      try {
        const data = event.data;
        if (typeof data === "string") {
          if (data.includes("Path:turn.end")) {
            finish(null);
          }
          return;
        }
        let buf;
        if (data instanceof ArrayBuffer) {
          buf = new Uint8Array(data);
        } else if (ArrayBuffer.isView(data)) {
          buf = new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
        } else if (typeof Blob !== "undefined" && data instanceof Blob) {
          buf = new Uint8Array(await data.arrayBuffer());
        }
        if (buf) {
          const audioChunk = extractAudioFromBinaryFrame(buf);
          if (audioChunk && audioChunk.byteLength > 0) {
            audioParts.push(audioChunk);
          }
        }
      } catch (err) {
        finish(err);
      }
    });

    ws.addEventListener("error", () => {
      finish(new Error("Edge TTS WebSocket error"));
    });

    ws.addEventListener("close", () => {
      if (!settled) {
        if (audioParts.length > 0) finish(null);
        else finish(new Error("Edge TTS WebSocket closed before audio completed"));
      }
    });
  });
}

/**
 * Synthesize text into MP3 audio (`audio/mpeg`).
 */
export async function synthesizeEdgeTts({
  text,
  voice = DEFAULT_VOICE,
  rate = "+0%",
  pitch = "+0Hz",
  volume = "+0%",
  mock = false,
  timeoutMs = 15000,
  wsFactory = null,
}) {
  const normalized = normalizeTtsText(text);
  if (!normalized) {
    const err = new Error("Text is empty after normalization");
    err.status = 400;
    err.code = "EMPTY_TTS_TEXT";
    throw err;
  }

  const resolvedVoice = resolveVoice(voice);
  const chunks = splitTtsChunks(normalized, 240);

  if (mock) {
    const audio = generateMockMp3(normalized, chunks.length);
    return {
      audio,
      contentType: "audio/mpeg",
      outputFormat: EDGE_OUTPUT_FORMAT,
      voice: resolvedVoice,
      normalizedText: normalized,
      chunks,
      mock: true,
    };
  }

  const audioSegments = [];
  for (const chunk of chunks) {
    const seg = await synthesizeChunkViaWs(chunk, {
      voice: resolvedVoice,
      rate,
      pitch,
      volume,
      timeoutMs,
      wsFactory,
    });
    audioSegments.push(seg);
  }

  return {
    audio: concatUint8Arrays(audioSegments),
    contentType: "audio/mpeg",
    outputFormat: EDGE_OUTPUT_FORMAT,
    voice: resolvedVoice,
    normalizedText: normalized,
    chunks,
    mock: false,
  };
}
