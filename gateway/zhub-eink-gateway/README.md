# Z-Hub E-Ink Gateway (`zhub-eink-gateway`)

Gateway nhẹ, **0 dependency npm**, chạy đồng thời trên **Node 20+ ESM** (local dev/simulator) và **Cloudflare Workers** (production cloud cho thiết bị E-Ink `zOnhand` / Metalio Plus 4.7").

---

## 1. Kiến trúc: Mode A (Cloud Gateway) vs Plan C (LAN Bridge)

- **Mode A — Độc lập qua Wi-Fi (`Cloudflare Worker`):**
  - Thiết bị `zOnhand` gọi trực tiếp `https://<worker>.workers.dev/api/eink/*`.
  - Gateway xử lý:
    - Chuẩn hóa văn bản tiếng Việt + gọi Microsoft Edge Neural TTS (`audio/mpeg` 24 kHz mono).
    - Proxy Google Drive (duyệt thư mục `embeddedfolderview`, vượt xác nhận file >25MB, chặn MIME độc hại, kiểm tra Magic Bytes `PK\x03\x04` / `%PDF` / `BOOKMOBI`).
    - Adapter đọc truyện chữ/tranh công khai (WP REST / HTML) có **SSRF Guard** nghiêm ngặt + nguồn `demo_ztruyen` offline 100%.
- **Plan C — Hybrid cùng app `Z-Truyen` (`LAN Bridge`):**
  - Khi máy đọc sách và app `Z-Truyen` (`shelf_server.dart`) dùng chung Wi-Fi, module `src/plan_c_bridge.js` chuyển đổi các endpoint LAN `/api/health`, `/opds/*`, `/opds/gdrive`, `/kosync/users/auth` sang chuẩn JSON `/api/eink/*`.

---

## 2. Danh sách API Routes

| Method | Route | Mô tả |
| :--- | :--- | :--- |
| `GET` | `/api/eink/health` | Kiểm tra trạng thái gateway, version, chế độ, số nguồn |
| `GET` | `/api/eink/sources` | Danh sách nguồn truyện (`demo_ztruyen`, `wp_public`, `html_novel`, `html_comic`) |
| `GET` | `/api/eink/books?source=demo_ztruyen&tab=hot&q=&page=1&limit=12` | Duyệt / tìm kiếm danh sách truyện |
| `GET` | `/api/eink/book?source=demo_ztruyen&url=...` | Chi tiết sách & danh sách chương |
| `GET` | `/api/eink/chapter?source=demo_ztruyen&url=...` | Nội dung chương dạng UTF-8 JSON sạch |
| `GET` | `/api/eink/comic/chapter?source=demo_ztruyen&url=...&w=684&bpp=4` | Danh sách dải ảnh truyện tranh (`strips`) |
| `GET` | `/api/eink/comic/strip?source=demo_ztruyen&page=0&w=684&bpp=4` | Ảnh strip hợp lệ (sinh BMP 4-bit/8-bit grayscale thuần JS cho demo) |
| `POST` | `/api/eink/tts` | Tổng hợp giọng đọc `audio/mpeg` (`vi-VN-HoaiMyNeural`, `vi-VN-NamMinhNeural`, `en-US-AriaNeural`). Hỗ trợ `mock: true` hoặc `?mock=1` |
| `GET` | `/api/eink/gdrive/folder?id=<folderId>` *(alias `/api/gdrive/folder`)* | Liệt kê file trong thư mục Google Drive công khai |
| `GET` | `/api/eink/gdrive/download?id=<fileId>` *(alias `/api/gdrive/download`)* | Tải file nhị phân an toàn (confirm >25MB, chặn HTML/SVG/JS, kiểm tra Magic Bytes) |
| `GET` | `/api/eink/bridge/health?bridgeUrl=http://<lan-ip>:<port>` | Chuẩn hóa `/api/health` từ `Z-Truyen` LAN |
| `GET` | `/api/eink/bridge/opds?bridgeUrl=...&path=/opds/catalog` | Chuẩn hóa OPDS Atom XML/JSON sang `/api/eink/books` |
| `GET` | `/api/eink/bridge/gdrive?bridgeUrl=...&id=...` | Chuẩn hóa `/opds/gdrive` sang `/api/eink/gdrive/folder` |
| `POST` | `/api/eink/bridge/kosync/auth?bridgeUrl=...` | Chuẩn hóa xác thực `/kosync/users/auth` |

---

## 3. Chạy Local & Kiểm thử (Node 20+)

```sh
cd gateway/zhub-eink-gateway

# Chạy toàn bộ unit & integration test (100% offline)
npm test

# Khởi động server local tại http://127.0.0.1:8787
PORT=8787 npm start
```

Ví dụ kiểm tra nhanh với `curl`:

```sh
curl -s http://127.0.0.1:8787/api/eink/health
curl -s "http://127.0.0.1:8787/api/eink/books?source=demo_ztruyen"
curl -s -X POST http://127.0.0.1:8787/api/eink/tts \
  -H "Content-Type: application/json" \
  -d '{"text":"Chương IV: TS. Nguyễn văn A đọc sách NXB Trẻ.","mock":true}' \
  --output /tmp/test_tts.mp3
```

---

## 4. Triển khai lên Cloudflare Workers

1. Cài hoặc dùng Wrangler CLI (`npx wrangler` — không cần thêm dependency vào `package.json`):
   ```sh
   npx wrangler login
   ```
2. Kiểm tra cấu hình trong `wrangler.toml` (chú ý không ghi `account_id` hay secret vào file git).
3. Chạy thử local bằng Wrangler hoặc deploy:
   ```sh
   npx wrangler dev
   npx wrangler deploy
   ```
