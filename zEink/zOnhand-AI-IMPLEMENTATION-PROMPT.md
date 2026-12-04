# Prompt giao AI agent triển khai zOnhand

Bạn là AI coding agent cấp senior embedded systems, e-reader UI, E Ink rendering, firmware architecture và serverless backend. Hãy triển khai zOnhand trực tiếp trong repository project hiện tại, tuân thủ đặc tả:

- `zOnhand-FW-SPEC.md` (bản hardware-specific cuối cùng)

Đặc tả là hợp đồng sản phẩm. Không được thay bằng cách diễn giải đơn giản hơn mà không báo cáo.

## Sản phẩm và phần cứng đích

- Thiết bị: Metalio E-Ink 4 Plus.
- Theo thông tin chủ dự án: ESP32-S31, 320 MHz, RISC-V.
- Màn hình: Carta E-Ink 4.7 inch, 684 × 1216 px, 297 PPI, portrait.
- Bus màn hình parallel, driver EPDiy.
- Firmware: zOnhand, thế giới sách trên tay bạn.
- **Lưu ý xác minh:** tra codebase, SDK, board config, datasheet và EPDiy đã tích hợp. Không tự khẳng định part number, memory, PSRAM, pin, waveform hoặc API nếu chưa xác minh. Nếu “ESP32-S31” không khớp với target thực tế, ghi lại trong `docs/hardware-validation.md`, dùng adapter và dừng trước khi khóa cấu hình phần cứng sai.
- Với canvas 684 × 1216, payload lý thuyết là khoảng 104 KiB ở 1bpp, 208 KiB ở 2bpp và 416 KiB ở 4bpp trước stride/alignment. Không mặc định cấp phát hai full framebuffer 4bpp trong internal RAM; lấy format/stride/số buffer từ EPDiy probe.

### Quy tắc alias trong Không gian Mực

Mặc định ưu tiên `drifting_alias` để giảm khả năng người xem tự liên hệ các Tin sách cùng một người. Nếu sản phẩm cho phép `fixed_alias`, phải cảnh báo rõ rằng server không có user search/profile nhưng người xem vẫn có thể tự nhận ra các Tin sách trùng biệt danh. Không dùng tên thật làm mặc định.


## Nguyên tắc bắt buộc

1. Reader là tính năng số một. Chất lượng chữ, latency lật trang, ổn định và pin quan trọng hơn Home, sưu tầm hoặc mạng.
2. V1 render native 684 × 1216 portrait, integer pixel; không dùng browser, CSS canvas hoặc UI framework nặng.
3. Reader không gọi network, không load Home scene, không decode cover, không chạy LuckEngine và không chờ economy transaction trong đường lật trang.
4. Không tự tạo worker/timer animation nền. Không animation loop.
5. Offline-first cho Reader, Reading Ledger, Mực, achievements, inventory và Home. Không gian Mực có cache/outbox và phải suy giảm êm khi mất mạng.
6. Không có user search, profile page, follow, DM, contact discovery, location, bảng xếp hạng cá nhân hoặc thông tin cá nhân thật trong Không gian Mực.
7. Không mở comment tự do trong phiên bản đầu. Chỉ có Tin sách, lời bình phẩm ngắn, like và lưu sách local. Comment phase sau đòi moderation/anti-spam riêng.
8. Không thêm dependency/framework nặng nếu codebase hiện có đã có native path phù hợp.
9. Không hard-code content/economy/UI. Dùng schema/content pack/config versioned.
10. Thực hiện thay đổi nhỏ, build/test sau mỗi phase. Không xóa hoặc ghi đè chức năng cũ nếu chưa hiểu tác dụng.

## Quy trình bắt đầu — phải làm theo

### Bước 1: Khảo sát repository

- Đọc README, build files, platform config, HAL/display driver, EPDiy version, reader rendering, font pipeline, input, storage, power management và test harness.
- Tạo `docs/implementation-plan.md` ghi kiến trúc hiện có, điểm gắn module, các rủi ro và kế hoạch từng phase.
- Tạo `docs/hardware-validation.md` với bảng `VERIFIED` / `UNVERIFIED`; chỉ đánh dấu VERIFIED khi có bằng chứng trong code/board probe.
- Nếu chưa thể build hoặc chưa có board, báo chính xác điều gì đang thiếu; tiếp tục mock/host work nếu có thể.

### Bước 2: Chốt adapter phần cứng

- Tạo `TargetDisplayProfile` duy nhất cho 684 × 1216 portrait.
- Tạo hoặc cập nhật EPDiy adapter đúng phiên bản đang dùng.
- Kiểm tra framebuffer format, stride, byte order, alignment, waveform và refresh capability từ code/thực nghiệm.
- Tạo `MockEpdiyDisplay` cho host test.
- Không giả định EPDiy dùng framebuffer 1bpp/2bpp. Nếu thư viện thực tế yêu cầu format khác, render internal 1bpp/2bpp và convert qua adapter một cách rõ ràng.

### Bước 3: Native renderer nhẹ

Triển khai `zOnhandRenderer` với các API tối thiểu:

```text
clear
set_pixel
draw_line
draw_rect
fill_rect
draw_polygon
draw_bitmap_1bpp
draw_bitmap_native_format
draw_text_utf8
measure_text
wrap_utf8
clip_rect
hatch_fill
dot_fill
invert_rect
submit_dirty_rects
```

Yêu cầu:

- integer pixel geometry;
- không heap allocation trong render hot path;
- không RGBA framebuffer trên target;
- không runtime blur, antialias, alpha compositing hoặc fractional transform;
- stride/format được lấy từ adapter, không hard-code trong component;
- clipping và dirty-rect union có unit test;
- font glyph cache bounded và có fallback glyph ổn định.

### Bước 4: Font và tiếng Việt

- Ưu tiên UI sans Be Vietnam Pro subset `latin-vietnamese`, có license.
- Literata chỉ dùng cho hero/heading ngắn nếu memory budget cho phép.
- Kiểm tra tiếng Việt đầy đủ dấu và tổ hợp Unicode; không cắt giữa codepoint/combining marks.
- Tạo page/snapshot test gồm: `Trường, Nguyễn, Đọc sách, ă â ê ô ơ ư, ấ ầ ẩ ẫ ậ`.
- Không đưa font online hoặc phụ thuộc font hệ điều hành chưa biết.

### Bước 5: Home và hero cover

Triển khai Home theo pixel profile trong spec:

- masthead tối giản;
- hero cover của active/pinned/recent book;
- cover không méo, crop/focal point hợp lý;
- title/author/progress/Continue Reading;
- fallback cover khi thiếu/hỏng;
- shelf/room tối đa 6 layer và slot cố định;
- Quiet Mode và PowerSaver.

CoverPipeline chạy ngoài Reader: decode/crop/grayscale/dither/pack/cache. Không giữ full-resolution cover trong internal RAM nếu không cần. Không phủ text lên ảnh bìa.

### Bước 6: Core đọc và thành tích

Triển khai theo spec:

- Reading session state machine với monotonic/fake clock test;
- active time và idle timeout;
- append-only ledger/idempotency/recovery;
- Mực, soft cap và Phiếu niêm phong;
- badges nhiều cấp, medals;
- inventory, fragments, pity, anti-duplicate;
- 100 item từ content pack, không hard-code trong UI;
- reveal R0–R4 tối đa 5 frame trong v1.

### Bước 7: Không gian Mực local UX

Triển khai UI và model trước, backend sau:

- Tin sách gồm cover, title/author, display name, trạng thái `Đang đọc/Đã đọc`, lời bình phẩm ≤ 280 Unicode chars, like count và Lưu sách.
- Hỗ trợ `drifting_alias` mặc định nếu ưu tiên riêng tư; nếu cho phép `fixed_alias`, phải cảnh báo rằng người xem có thể tự liên hệ các Tin sách trùng biệt danh dù hệ thống không cung cấp user search/profile.
- Compose chọn sách từ thư viện; không nhập URL cover.
- Feed 5–8 post/trang; nút refresh chủ động; không polling.
- Offline feed cache và outbox cho post/like.
- Không có owner profile, user search, follow, DM, location, comment thread.
- Bảo vệ quyền riêng tư trong response model; không hiển thị danh sách ai đã thả tim.

### Bước 8: Cloudflare beta backend

Thiết kế Worker/D1/R2 theo API contract trong spec. Trước khi deploy:

- kiểm tra quota/giá Cloudflare trên tài liệu chính thức, ghi ngày trong `docs/ink-space-capacity.md`;
- tạo D1 migrations/indexes;
- dùng cursor pagination, `LIMIT`, query indexed, không `SELECT *` ở feed;
- rate limit theo installation token;
- idempotency cho create post/like;
- không endpoint tìm user hoặc lịch sử post theo owner;
- không nhận book file/ảnh cover tùy ý ở v1; canonicalize/dedupe cover;
- report/soft delete/admin moderation tối thiểu;
- dùng Turnstile chỉ khi flow phù hợp; validate token server-side;
- không để secret/token trong firmware source hoặc public config.

Tải kiểm thử tối thiểu: 500 account seeded; profile 100 DAU; stress 500 DAU; đo request, D1 rows read/written, R2 operations và latency. Cloudflare free có thể đủ cho beta nhỏ, nhưng không được bảo đảm quota nếu chưa test profile thực.

## Phân lớp code đề xuất

Điều chỉnh theo cấu trúc repository thật, nhưng giữ boundaries:

```text
platform/       EPDiy, input, clock, storage, power, network
renderer/       native canvas, font, bitmap, dither, dirty rect
core/           reading, reward, achievement, collection, home
content/        manifest, registry, schemas, 5 themes/100 items
services/       persistence, cover pipeline, refresh scheduler
ink_space/      API client, models, offline outbox, feed cache
server/         Worker API, D1 migrations, R2 adapter, admin/moderation
assets/         fonts, primitives, packed bitmaps, themes
```

Không tạo một module tổng hợp khổng lồ. Không để UI gọi trực tiếp SQL, EPDiy hoặc economy calculations.

## Test gates bắt buộc

### Build

- Build firmware target nếu board/toolchain có sẵn.
- Build host test/mock.
- Không có warning mới quan trọng mà chưa giải thích.

### Unit/property

- Canvas clipping, line/rect, packed stride, dirty rect alignment.
- Text UTF-8/tiếng Việt/wrapping.
- Active time, idle timeout, monotonic rollback.
- Mực/ticket 60, 120, 180; reward at-most-once.
- Pity, duplicates, fragments, Unique deterministic.
- Persistence journal replay và power loss.
- Feed parser bounded/oversized/malformed.
- Post/like idempotency.
- Không có public owner lookup.
- Không có network call trong page-turn path.

### Visual

Render exact 684 × 1216 portrait:

- Home empty/active/completed;
- cover sáng/tối/chữ sát mép/missing;
- item count 0/1/5/20/100;
- rarity và R0–R4 final frame;
- Ink Space 5–8 posts, lời bình phẩm dài;
- Reduced Motion/PowerSaver;
- tiếng Việt đầy đủ dấu.

### Hardware/power

Nếu có board:

- đo boot-to-Home;
- đo reader page-turn latency p50/p95;
- đo refresh time/ghosting/partial update;
- đo heap trước/sau Home, Gallery, feed, cover preprocess, reveal, sleep/wake;
- kiểm tra sleep/wake, panel ready timeout, mất mạng và brownout.

Nếu không có board, không tuyên bố đã pass hardware; ghi rõ chưa verify.

## Kế hoạch bàn giao

Bàn giao theo từng phase bằng commit/patch nhỏ hoặc trạng thái repository rõ ràng. Tạo/cập nhật:

- `docs/implementation-plan.md`
- `docs/hardware-validation.md`
- `docs/ink-space-capacity.md`
- code và tests
- `README` build/flash/test/run instructions
- migration/rollback instructions cho D1
- operator notes để chuyển từ Cloudflare sang VPS

Mỗi phase kết thúc bằng báo cáo ngắn:

```text
Đã làm:
Files chính:
Build/test đã chạy:
Kết quả:
Phần cứng/quota đã xác nhận:
Chưa xác nhận hoặc rủi ro:
Bước tiếp theo:
```

Không đánh dấu tính năng hoàn tất nếu test không chạy hoặc chưa nêu blocker. Không tự tạo remote services, deploy production, upload secret, hoặc xóa dữ liệu người dùng khi chưa có yêu cầu/approval cụ thể.

## Definition of Done tổng thể

- Reader đường render riêng, không bị network/gamification chặn.
- Home native 684×1216 với hero cover và fallback.
- UI tiếng Việt sắc nét và test được.
- Renderer dùng integer pixel, asset có budget, memory có đo, EPDiy boundary rõ.
- Ledger/economy/achievement/inventory có persistence, idempotency và recovery.
- 100 item load từ content pack.
- Không gian Mực hoạt động như feed sách, không phải user social graph.
- V1 không có bình luận mở.
- Offline queue không tạo post/like duplicate.
- Cloudflare beta được capacity-test đến 500 accounts; nếu chưa deploy/test, trạng thái phải ghi “chưa xác minh”.
- Privacy, report, delete, moderation và VPS migration path được tài liệu hóa.
- Tất cả test liên quan pass hoặc blocker được nêu rõ; không che giấu test chưa chạy.
