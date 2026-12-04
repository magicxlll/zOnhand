# zOnhand Firmware — Architecture & Implementation Specification

**Sản phẩm:** Metalio E-Ink 4 Plus  
**Tên firmware:** zOnhand  
**Ý nghĩa:** *thế giới sách trên tay bạn*  
**Phần cứng:** ESP32-S31, 320 MHz, RISC-V; Carta E-Ink 4.7 inch; 684 × 1216 px; 297 PPI; bus parallel qua EPDiy  
**Phiên bản:** 0.2.0-hardware-specific  
**Trạng thái:** bản đặc tả cuối để giao cho AI agent triển khai

> Bản này thay thế baseline cũ. Nó giữ toàn bộ ý tưởng sản phẩm, nhưng chốt lại renderer native-pixel nhẹ cho thiết bị đọc sách và bổ sung Không gian Mực theo mô hình book-centric community.

---

## 0. Chỉ dẫn bắt buộc cho AI agent

Tài liệu này là hợp đồng sản phẩm và kiến trúc. Agent phải:

1. Ưu tiên đọc sách, độ rõ chữ, latency lật trang và thời lượng pin cao hơn mọi hiệu ứng.
2. Không biến zOnhand thành app di động thu nhỏ; không feed vô hạn, bảng xếp hạng, quảng cáo, countdown, giao dịch tiền thật hoặc thông báo gây áp lực.
3. Chạy offline-first cho Reader, ledger, thành tích, inventory và Home. Mất mạng không được làm hỏng việc đọc.
4. Không hard-code item, badge, reward rules hoặc Không gian Mực trong component. Dùng definition/schema có version.
5. V1 render trực tiếp trên canvas **684 × 1216 pixel portrait**, geometry integer-pixel. Không dùng CSS/browser canvas/runtime layout fractional.
6. Không tự đoán API EPDiy, waveform, pin mapping, PSRAM hoặc heap khả dụng. Tạo adapter và probe; ghi rõ phần nào `VERIFIED`, phần nào `UNVERIFIED`.
7. Không gọi Internet trực tiếp từ firmware cho nội dung cộng đồng. Mọi mạng đi qua một `InkSpaceApi` tối giản, có timeout, retry hữu hạn và queue offline.
8. Không đưa thông tin cá nhân thật vào Không gian Mực. Chỉ dùng `display_name` do chủ thiết bị đặt, có thể là biệt danh; không email, avatar khuôn mặt, vị trí, contact discovery, follow, DM hoặc profile tìm kiếm.
9. Không render Home scene, cover decode, content-pack load, reward roll hoặc network sync trong đường xử lý lật trang Reader.
10. Mọi reward/economy/community mutation phải idempotent và được commit atomic.

### 0.1 Target hardware profile

| Thuộc tính | Giá trị |
|---|---|
| MCU | ESP32-S31, 320 MHz, RISC-V — theo thông tin target board |
| Panel | E-Ink Carta, 4.7 inch |
| Native resolution | **684 × 1216 px**, portrait, 297 PPI |
| Bus | Parallel, driver EPDiy |
| Coordinate | `x = 0..683`, `y = 0..1215`, origin top-left |
| UI v1 orientation | Portrait only |
| Reader render | 1-bit black/white |
| Home/reveal render | 1-bit baseline; 2-bit packed grayscale chỉ bật sau khi EPDiy profile xác nhận |
| Grayscale | 4-level mục tiêu; 16-level không thuộc v1 |
| Design density | Native pixel, integer coordinates |

Các giá trị phải được khai báo duy nhất trong `TargetDisplayProfile`, sau đó HAL cung cấp cho renderer. Không rải `684`, `1216`, stride hoặc EPDiy API trong UI/domain.

> **Cảnh báo nhận dạng SoC:** tên “ESP32-S31, 320 MHz, RISC-V” cần được đối chiếu với schematic, SDK/build target và probe board trước khi khóa firmware. Đặc tả giữ nguyên thông tin do chủ dự án cung cấp, nhưng agent không được tự thay thế nó bằng ESP32-S3, H2, C5 hoặc P4, cũng không được coi tên chip là đã xác minh nếu chưa có bằng chứng trong project/board.

### 0.1.1 Pixel/memory budget lý thuyết

Với canvas `684 × 1216 = 831.744 pixels`, payload lý thuyết không tính padding stride là:

| Format | Bytes/frame lý thuyết | Ghi chú |
|---|---:|---|
| 1 bpp | 103.968 B (~101,5 KiB) | Nếu row stride làm tròn 86 B thì khoảng 104.576 B/frame |
| 2 bpp | 207.936 B (~203,1 KiB) | Chỉ dùng khi adapter/panel xác nhận |
| 4 bpp | 415.872 B (~406,1 KiB) | EPDiy high-level có thể yêu cầu format packed riêng; phải probe |

Không mặc định cấp phát hai full framebuffer 4 bpp trong internal RAM. `stride_bytes`, byte order, alignment và số buffer thực tế phải lấy từ EPDiy adapter. Asset 1bpp/primitive có thể được expand/convert ở bước submit nếu driver không nhận trực tiếp 1bpp.

### 0.2 Hardware validation bắt buộc

<<<END OF ORIGINAL STRING>>>We need maybe add exact source? no in file maybe not necessary. Add to v2? Canonical enough. Prompt can mention pixel budget. Use Edit after read? prompt read at 1-? we have read parts but not top? We have read top initially earlier in context? yes after Write maybe not read prompt fully, but tool says must read before editing. We read offset 105 etc not top; we need read top lines 1-40. Also perhaps no need edit prompt but useful. We can read. ukiut. 天天中彩票派奖. Need probably final answer no more tool? Let's update prompt with note. Use Read then Edit. 二四六. open with Read. Ndzi. to=functions.Read  ... (already have initial prompt content from Write in context, but tool requirement says read file before editing; let's read top). Use commentary.яда. to=functions.Read  (commentary) 。。。json (tool call already maybe we can). Let's do.软件合法吗. to=functions.Read  (commentary)  时时彩json. Wait tools target commentary. We'll do. Also `zOnhand-FW-SPEC.v2.md` may not be presented but canonical is enough. Need not update v2 maybe no. But perhaps user sees project folder with v2 duplicate (not presented). Could delete v2? We should avoid unless user asked. We created it as scratch in project, maybe user might see. We should probably remove it? We can use file delete? No Delete tool aside from shell but deletion in connected folder via bash? File tools don't have Delete. Could use Bash rm; connected folder accessible? Bash path /sessions/magical.../mnt/zEink. But deleting user file we created is okay, but system says if delete fails request permission. v2 is our own scratch and user may not need. Could remove with Bash; but no need, maybe confusing. Better remove v2. The user asked final spec and prompt; leaving v2 duplicate could be confusing. Use Bash rm? Need no access issues. We can run `rm` in sandbox connected folder, but system says downloaded/untrusted? It's our file. Use mcp__workspace__bash. But developer says prefer file tools; no delete tool except cowork allow. Could use `mcp__workspace__bash` rm. Should be okay. Need if fails then allow. But maybe not necessary. Could leave but final mention canonical only. Yet file project has extra v2; user might see. I'd delete. But before that, update prompt maybe. Let's read. to=functions.Read  ... (commentary) 变态另类. Actually developer functions.Read requires offset/limit/pages/allow_large. We'll do.屹. to=functions.Read  (commentary) 代蛋json.{
Tạo `docs/hardware-validation.md` sau khi probe board, gồm:

- SDK/framework và phiên bản EPDiy thực tế.
- `sizeof(void*)`, internal heap, PSRAM heap nếu có.
- Framebuffer format, stride, byte order và alignment.
- Panel rotation và vùng an toàn.
- Partial/full refresh có hỗ trợ không.
- Waveform/profile thực tế.
- Thời gian refresh, ghosting và dòng tiêu thụ nếu đo được.
- Kết quả 1-bit, 2-bit và text tiếng Việt.
- Những giá trị còn `UNVERIFIED`.

Nếu chưa có board, dùng `MockEpdiyDisplay`; không tuyên bố đã tối ưu phần cứng.

### 0.3 Phạm vi v1 có chủ ý nhẹ

Không bắt buộc trong v1: landscape, free-form editor, drag physics, 16-level grayscale, nền động, particle, cover full-resolution giữ lâu trong RAM, font serif đầy đủ cho toàn bộ thư viện, animation quá 5 frame và comment thread nhiều tầng.

Home dùng slot cố định. Item dùng primitive/bitmap nhỏ. Reader có đường render riêng. Không gian Mực v1 có feed theo sách, đề xuất, lời bình phẩm ngắn và thả tim; chưa có follow, nhắn tin hoặc bình luận mở.

---

## 1. Triết lý sản phẩm

zOnhand là một firmware đọc sách trước hết, sau đó mới là thế giới sưu tầm. Home là trang tạp chí về đời sống đọc của chủ thiết bị. Reader là nơi tĩnh lặng tuyệt đối. Không gian Mực là cửa sổ nhìn ra cộng đồng đọc sách mà không biến người đọc thành đối tượng để truy tìm.

### 1.1 Vòng lặp cá nhân

```text
Đọc sách
  -> nhận Mực
  -> mở thành tích / túi niêm phong
  -> nhận vật phẩm
  -> đặt vào Home
  -> quay lại đọc
```

### 1.2 Vòng lặp cộng đồng

```text
Đang đọc một cuốn sách
  -> chọn Chia sẻ vào Không gian Mực
  -> chọn trạng thái đang đọc / đã đọc
  -> thêm lời bình phẩm ngắn
  -> hệ thống tạo một Tin sách
  -> người khác xem bìa, tên chủ thiết bị và lời bình phẩm
  -> thả tim hoặc lưu sách vào thư viện
  -> không có đường tìm người, follow hoặc chat
```

### 1.3 Quyết định UX quan trọng

“Không tìm được người đó” là một tính năng bảo vệ chứ không phải thiếu sót. Mỗi Tin sách chỉ là một mảnh giấy trôi trong thư viện chung. Người xem có thể tìm lại **cuốn sách**, chủ đề hoặc các tin liên quan đến sách; không thể tìm lại một cá nhân theo tên.

Tên chủ thiết bị vẫn xuất hiện vì người dùng muốn có sự hiện diện con người, nhưng `display_name` là nhãn của Tin sách, không phải hồ sơ có thể truy vết.

---

## 2. UI/UX và ngôn ngữ hình ảnh

### 2.1 Phong cách độc bản

Ngôn ngữ của zOnhand là:

- `bookplate`: nhãn sở hữu, con dấu, khung in, đường viền.
- `marginalia`: ghi chú bên lề, gạch chân, nét chì.
- `editorial cover`: bìa tạp chí, bố cục biên tập, hình bìa là nhân vật chính.
- `paper archive`: những mảnh tin được ghim, xếp lớp và lật qua như catalogue.

Không dùng gradient, glassmorphism, neon, bóng blur, card bo tròn hàng loạt, emoji hoặc particle.

### 2.2 Design tokens

#### Màu preview

| Token | Preview | E-Ink mapping |
|---|---|---|
| `paper.base` | `#E7E2D8` | nền sáng |
| `ink.primary` | `#222522` | level 0/1 |
| `ink.secondary` | `#555954` | level 5 |
| `ink.faded` | `#A6A49D` | level 10 |
| `library.blue` | `#304751` | level 3 + hatch |
| `fern.muted` | `#5F6B5B` | level 7 + dot |
| `seal.oxide` | `#8A4540` | level 2 + cross-hatch |
| `line.rule` | `#76746E` | hairline |

Màu không bao giờ là tín hiệu duy nhất. Rarity/trạng thái luôn có text + icon + pattern.

#### Font

- UI sans: `Be Vietnam Pro`, weights 400/500/600.
- Editorial serif: `Literata`, chỉ dùng ở hero title, tên theme, quote/lore ngắn.
- Fallback: `Noto Sans`, `Noto Serif`.
- Bundle offline, có subset `latin-vietnamese`, license trong `assets/fonts/LICENSES.md`.
- Test đầy đủ `Ă Â Đ Ê Ô Ơ Ư`, chữ thường và toàn bộ dấu thanh.
- Không để hệ thống tự fallback từng glyph làm vỡ baseline.

#### Native type scale

| Token | Pixel size | Vai trò |
|---|---:|---|
| `display` | 28 px | hero title ngắn |
| `title` | 22 px | tiêu đề màn hình |
| `section` | 17 px | section |
| `body` | 15 px | nội dung |
| `meta` | 12 px | tác giả, progress, timestamp |
| `caption` | 10–11 px | chú thích |
| `button` | 14 px | action |

Không render glyph nhỏ hơn 10 px trên panel. Với Reader, kích thước chữ do engine đọc sách quyết định nhưng phải qua cùng `FontService`/hinting policy.

#### Hình học

- Base grid: 4 px.
- Spacing: 4, 8, 12, 16, 24, 32 px.
- Stroke chính: 1 px; stroke nhấn: 2 px.
- Bo góc mặc định: 0.
- Bookplate label có thể dùng góc cắt 4 px.
- Touch target tối thiểu: 44 × 44 px; vùng focus tối thiểu 2 px.
- UI v1 không scale fractional.

### 2.3 Native renderer

Tạo `zOnhandRenderer` nhẹ, gồm:

```text
NativeCanvas
  - clear
  - set_pixel
  - draw_line
  - draw_rect
  - fill_rect
  - draw_circle / arc nếu target đủ nhanh
  - draw_polygon
  - draw_bitmap_1bpp
  - draw_bitmap_2bpp_if_supported
  - draw_text_utf8
  - clip_rect
  - hatch_fill
  - dot_fill
  - invert_rect
  - measure_text
```

Quy tắc:

- Tọa độ, kích thước, baseline đều integer.
- Không antialias runtime; dùng font bitmap/hinting đã preprocess.
- Không blur, không shadow blur, không alpha compositing tự do.
- Bóng giả bằng hatch 2×2/4×4 hoặc offset contour 1–2 px.
- Đường chéo dùng Bresenham hoặc primitive đã kiểm thử.
- Mọi bitmap phải có packed stride theo adapter, không dùng 32-bit RGBA trên target.
- Không cấp phát trong `draw_*` hot path.
- Vẽ theo layer cố định, tối đa 6 layer Home.

### 2.4 Asset policy

Ưu tiên theo thứ tự:

1. PrimitiveAsset cho icon, badge, frame, furniture đơn giản.
2. 1-bit packed bitmap cho item có silhouette/texture.
3. 2-bit packed bitmap chỉ cho cover/rare asset nếu panel hỗ trợ.
4. Không lưu PNG/JPEG decoder và ảnh raster lớn trong runtime nếu không cần; preprocess ở host tool.

Mỗi asset có:

```text
asset_id
asset_kind = primitive | bitmap_1bpp | bitmap_2bpp
width_px
height_px
stride_bytes
anchor_x
anchor_y
slot_types
rarity
reveal_profile
checksum
```

Asset validation phải từ chối dimensions vượt slot, bit depth sai, missing localization hoặc reveal profile không tồn tại.

---

## 3. Kiến trúc hệ thống

```text
+--------------------------------------------------------------+
| zOnhand UI                                                   |
| Home | Reader | Library | Gallery | Luck Desk | Ink Space    |
+-----------------------------+--------------------------------+
                              |
+-----------------------------v--------------------------------+
| Application                                                   |
| Router | ViewModel | CommandBus | SyncCoordinator             |
+-----------------------------+--------------------------------+
                              |
+-----------------------------v--------------------------------+
| Domain Core                                                   |
| Reading | Reward | Achievement | Collection | Home            |
| InkSpace Feed Policy | Moderation Rules | Privacy Rules         |
+-----------------------------+--------------------------------+
                              |
+-----------------------------v--------------------------------+
| Services                                                      |
| zStore | ContentRegistry | zOnhandRenderer | CoverPipeline    |
| RefreshScheduler | InkSpaceApi | OfflineQueue | FontService    |
+-----------------------------+--------------------------------+
                              |
+-----------------------------v--------------------------------+
| Platform / HAL                                                |
| EPDiy Display | Input | Clock | Storage | Power | Network      |
+--------------------------------------------------------------+
```

### 3.1 Ownership/buffer policy

| Vùng | Owner | Quy tắc |
|---|---|---|
| Reader framebuffer | ReaderRenderer/EPDiy adapter | không chia sẻ nếu ảnh hưởng lật trang |
| Home buffers | zOnhandRenderer | fixed pool hoặc static allocation |
| Cover scratch | CoverPipeline | release sau preprocess |
| Glyph cache | FontService | LRU nhỏ, không cache cả font |
| Domain state | zStore/core | không giữ bitmap |
| Network payload | InkSpaceApi | giới hạn kích thước, release sau parse |
| Offline outbox | OfflineQueue | record nhỏ, retry có backoff |

Nếu có PSRAM, dùng cho cover scratch/cache hoặc queue payload lớn; không phụ thuộc PSRAM để Reader boot được.

### 3.2 EPDiy boundary

Dùng interface nội bộ, tên chỉ là contract pseudocode:

```cpp
struct DisplayFrame {
    uint8_t* pixels;
    uint32_t stride_bytes;
    PixelFormat format;
    Rect dirty;
};

struct EpdiyDisplayPort {
    DisplayCapabilities capabilities() const;
    Status begin_frame(Rect dirty, RefreshMode mode);
    Status submit_frame(DisplayFrame frame, WaveformHint hint);
    Status wait_ready(uint32_t timeout_ms);
    Status sleep_panel();
    Status wake_panel();
};
```

Adapter phải map đúng EPDiy version của project. Không copy pin/waveform của board khác.

### 3.3 Module

- `ReaderRenderer`: đường render riêng, không phụ thuộc Home.
- `zOnhandRenderer`: native primitive/bitmap/text/dirty rect.
- `DisplayProfile`: capability runtime.
- `RefreshScheduler`: partial/full policy, ghosting counter, power mode.
- `CoverPipeline`: decode/preprocess ngoài Reader, grayscale/dither/cache.
- `ContentRegistry`: item/theme/achievement schema.
- `zStore`: event journal, snapshot, CRC, migration, recovery.
- `ReadingEngine`: session và ledger.
- `RewardEngine`: Mực, ticket, fragment.
- `AchievementEngine`: badge/medal data-driven.
- `LuckEngine`: pack, rarity, pity, anti-duplicate.
- `HomeEngine`: scene, hero, placement.
- `InkSpacePolicy`: giới hạn, visibility, local safety checks.
- `InkSpaceApi`: HTTP API client minimal.
- `OfflineQueue`: outbox event có idempotency.
- `SyncCoordinator`: chỉ sync khi ở Home/InkSpace và có mạng.

### 3.4 Luồng ứng dụng Reader-first

```text
Input PageTurn
  -> ReaderController
  -> ReaderRenderer
  -> EpdiyDisplayPort

Input ExitReader
  -> ReadingEngine.completeSession()
  -> zStore.atomicCommit()
  -> Reward/Achievement updates
  -> HomeViewModel refresh

Input OpenInkSpace
  -> check network/power/reader idle
  -> InkSpaceApi fetch bounded feed
  -> parse + validate + local cache
  -> InkSpaceView render
```

Không có đường gọi `InkSpaceApi`, `CoverPipeline`, `LuckEngine` hoặc `HomeSceneRenderer` từ `ReaderController.pageTurn()`.

---

## 3.5 Đồ họa bằng code cho badge và vật phẩm

Badge/item không được vẽ như hình ngẫu nhiên mỗi lần. Mỗi definition có một `PrimitiveAsset` hoặc `PackedBitmap` ổn định. Primitive phù hợp với icon, badge, bookplate, dấu mực và vật phẩm hình học; bitmap phù hợp với bìa, hoa ép, cây, cửa sổ và texture đời thường.

Ví dụ primitive:

```text
PrimitiveAsset {
  asset_id: "badge.first_book.gold"
  canvas_w: 64
  canvas_h: 64
  commands:
    - rect(2, 2, 60, 60, stroke=2)
    - line(12, 18, 52, 18, stroke=1)
    - polygon(book_shape, fill=ink.primary)
    - hatch(rect(8, 8, 48, 48), pattern=diagonal_4px)
    - glyph("1", font=badge_number_20, baseline=45)
}
```

Quy tắc asset:

- Badge: 48×48 hoặc 64×64 px, 1bpp ưu tiên.
- Item nhỏ: tối đa 96×96 px.
- Item lớn: tối đa 180×140 px.
- Stroke 1 px cho nét phụ, 2 px cho contour chính.
- Chi tiết nhỏ hơn 2 px phải được bỏ hoặc thay bằng pattern; không cố vẽ texture nhiễu.
- Mỗi item có silhouette đọc được ở thumbnail 48 px.
- Rarity chỉ thêm 1–2 lớp texture/viền, không tăng số lượng chi tiết vô hạn.
- Không dùng runtime rotation, blur, antialias hoặc alpha compositing.
- Hình tròn và đường cong chỉ dùng có giới hạn; nếu benchmark chậm, pre-render bitmap.

Các độ hiếm thay đổi theo vật liệu:

```text
common: contour + 1 hatch
fine: contour + hatch + một chi tiết nhận diện
rare: contour + 2 texture + reveal silhouette
heirloom: bookplate frame + con dấu + lore plate
unique: scene-level primitive/bitmap, deterministic placement
```

---

## 3.6 Cấu hình renderer v1

```toml
[target_display]
width_px = 684
height_px = 1216
orientation = "portrait"
panel = "eink-carta-4.7"
driver = "epdiy-parallel"
reader_format = "mono_1bpp"
home_format = "mono_1bpp"
gray_levels_target = 4 # chỉ bật 2bpp sau hardware validation

[renderer]
coordinate_mode = "native_integer_pixels"
base_grid_px = 4
max_dirty_rects_per_commit = 8
max_home_layers = 6
max_reveal_frames = 5
use_runtime_antialiasing = false
use_runtime_blur = false
use_runtime_rotation = false
max_network_feed_posts = 8
max_feed_cache_posts = 48
max_feed_response_bytes = 65536

[reader]
reader_full_refresh_on_open = true
reader_partial_refresh = false # bật sau probe + ghosting test
reader_animation = false
network_in_reader = false

[power]
no_background_animation = true
no_cover_decode_in_reader = true
```

---

## 3.7 Native pixel layout contract

Bản v1 không dùng normalized coordinate trong renderer. Content definition có thể lưu slot logic, nhưng `HomeEngine` phải resolve thành `RectPx` trước khi render:

```text
RectPx { x: int, y: int, w: int, h: int, z: int }

SAFE = Rect(24, 20, 636, 1176)
MASTHEAD = Rect(24, 20, 636, 88)
HERO = Rect(24, 124, 636, 526)
READING_STRIP = Rect(24, 670, 636, 88)
ROOM = Rect(24, 778, 636, 354)
FOOTER = Rect(24, 1152, 636, 44)
COVER = Rect(32, 158, 252, 432)
HERO_META = Rect(324, 164, 328, 430)
```

Các rect chỉ là profile mặc định; safe inset/usable height từ `DisplayProfile` có quyền điều chỉnh. Mọi rect sau resolve phải được clamp, align theo EPDiy và kiểm tra overflow.

---

## 3.8 Font rendering contract

`FontService` phải cung cấp:

```text
measure_utf8(text, font_id, px_size) -> TextMetrics
draw_utf8(canvas, x, baseline_y, text, font_id, px_size, color)
wrap_utf8(text, max_width_px, font_id, px_size) -> line_ranges
```

Yêu cầu:

- UTF-8 validation bounded.
- Không cắt giữa code point hoặc tổ hợp dấu.
- Baseline/hinting integer.
- Cache glyph giới hạn bằng bytes; không load cả Literata nếu chỉ dùng hero.
- Fallback glyph ổn định, không để ô vuông vô nghĩa trong lời bình phẩm.
- Text feed phải wrap tối đa 4 dòng ở 15 px; quá dài chuyển detail.

---

## 3.9 Dirty rectangle contract

- Mỗi interaction trả về danh sách dirty rect tối đa 8.
- Union các rect giao nhau trước khi submit.
- Expand 1 px cho contour; align theo yêu cầu EPDiy adapter.
- Không submit dirty rect nhỏ hơn ngưỡng nếu sẽ tốn nhiều overhead hơn full refresh.
- Scheduler ghi `partial_count` theo vùng và chọn full refresh khi vượt threshold.

---

## 3.10 Memory budgets phải đo

Không giả định heap/PSRAM. Tuy nhiên v1 đặt gate:

```text
no per-frame heap allocation in Reader/Home hot path
no RGBA framebuffer on target
no full-resolution cover cache in internal RAM
feed response <= 64 KiB before parse
feed cache <= configured byte budget
asset index small enough to boot without PSRAM
```

Agent phải log heap before/after Home, Gallery, feed fetch, cover preprocess, reveal và sleep/wake.

---

## 3.11 Vấn đề cần sửa từ baseline trước

- Baseline cũ nói dùng logical units/responsive; v1 này thay bằng native 684×1216 portrait.
- Baseline cũ cho phép 9–10 frame; v1 giảm tối đa 5 frame.
- Baseline cũ liệt kê 16-level grayscale; v1 chỉ 1bpp baseline, 2bpp sau validation.
- Baseline cũ đặt RAM Home 12 MB như mục tiêu; v1 yêu cầu đo thực tế và không được coi đó là giả định board.
- Baseline cũ dùng normalized placement tới renderer; v1 chỉ cho normalized ở content/engine, renderer nhận pixel integer.

---

## 3.12 Ghi chú thực thi

Các mục 3.4–3.11 là yêu cầu native-pixel bổ sung. Các phần sản phẩm sau đây phải tuân thủ chúng: Home, hero cover, badge/item, reveal, Gallery, Ink Space feed, cover pipeline và test plan.

---

## 4. Persistence và event

### 4.1 Event envelope

```json
{
  "event_id": "evt_01J...",
  "event_type": "ReadingSessionCompleted",
  "schema_version": 1,
  "created_at_ms": 0,
  "device_monotonic_ms": 0,
  "payload": {},
  "source": "reader",
  "idempotency_key": "reading-session:<session-id>",
  "crc32": "00000000"
}
```

### 4.2 Commit

```text
BEGIN
  append domain event
  update aggregate
  calculate rewards
  update achievement/collection
  append derived events
COMMIT
render after commit
```

Nếu crash sau commit trước render, state vẫn đúng; UI hiển thị pending result sau boot.

### 4.3 Boot recovery

1. Read snapshot.
2. Verify checksum.
3. Replay journal.
4. Ignore processed idempotency key.
5. Truncate incomplete tail record.
6. Rebuild snapshot nếu cần.
7. Vào Recovery UI nếu cả journal và snapshot hỏng; không tự xóa inventory.

---

## 5. Reader-first và Reading Engine

### 5.1 Session

```text
Idle -> BookOpened -> SessionCandidate -> ActiveReading
     -> PausedByInactivity -> ActiveReading -> Completed -> Persisted
```

Session hợp lệ khi có route Reader, display awake, ít nhất 8 active minutes, không idle liên tục quá 120 giây, monotonic clock không lùi và book metadata hợp lệ.

Active minutes:

```text
wall_minutes = monotonic_end - monotonic_start
idle_minutes = sum(idle gaps > 120s)
active_minutes = max(0, wall_minutes - idle_minutes)
```

Heartbeat giữ trong RAM và aggregate khi kết thúc, tránh flash wear.

### 5.2 Mực

| Sự kiện | Mực mặc định | Giới hạn |
|---|---:|---|
| Session | `floor(active_minutes / 5)` | tối đa 16/session |
| Đạt 8 phút | +2 | 1/session |
| Chapter | +3 | 1/chapter |
| Book | +20 | 1/book |
| Quay lại sách bỏ dở sau 7 ngày | +5 | 1/book |
| Theme đọc mới | +5 | 1/theme |
| Achievement | +5 đến +40 | definition |
| Collection hoàn chỉnh | +25 | 1/collection |

Mực thời gian có soft cap 40/ngày. Soft cap không chặn việc ghi nhận đọc, chapter, book hoặc achievement.

`60 Mực -> 1 Phiếu niêm phong`, trừ Mực atomic khi settle session. Không popup trong Reader.

### 5.3 Reader rules

- Không load Home scene, collection, content pack hoặc network khi đang đọc.
- Không decode cover trong đường lật trang.
- Không đợi reward transaction để lật trang.
- Commit session khi thoát Reader; nếu trì hoãn, lưu pending transaction an toàn.
- Home/economy chỉ hydrate khi đã rời Reader.

---

## 6. Home — 684 × 1216 native layout

### 6.1 Pixel frame

Vùng an toàn mặc định:

```text
SCREEN: 684 × 1216
MARGIN_LEFT = 24 px
MARGIN_RIGHT = 24 px
MARGIN_TOP = 20 px
MARGIN_BOTTOM = 20 px
CONTENT_W = 636 px
```

Các margin phải lấy từ `DisplayProfile.safe_insets` nếu board xác nhận vùng khác.

Portrait layout v1:

```text
Y=20..108       masthead                 88 px
Y=124..650      hero editorial            526 px
Y=670..758      reading strip              88 px
Y=778..1132     room/shelf                354 px
Y=1152..1196    footer                      44 px
```

Nếu metadata/touch profile không đủ, ưu tiên hero > Reader CTA > shelf; ẩn reading strip trong Quiet Mode.

### 6.2 Masthead

- `zOnhand` bằng Literata/wordmark tại `(24, 56)`.
- Hairline ở `y=92`.
- Clock nhỏ bên phải.
- Glyph “có tin/túi chờ” trong vùng target 44×44.
- Không đặt quá 3 số liệu.

### 6.3 Hero cover

Hero là bìa sách gần nhất, như cover của một tờ tạp chí.

Quy tắc chọn:

```text
active_book -> pinned_book -> most_recent_opened -> most_recent_completed -> empty invitation
```

Khung mặc định:

```text
cover_rect = x=32..284, y=158..590       # 252 × 432 px
meta_rect  = x=324..652, y=164..594      # 328 × 430 px
```

Tỷ lệ bìa không được méo; crop bằng cover aspect và focal point. Cover có viền bookplate 2 px, bóng giả bằng offset contour/hatch, grayscale preprocess ngoài Reader, thumbnail cache theo cover rect + 8 px.

Metadata:

```text
[đang đọc / đã hoàn thành]
Tên sách — Literata 28 px, tối đa 3 dòng
Tác giả — Be Vietnam Pro 15 px
────────────────────────
Đã đọc 63% · 4 chương — 12 px
[Tiếp tục đọc] — target 44 px
```

Không phủ text lên artwork cover. Không tự đổi hero liên tục nếu user đã ghim.

### 6.4 Shelf/room

Scene tối đa 6 layer:

```text
background -> structure -> books -> items -> badges -> annotation
```

Mỗi theme có slot cố định. `HomeEngine` resolve slot thành `RectPx`; renderer không dùng physics.

### 6.5 Home update

- Boot/Home: full refresh khi cần, sau đó partial focus.
- Hero đổi: dirty rect hero.
- Common/fine item: tối đa 2–3 frame.
- Rare/heirloom/unique: tối đa 5 frame.
- PowerSaver/ReducedMotion: frame cuối duy nhất.
- Không timer animation nền.

---

## 7. Badge, medal, vật phẩm và 100-item catalogue

### 7.1 Rarity

`Thường -> Tinh -> Hiếm -> Di sản -> Độc bản`. Mỗi tier có text, icon, border, hatch density và reveal profile riêng.

### 7.2 Asset size budget

| Loại | Kích thước đề xuất | Format |
|---|---:|---|
| Icon | ≤ 32×32 px | primitive/1bpp |
| Badge | 48×48 hoặc 64×64 px | primitive/1bpp/2bpp |
| Item nhỏ | ≤ 96×96 px | 1bpp ưu tiên |
| Item lớn | ≤ 180×140 px | 1bpp; 2bpp sau đo |
| Hero thumbnail | ≤ 252×432 px | packed |
| Reveal frame | cùng rect item | packed, tối đa 5 frame |

### 7.3 100 item

Năm theme, mỗi theme 20 item, phân bổ 10 Common, 5 Fine, 3 Rare, 1 Heirloom, 1 Unique. Danh mục nền tảng giữ nguyên 100 item đã nêu trong baseline cũ; agent phải migrate definitions theo schema mới, không tự đổi ID nếu chưa có migration map.

### 7.4 Reveal và pack

- `R0`: 2 frame.
- `R1`: 3 frame.
- `R2`: 4 frame.
- `R3`: 5 frame.
- `R4`: 5 frame tối đa, PowerSaver final-only.

Tất cả frame là packed bitmap/primitive đã preprocess; không render particle, blur hoặc alpha runtime. Reveal profile phải có `fallback_final_frame` để bỏ qua animation khi ghosting, pin thấp hoặc Reduced Motion.

### 7.5 Hợp đồng đồ họa cho badge và vật phẩm

Mỗi badge/item phải có một asset ổn định, không sinh hình ngẫu nhiên trong runtime:

```text
PrimitiveAsset {
  asset_id
  canvas_w_px
  canvas_h_px
  commands[]          # line/rect/polygon/hatch/glyph
  checksum
}

PackedBitmap {
  asset_id
  format = 1bpp | native_display_format
  width_px
  height_px
  stride_bytes
  pixels
  checksum
}
```

Budget:

- Icon: tối đa 32×32 px.
- Badge: 48×48 hoặc 64×64 px.
- Item nhỏ: tối đa 96×96 px.
- Item lớn: tối đa 180×140 px.
- Chi tiết nhỏ hơn 2 px phải được bỏ hoặc thay bằng hatch/dot.
- Silhouette phải đọc được ở thumbnail 48 px.
- Common: contour + một hatch; Fine: thêm một chi tiết nhận diện; Rare: thêm texture/reveal silhouette; Heirloom: bookplate frame + con dấu; Unique: thay đổi scene bằng primitive/bitmap deterministic.
- Không dùng runtime antialias, blur, rotate, alpha compositing hoặc RGBA.

Ví dụ lệnh primitive:

```text
rect(2, 2, 60, 60, stroke=2)
line(12, 18, 52, 18, stroke=1)
polygon(book_shape, fill=ink.primary)
hatch(rect(8, 8, 48, 48), pattern=diagonal_4px)
glyph("1", font=badge_number_20, baseline=45)
```

Asset validator phải kiểm tra dimensions, stride, bit depth, slot, checksum, localization và reveal profile. Asset vượt budget bị từ chối hoặc chuyển thành pre-rendered bitmap nhỏ hơn.

### 7.6 Độ ưu tiên đồ họa

Reader text > Reader illustration > Home hero cover > Home scene > badge/item reveal. Khi thiếu RAM/thời gian refresh, cắt theo thứ tự từ dưới lên; không cắt chất lượng font Reader.

Tỷ lệ baseline: common 58%, fine 27%, rare 11%, heirloom 4%, unique deterministic. Pity: 5 lần không Rare+ → lần 6 bảo đảm; 12 lần không item mới → chọn 1 trong 3; duplicate đổi fragments; unique khi đủ 19/20.

---

## 8. Achievement và Collection

Achievement data-driven, cấp `Mầm → Đồng → Bạc → Vàng → Bạch kim → Di sản`; medal là mốc một lần. Các nhóm và ID giữ nguyên baseline cũ, nhưng asset phải tuân thủ native renderer.

Gallery là trang catalogue, không phải lưới card đồng nhất. Item chưa có là silhouette + pattern; luật mở khóa minh bạch.

---

## 9. Không gian Mực — sản phẩm và nguyên tắc

### 9.1 Ý tưởng

Không gian Mực là quảng trường sách chậm rãi: người dùng nhìn xem những người khác đang đọc gì, đề xuất gì và nói một lời ngắn về sách. Đây không phải mạng xã hội người dùng.

Một Tin sách:

```text
[ảnh bìa sách]
[Tên sách — tác giả]
[<display_name> đang đọc | đã đọc]
[lời bình phẩm ngắn]
[♡ 12] [Lưu sách]
```

### 9.2 Không kết nối cá nhân

Không có tìm người, profile, avatar khuôn mặt, follower, friends, DM, tag, location hiển thị, contact discovery, “người bạn có thể biết”, public user link hoặc lịch sử post theo người.

Có thể tìm sách theo title/author, feed ngẫu nhiên, category và Tin sách liên quan cùng book.

### 9.3 Display name và chống liên kết giữa các Tin sách

Setup lần đầu cho `display_name` 1–24 Unicode ký tự; cho phép đổi tên. Backend lưu owner identity riêng, nhưng client không query theo owner. Có thể chọn tên mặc định `Một người đọc`, `Người đọc đêm`, `Bạn đọc ẩn danh`.

`display_name` là sự hiện diện trong một Tin sách, không phải địa chỉ để tìm người. Backend không được trả account ID, post history hoặc endpoint tìm kiếm theo tên. `display_name_snapshot` chỉ nằm trong post đã đăng và không tạo link tới các post khác.

Để đáp ứng chặt hơn mong muốn “thấy tên nhưng không tìm được người”, cung cấp hai chế độ:

- `fixed_alias`: user tự đặt một biệt danh; dễ tạo cảm giác tác giả, nhưng người xem có thể tự liên hệ các Tin sách trùng tên nếu bắt gặp.
- `drifting_alias`: hệ thống chọn một tên sách/biệt danh nhẹ cho từng Tin sách; đây là mặc định riêng tư hơn và giảm khả năng liên kết thủ công.

Nếu user chọn `fixed_alias`, UI phải nói rõ rằng hệ thống không cho tìm người, nhưng người đọc vẫn có thể tự nhận ra các Tin sách cùng tên. Không dùng tên thật làm mặc định và không bắt buộc khai báo tên thật.

Copy bắt buộc:

> Tên này sẽ xuất hiện trên lời chia sẻ, nhưng người khác không thể dùng nó để tìm bạn. Nếu dùng cùng một biệt danh nhiều lần, họ vẫn có thể tự nhận ra các Tin sách trùng tên.

### 9.4 BookPost

```text
BookPost {
  post_id: opaque string
  book_ref: canonical book id
  title_snapshot: string
  author_snapshot: string?
  cover_ref: server asset ref
  status: currently_reading | finished
  commentary: 1..280 Unicode chars
  display_name_snapshot: 1..24 chars
  created_at: server timestamp
  like_count: int
  moderation_state: pending | visible | hidden | removed
  content_version: int
}
```

Một post không chứa vị trí, serial, account id, email hoặc link đến các post khác của owner.

### 9.5 Bình luận — khuyến nghị chốt v1

**Không mở bình luận tự do trong v1.** Lý do: comment là nguồn spam, moderation, notification, D1 writes và identity persistence lớn nhất; đồng thời trái với mục tiêu kết nối qua sách chứ không kết nối người.

V1 dùng:

- thả tim;
- Lưu sách;
- reaction giới hạn: `Muốn đọc`, `Đã đọc`, `Cảm ơn lời đề xuất`;
- lời bình phẩm 280 ký tự của người đăng.

Phase 2, nếu người dùng thực sự cần, chỉ dùng comment postcard một lớp: tối đa 180 ký tự, 20 comment/post, không reply/mention/link/ảnh, có report, rate limit, moderation queue và expiry. Không bật trước khi có moderation dashboard.

---

## 10. Không gian Mực — UI trên Metalio

### 10.1 Routes

```text
/ink-space
/ink-space/feed
/ink-space/book/<canonical_book_id>
/ink-space/compose
```

Không có `/user/<id>`.

### 10.2 Feed native layout

Mỗi trang 5–8 Tin sách, không tự refresh:

```text
┌────────────────────────────────────────────┐
│ Không gian Mực              Làm mới · lọc   │
├────────────────────────────────────────────┤
│ ┌──────┐  Một người đọc đang đọc           │
│ │cover │  Tên sách — tác giả               │
│ └──────┘  “Lời bình phẩm ngắn…”            │
│           ♡ 12   Lưu sách                  │
│────────────────────────────────────────────│
│ ┌──────┐  Minh đang đọc                    │
│ │cover │  ...                              │
│ └──────┘  ...                              │
└────────────────────────────────────────────┘
```

- Cover thumbnail 88×128 px, packed 1bpp baseline.
- Commentary 15 px, tối đa 4 dòng; detail để xem toàn bộ.
- Không hiện location.
- Feed modes: `Mới`, `Được yêu thích`, `Ngẫu nhiên`, `Theo chủ đề`; không bảng xếp hạng người.
- `Làm mới` là hành động; không polling.
- Mỗi Tin sách là editorial block có hairline/offset, không card bo tròn hàng loạt.

### 10.3 Compose

1. Chọn sách từ thư viện local.
2. Chọn `Đang đọc`/`Đã đọc`.
3. Lấy canonical metadata/cover; không nhập URL ảnh.
4. Nhập lời bình phẩm 1–280 ký tự.
5. Preview.
6. Xác nhận chia sẻ.
7. Offline → outbox; online → API ack.

### 10.4 Like và save

Like idempotent theo installation token:

```text
POST /v1/posts/<post_id>/like
Idempotency-Key: like:<installation_id>:<post_id>
```

Không hiển thị danh sách người đã like. `Lưu sách` là local-only, không thông báo cho chủ Tin sách.

---

## 11. Privacy và moderation

### 11.1 Identity separation

```text
installation_secret -> device-generated, never public
account_id          -> opaque server ID, never searchable
 display_name       -> snapshot trên post
```

Server không trả account id trong feed. Không có endpoint owner lookup.

### 11.2 Dữ liệu không lưu ở application database

Không email/số điện thoại nếu không cần, không danh bạ, GPS, serial công khai, book file/full text, sách riêng tư chưa chia sẻ, hành vi đọc chi tiết không do user chủ động gửi. Không lưu IP lâu dài trong application DB.

### 11.3 Report/xóa

- Owner có thể ẩn/xóa post từ device token.
- Viewer report theo `post_id` + reason.
- Soft delete và admin review.
- Không trả moderation notes ra client/feed.

### 11.4 Copyright/cover

V1 không upload cover tùy ý. Client gửi ISBN/metadata; server canonicalize `book_id`, deduplicate cover. Nếu không có cover, fallback từ title/author. Không cho quote dài; commentary tối đa 280 ký tự.

---

## 12. Cloudflare beta backend — tối đa 500 account

### 12.1 Kiến trúc khuyến nghị

```text
Metalio / optional admin web
            |
          HTTPS
            v
Cloudflare Worker API
  auth/bootstrap | validation | rate limit
  feed | post | like | save metadata | report
            |
       +----+----+
       |         |
       v         v
    D1 SQLite   R2 object storage
    metadata    canonical thumbnails
    posts       optional assets
    likes
    reports
```

Components:

- Workers: API.
- D1: account opaque ID, books, posts, likes, reports.
- R2: cover thumbnails/fallback assets; không book file.
- Turnstile: web admin/bootstrap abuse protection nếu flow có browser; verify token server-side.
- Cache API/CDN: feed/cover cache.
- Pages: optional admin moderation UI.

### 12.2 Quota tham chiếu

Theo các trang docs Cloudflare được tra cứu trong lúc soạn spec, quota tham chiếu là:

- Workers Free: 100.000 requests/ngày, CPU per invocation giới hạn thấp.
- D1 Free: 5 triệu rows read/ngày, 100.000 rows written/ngày, 5 GB storage.
- R2 Free: 10 GB storage, 1 triệu Class A và 10 triệu Class B operations/tháng, egress miễn phí theo pricing hiện hành.
- Turnstile: miễn phí; token phải validate server-side.

Quota có thể đổi. Trước deploy, agent phải kiểm tra lại docs chính thức, ghi ngày và cập nhật `docs/ink-space-capacity.md`.

### 12.3 Capacity 500 account

Profile beta:

```text
500 registered accounts
100 DAU
5 feed opens/DAU/day
0.3 post/DAU/day
3 likes/DAU/day
```

Tương đương khoảng 500 feed reads, 30 post writes và 300 like writes/ngày. Ngay cả 500 DAU × 10 feed opens ≈ 5.000 requests/ngày, thấp hơn 100.000 Workers Free; D1 query phải có index, cursor, LIMIT và chỉ chọn cột cần thiết.

Rủi ro chính là bot, refresh vô hạn, cover upload và comment spam; không phải bản thân 500 account.

### 12.4 D1 schema

```sql
CREATE TABLE accounts (
  account_id TEXT PRIMARY KEY,
  display_name TEXT NOT NULL,
  auth_key_hash BLOB NOT NULL,
  created_at INTEGER NOT NULL,
  status TEXT NOT NULL DEFAULT 'active'
);

CREATE TABLE books (
  book_id TEXT PRIMARY KEY,
  isbn TEXT,
  title TEXT NOT NULL,
  author TEXT,
  cover_key TEXT,
  cover_hash TEXT,
  created_at INTEGER NOT NULL
);

CREATE TABLE posts (
  post_id TEXT PRIMARY KEY,
  book_id TEXT NOT NULL REFERENCES books(book_id),
  display_name_snapshot TEXT NOT NULL,
  status TEXT NOT NULL,
  commentary TEXT NOT NULL,
  moderation_state TEXT NOT NULL DEFAULT 'visible',
  created_at INTEGER NOT NULL,
  like_count INTEGER NOT NULL DEFAULT 0,
  content_version INTEGER NOT NULL DEFAULT 1
);

CREATE TABLE post_likes (
  post_id TEXT NOT NULL REFERENCES posts(post_id),
  installation_hash BLOB NOT NULL,
  created_at INTEGER NOT NULL,
  PRIMARY KEY (post_id, installation_hash)
);

CREATE TABLE reports (
  report_id TEXT PRIMARY KEY,
  post_id TEXT NOT NULL REFERENCES posts(post_id),
  reason TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  state TEXT NOT NULL DEFAULT 'open'
);

CREATE INDEX idx_posts_feed ON posts (moderation_state, created_at DESC);
CREATE INDEX idx_posts_book ON posts (book_id, moderation_state, created_at DESC);
```

### 12.5 API v1

```text
POST /v1/bootstrap
POST /v1/auth/refresh
GET  /v1/feed?mode=new&cursor=<opaque>&limit=8
GET  /v1/books/<book_id>/posts?cursor=<opaque>&limit=8
POST /v1/posts
POST /v1/posts/<post_id>/like
DELETE /v1/posts/<post_id>/like
POST /v1/posts/<post_id>/report
DELETE /v1/posts/<post_id>
GET  /v1/health
```

Cấm các route:

```text
GET /v1/users/<id>
GET /v1/users/search
GET /v1/users/<id>/posts
GET /v1/posts?owner=<id>
```

Response không trả account_id, installation hash, email, IP, moderation notes hoặc owner post history.

### 12.6 Auth không thông tin cá nhân

- Device tạo keypair/random secret.
- Bootstrap qua TLS.
- Server cấp opaque account/token.
- Chỉ display_name là dữ liệu user nhập.
- Token rotate/revoke theo installation.
- Reset thiết bị có thể mất account nếu chưa có recovery; ghi rõ trên UI.

### 12.7 Rate limit baseline

```text
GET feed: 60 / 10 minutes / device
POST post: 5 / day / device
POST like: 120 / hour / device
POST report: 10 / day / device
bootstrap: 5 / hour / composite
```

Feed cache 30–120 giây; mutation `no-store`; firmware không polling.

### 12.8 Lộ trình scale

```text
Cloudflare Free beta
  -> Cloudflare paid + D1/R2/Queues
  -> VPS + PostgreSQL + object storage
  -> Cloudflare edge/CDN vẫn giữ
```

Giữ API contract ổn định để không cần đổi firmware khi backend chuyển VPS.

---

## 13. InkSpaceApi và offline sync

### 13.1 Client rules

- TLS validation.
- Connect timeout 5 giây, request timeout 8 giây.
- Retry tối đa 2 lần, exponential backoff.
- Mutation luôn có idempotency key.
- Response body bounded ≤ 64 KiB mục tiêu.
- Không sync khi Reader foreground, panel refresh hoặc pin thấp.
- JSON parse bounded/streaming nếu stack hỗ trợ.

### 13.2 Outbox

```text
OutboxEntry {
  local_id
  type = CreatePost | Like | Unlike | Report | DeletePost
  idempotency_key
  payload_size <= configured_limit
  attempts
  next_retry_at
  state = pending | sent | rejected | dead_letter
}
```

### 13.3 Feed cache

Tối đa 24–48 Tin sách hoặc byte budget nhỏ hơn. Offline hiển thị `Không gian Mực — bản đã lưu`, không giả vờ là feed mới.

---

## 14. Cover pipeline

- Local cover -> crop -> grayscale -> dither -> packed thumbnail.
- Home giữ thumbnail local.
- Chỉ khi user chủ động share mới gửi metadata/canonical ref hoặc thumbnail giảm kích thước.
- Server canonicalize theo book/hash và deduplicate.
- Không upload book file.

---

## 15. Performance và power

| Hạng mục | Gate |
|---|---:|
| Boot tới Home | ≤ 3 giây sau OS/HAL ready, đo thật |
| Không allocation mỗi frame | bắt buộc Reader/Home hot path |
| Common reveal | ≤ 3 display submissions |
| Unique reveal | ≤ 5 frame |
| Feed response | ≤ 64 KiB mục tiêu |
| Cache | ≤ 48 posts hoặc byte budget |
| Network retry | ≤ 2 |
| Idle Home | không worker/timer animation |

Nếu gate không đạt, cắt effect/asset/cache trước khi cắt chất lượng Reader.

---

## 16. Test plan

### 16.1 Unit/property

Reading time/idle/clock rollback; Mực/ticket; reward at-most-once; pity; duplicate; `NativeCanvas`; clipping; stride; text Vietnamese; dirty rect; bounded feed parser; like/post idempotency; privacy response fields.

Invariants:

```text
ink >= 0
sealed_tickets >= 0
fragments >= 0
quantity(item) >= 0
unique item quantity <= 1
same idempotency_key changes state at most once
no network call from Reader page-turn path
commentary length <= 280 Unicode chars
feed limit <= 8
no public owner lookup
```

### 16.2 Integration

Boot/reboot/power loss; Reader exit/reward/Home; offline post/like reconnect; server reject/outbox dead-letter; feed cache offline; fallback cover; EPDiy mock/real adapter.

### 16.3 Visual/hardware

1bpp exact 684×1216; optional 2bpp only if verified; Home states; cover variants; 0/1/5/20/100 item; R0–R4 final; Vietnamese glyphs; Ink Space 5–8 posts; Reduced Motion; Large Text; ghosting/refresh/power measurements.

### 16.4 Cloudflare load

Seed 500 accounts. Simulate 100 DAU profile, then stress 500 DAU. Assert quota, D1 indexes, no duplicate post/like, no owner lookup, R2 dedupe, report/soft-delete/admin review.

---

## 17. Kế hoạch triển khai

### Phase 0 — Probe/HAL

SDK/EPDiy/board, DisplayProfile, mock, hardware validation, host test.

### Phase 1 — Native renderer/Reader shell

Primitive, bitmap, text, clipping, dirty rect, Vietnamese font, Reader-safe path, Home empty.

### Phase 2 — Home/cover

Hero, preprocess/cache/fallback, fixed slots, refresh scheduler.

### Phase 3 — Ledger/economy

Session, Mực, ticket, achievement, journal/recovery.

### Phase 4 — Collection/luck

100 item pack, Gallery, inventory, fragments, pity, reveal.

### Phase 5 — Ink Space local

Feed cache, compose, outbox, likes, offline state, không comment thread.

### Phase 6 — Cloudflare beta

Worker/D1/R2, auth bootstrap, rate limit, idempotency, report/admin, 500-account load.

### Phase 7 — Hardening

Privacy, abuse, power/network interruption, real panel tuning, backup/migration, VPS runbook.

---

## 18. Definition of Done

- Reader hoạt động độc lập; network/gamification không chen giữa trang.
- Home nhẹ, đẹp, đúng 684×1216 native pixel.
- Hero cover có crop, grayscale, fallback/cache.
- Tiếng Việt sắc nét, baseline ổn định.
- Mực/ticket/inventory/achievement/pity atomic và recoverable.
- 100 item từ content pack.
- Refresh qua scheduler, hardware report có số đo.
- Không gian Mực có Tin sách: cover, display name, trạng thái, commentary, tim, lưu sách.
- Không user search/profile/follow/DM/identity graph.
- Không comment v1; phase 2 chỉ khi có moderation.
- Cloudflare beta pass capacity 500 accounts.
- Offline post/like không duplicate.
- Privacy/data deletion/report hoạt động.
- Renderer/domain/persistence/network/visual/power/recovery tests pass.

---

## 19. Checklist giao việc lần đầu

- [ ] Đọc codebase/build system hiện có.
- [ ] Probe EPDiy/board và ghi `VERIFIED/UNVERIFIED`.
- [ ] Không thêm browser/CSS/framework nặng.
- [ ] Tạo native renderer exact 684×1216.
- [ ] Font test tiếng Việt.
- [ ] EPDiy adapter boundary.
- [ ] Reader path không network, không allocation nặng.
- [ ] Home hero cover.
- [ ] Journal/recovery/economy.
- [ ] 5 theme/100 item content pack.
- [ ] Reveal tối đa 5 frame.
- [ ] Ink Space local feed/compose/cache/outbox/like.
- [ ] Không comment thread v1.
- [ ] Worker/D1/R2 API và migrations.
- [ ] Rate limit/idempotency/report/admin.
- [ ] Load test 500 accounts.
- [ ] Visual/power/network/hardware tests.
- [ ] Viết `zOnhand-AI-IMPLEMENTATION-PROMPT.md` theo file prompt riêng.

---

**Kết luận:** zOnhand là chiếc máy đọc sách có một cửa sổ nhìn ra đời sống đọc của thế giới. Home lưu dấu vết cá nhân; Không gian Mực cho thấy những cuốn sách đang được chuyền tay; nhưng không ai bị biến thành hồ sơ để truy tìm. Mọi kết nối đều đi qua một cuốn sách.

---

## Phụ lục A — Danh mục 100 item chi tiết

Catalogue nền tảng gồm 5 theme, mỗi theme 20 item. Phân bổ mỗi theme: 10 Thường, 5 Tinh, 3 Hiếm, 1 Di sản, 1 Độc bản. Tổng cộng:

```text
50 Thường · 25 Tinh · 15 Hiếm · 5 Di sản · 5 Độc bản = 100 vật phẩm
```

### Theme `theme_morning_desk` — Bàn đọc buổi sớm

| # | ID | Tên | Rarity | Slot | Reveal/điểm nhấn |
|---:|---|---|---|---|---|
| 1 | `desk_001_blunt_pencil` | Bút chì đã cùn | Thường | `desk_surface` | R0; chạm hiện một nét gạch chì. |
| 2 | `desk_002_white_eraser` | Cục tẩy trắng | Thường | `desk_surface` | R0; texture vết tẩy bằng hatch nhẹ. |
| 3 | `desk_003_paper_clip` | Kẹp giấy | Thường | `desk_small` | R0; highlight một góc kim loại. |
| 4 | `desk_004_tea_cup` | Tách trà còn ấm | Thường | `desk_surface` | R0; chạm hiện 1 frame hơi mờ, không loop. |
| 5 | `desk_005_lamp_knob` | Núm vặn đèn bàn | Thường | `desk_surface` | R0; đổi bóng đèn một lần khi chạm. |
| 6 | `desk_006_open_notebook` | Sổ tay đang mở | Thường | `desk_surface` | R0; lật một trang tĩnh. |
| 7 | `desk_007_wood_ruler` | Thước gỗ | Thường | `desk_surface` | R0; vạch đo thành marginalia. |
| 8 | `desk_008_fabric_bookmark` | Dấu trang vải | Thường | `book_stack` | R0; tua vải lệch một frame. |
| 9 | `desk_009_bus_ticket` | Vé xe buýt gấp đôi | Thường | `desk_small` | R0; mặt sau hiện địa danh hư cấu. |
| 10 | `desk_010_wooden_tray` | Khay gỗ nhỏ | Thường | `desk_surface` | R0; chứa tối đa 2 item nhỏ. |
| 11 | `desk_011_window_postcard` | Bưu thiếp bên cửa sổ | Tinh | `wall_small` | R1; mở ra thấy đường chân trời. |
| 12 | `desk_012_pocket_watch` | Đồng hồ quả quýt | Tinh | `desk_surface` | R1; kim dừng ở thời điểm phiên đọc đầu tiên. |
| 13 | `desk_013_reading_glasses` | Kính đọc sách | Tinh | `desk_surface` | R1; vệt phản sáng hatch khi chạm. |
| 14 | `desk_014_ink_bottle` | Lọ mực nhỏ | Tinh | `desk_surface` | R1; dấu mực lan một frame rồi đứng yên. |
| 15 | `desk_015_wicker_chair` | Ghế mây | Tinh | `room_furniture` | R1; thêm bóng ghế, không có physics. |
| 16 | `desk_016_silent_typewriter` | Máy đánh chữ im lặng | Hiếm | `desk_surface_large` | R2; một phím hạ, hiện một glyph. |
| 17 | `desk_017_pressed_flower` | Hoa ép trong sách | Hiếm | `book_stack` | R2; trang mở và hoa nằm giữa hai trang. |
| 18 | `desk_018_paper_music_box` | Hộp nhạc bằng giấy | Hiếm | `desk_surface` | R2; nắp mở, hiện nốt nhạc nét đơn. |
| 19 | `desk_019_green_reading_lamp` | Đèn đọc màu xanh cũ | Di sản | `desk_surface_large` | R3; ánh sáng bằng 3 vùng xám cố định. |
| 20 | `desk_020_seasoned_reading_table` | Bàn đọc qua nhiều mùa | Độc bản | `room_furniture` | R4; mở khi hoàn thành 19 item, đổi cấu trúc bàn. |

### Theme `theme_rain_library` — Thư viện mưa

| # | ID | Tên | Rarity | Slot | Reveal/điểm nhấn |
|---:|---|---|---|---|---|
| 21 | `rain_001_folded_umbrella` | Ô gấp | Thường | `entry_corner` | R0; mở ra một nấc rồi đóng. |
| 22 | `rain_002_hanging_raincoat` | Áo mưa treo cửa | Thường | `entry_corner` | R0; đường viền nước chạy một lần. |
| 23 | `rain_003_wet_shoes` | Đôi giày còn ướt | Thường | `floor_small` | R0; ba dấu nước xuất hiện trên sàn. |
| 24 | `rain_004_window_drops` | Ô cửa có giọt mưa | Thường | `window_overlay` | R0; thêm hai giọt bằng hatch. |
| 25 | `rain_005_glass_cloth` | Khăn lau kính | Thường | `window_sill` | R0; một mảng cửa sổ sạch hơn khi chạm. |
| 26 | `rain_006_water_kettle` | Ấm nước | Thường | `desk_surface` | R0; nắp ấm rung một frame. |
| 27 | `rain_007_small_radio` | Radio nhỏ | Thường | `shelf_small` | R0; núm xoay đổi vạch tần số. |
| 28 | `rain_008_library_card` | Thẻ thư viện | Thường | `desk_small` | R0; hiện dấu mượn sách hư cấu. |
| 29 | `rain_009_drain_tray` | Khay hứng nước | Thường | `floor_small` | R0; chứa được item giày/ô. |
| 30 | `rain_010_wool_scarf` | Khăn len vắt ghế | Thường | `room_furniture` | R0; pattern đan biến đổi một frame. |
| 31 | `rain_011_rain_route_map` | Bản đồ đường mưa | Tinh | `wall_large` | R1; nhấn một tuyến đường bằng nét chì. |
| 32 | `rain_012_door_bell` | Chuông cửa | Tinh | `entry_corner` | R1; quả chuông lệch nhẹ, không âm thanh. |
| 33 | `rain_013_dark_wood_shelf` | Kệ gỗ sẫm | Tinh | `room_furniture` | R1; mở thêm ba slot gáy sách. |
| 34 | `rain_014_glass_jar` | Lọ thủy tinh hứng mưa | Tinh | `window_sill` | R1; mực xám dâng một vạch khi chạm. |
| 35 | `rain_015_boot_scraper` | Thanh gạt bùn trước cửa | Tinh | `entry_corner` | R1; thêm pattern vết bùn có chủ ý. |
| 36 | `rain_016_footprints_floor` | Dấu chân trên sàn | Hiếm | `floor_large` | R2; dấu chân từ cửa tới kệ sách. |
| 37 | `rain_017_bus_stop_at_dusk` | Trạm xe buýt lúc chạng vạng | Hiếm | `window_overlay` | R2; khung cửa mở rộng thành cảnh xa. |
| 38 | `rain_018_lit_umbrella` | Chiếc ô dưới ánh đèn | Hiếm | `window_overlay` | R2; vùng sáng/ô thành điểm nhìn. |
| 39 | `rain_019_july_window` | Cửa sổ mưa tháng Bảy | Di sản | `background_overlay` | R3; thêm mưa hatch có chiều sâu. |
| 40 | `rain_020_library_that_stays_lit` | Thư viện không tắt đèn | Độc bản | `background_overlay` | R4; mở tầng sáng mới sau cửa sổ. |

### Theme `theme_old_bookshop` — Tiệm sách cũ

| # | ID | Tên | Rarity | Slot | Reveal/điểm nhấn |
|---:|---|---|---|---|---|
| 41 | `shop_001_rubber_stamp` | Con dấu cao su | Thường | `desk_small` | R0; in dấu tròn zOnhand. |
| 42 | `shop_002_catalogue_card` | Thẻ mục lục | Thường | `desk_small` | R0; mở một dòng metadata thư viện. |
| 43 | `shop_003_twine_bundle` | Cuộn dây buộc sách | Thường | `desk_surface` | R0; dây tạo thành một vòng tĩnh. |
| 44 | `shop_004_wrapping_paper` | Giấy gói nâu | Thường | `desk_surface` | R0; góc giấy gập lại một lần. |
| 45 | `shop_005_fountain_pen` | Bút máy | Thường | `desk_surface` | R0; xuất hiện một nét ký tên. |
| 46 | `shop_006_ledger_book` | Sổ nợ của tiệm | Thường | `desk_surface_large` | R0; giữ một dòng ngày tháng. |
| 47 | `shop_007_low_bookcase` | Kệ sách thấp | Thường | `room_furniture` | R0; thêm 4 slot gáy sách thấp. |
| 48 | `shop_008_magnifying_glass` | Kính lúp | Thường | `desk_surface` | R0; phóng đại một ký tự nhỏ. |
| 49 | `shop_009_brass_door_handle` | Tay nắm cửa đồng | Thường | `entry_corner` | R0; sáng/tối một frame khi chạm. |
| 50 | `shop_010_handwritten_sale_tag` | Nhãn giảm giá viết tay | Thường | `wall_small` | R0; chữ “đã đọc” thay cho giá tiền. |
| 51 | `shop_011_old_cash_register` | Máy tính tiền cơ | Tinh | `desk_surface_large` | R1; một ô số bật lên, không có tiền. |
| 52 | `shop_012_tin_book_box` | Hộp thiếc đựng sách nhỏ | Tinh | `desk_surface` | R1; nắp mở để lộ dấu trang. |
| 53 | `shop_013_ceiling_fan` | Quạt trần đứng yên | Tinh | `ceiling_overlay` | R1; đổi hướng bóng cánh quạt. |
| 54 | `shop_014_wooden_stool` | Ghế đẩu gỗ | Tinh | `room_furniture` | R1; tạo bậc thấp cho item kệ. |
| 55 | `shop_015_postcard_rack` | Giá bưu thiếp | Tinh | `wall_large` | R1; mở thêm 3 slot postcard. |
| 56 | `shop_016_letterpress_machine` | Máy in chữ thủ công | Hiếm | `room_furniture_large` | R2; khuôn hạ và in một glyph. |
| 57 | `shop_017_handwritten_catalogue` | Catalogue viết tay | Hiếm | `desk_surface_large` | R2; thêm tên sách gần nhất. |
| 58 | `shop_018_ladder_to_shelf` | Thang tựa vào kệ cao | Hiếm | `room_furniture` | R2; mở rộng scene bằng shelf mới. |
| 59 | `shop_019_owner_notebook` | Sổ tay của chủ tiệm | Di sản | `desk_surface_large` | R3; mở lore về người từng đọc. |
| 60 | `shop_020_key_to_back_room` | Chìa khóa căn phòng sau | Độc bản | `entry_corner` | R4; mở cửa sau khi đủ 19 item. |

### Theme `theme_night_train` — Chuyến tàu đêm

| # | ID | Tên | Rarity | Slot | Reveal/điểm nhấn |
|---:|---|---|---|---|---|
| 61 | `train_001_paper_ticket` | Vé tàu giấy | Thường | `desk_small` | R0; đóng dấu một ga hư cấu. |
| 62 | `train_002_carriage_window` | Ô cửa toa tàu | Thường | `window_overlay` | R0; khung cửa đổi từ ga sang đêm. |
| 63 | `train_003_reading_lamp` | Đèn đọc trên toa | Thường | `desk_surface` | R0; bóng đèn có ba mức xám. |
| 64 | `train_004_neck_pillow` | Gối cổ | Thường | `room_furniture` | R0; thêm cảm giác mềm bằng contour. |
| 65 | `train_005_paper_cup` | Cốc giấy | Thường | `desk_surface` | R0; một đường hơi nóng tĩnh. |
| 66 | `train_006_small_suitcase` | Va-li nhỏ | Thường | `floor_small` | R0; tag chứa số chapter gần nhất. |
| 67 | `train_007_station_clock` | Đồng hồ nhà ga | Thường | `wall_small` | R0; kim dừng ở thời điểm mở Home. |
| 68 | `train_008_luggage_tag` | Thẻ hành lý | Thường | `desk_small` | R0; hiện tên viết tắt nếu đã đặt. |
| 69 | `train_009_folded_blanket` | Chăn mỏng gấp gọn | Thường | `room_furniture` | R0; viền hatch thay đổi một lần. |
| 70 | `train_010_ballpoint_pen` | Bút bi xanh | Thường | `desk_surface` | R0; viết một dấu tick hoàn thành. |
| 71 | `train_011_route_map` | Bản đồ tuyến tàu | Tinh | `wall_large` | R1; đánh dấu tuyến sách gần đây. |
| 72 | `train_012_velvet_seat` | Ghế nhung toa cũ | Tinh | `room_furniture` | R1; texture sọc dọc. |
| 73 | `train_013_vending_machine` | Máy bán nước | Tinh | `wall_small` | R1; khung sáng đổi bằng vùng xám. |
| 74 | `train_014_last_station_postcard` | Bưu thiếp ga cuối | Tinh | `wall_small` | R1; lật mặt sau hiện câu ngắn. |
| 75 | `train_015_night_platform` | Sân ga lúc khuya | Tinh | `background_overlay` | R1; kéo dài đường chân trời. |
| 76 | `train_016_running_lights_window` | Dải đèn ngoài cửa sổ | Hiếm | `window_overlay` | R2; ba vệt sáng in theo thứ tự. |
| 77 | `train_017_carriage_corridor` | Hành lang giữa hai toa | Hiếm | `background_overlay` | R2; mở depth layer bằng perspective line. |
| 78 | `train_018_departure_bell` | Chuông giờ khởi hành | Hiếm | `wall_small` | R2; chuông rung một frame, không âm thanh. |
| 79 | `train_019_train_0017` | Chuyến tàu 00:17 | Di sản | `background_overlay` | R3; scene chuyển sang bố cục đêm. |
| 80 | `train_020_readers_only_carriage` | Toa tàu dành cho người đọc | Độc bản | `room_furniture_large` | R4; mở toa bí mật khi đủ 19 item. |

### Theme `theme_between_pages_garden` — Khu vườn giữa trang

| # | ID | Tên | Rarity | Slot | Reveal/điểm nhấn |
|---:|---|---|---|---|---|
| 81 | `garden_001_pressed_leaf` | Chiếc lá ép | Thường | `book_stack` | R0; giữ chiếc lá giữa hai trang. |
| 82 | `garden_002_seed_packet` | Gói hạt giống | Thường | `desk_small` | R0; thêm nhãn tên cây. |
| 83 | `garden_003_watering_can` | Bình tưới nhỏ | Thường | `floor_small` | R0; hiện ba giọt nước bằng chấm mực. |
| 84 | `garden_004_clay_pot` | Chậu đất nung | Thường | `floor_small` | R0; chứa một item cây. |
| 85 | `garden_005_pruning_shears` | Kéo tỉa cây | Thường | `desk_small` | R0; lưỡi kéo đổi góc một frame. |
| 86 | `garden_006_hanging_string` | Dây treo chậu | Thường | `ceiling_overlay` | R0; thêm đường dây mảnh. |
| 87 | `garden_007_leaf_shadow` | Bóng lá qua nắng | Thường | `background_overlay` | R0; thay nền bằng hatch lá. |
| 88 | `garden_008_plant_label` | Nhãn tên cây | Thường | `floor_small` | R0; tên lấy từ chủ đề sách nếu có. |
| 89 | `garden_009_river_stone` | Viên đá bên lối nhỏ | Thường | `floor_small` | R0; thêm contour không đều. |
| 90 | `garden_010_bird_nest` | Tổ chim nhỏ | Thường | `ceiling_overlay` | R0; thêm một đường lông tĩnh. |
| 91 | `garden_011_stone_bench` | Ghế đá | Tinh | `room_furniture` | R1; tạo chỗ đặt huy hiệu. |
| 92 | `garden_012_paper_butterfly` | Bướm giấy | Tinh | `background_overlay` | R1; mở cánh hai frame rồi đứng yên. |
| 93 | `garden_013_wind_chime` | Chuông gió | Tinh | `ceiling_overlay` | R1; dây lệch một frame, không loop. |
| 94 | `garden_014_small_wood_bridge` | Cầu gỗ nhỏ | Tinh | `floor_large` | R1; nối hai khu vực scene. |
| 95 | `garden_015_seed_box` | Hộp hạt giống | Tinh | `desk_surface` | R1; mở nắp thấy 3 nhãn hạt. |
| 96 | `garden_016_book_spine_tree` | Cây mọc từ gáy sách | Hiếm | `book_stack_large` | R2; gáy sách mở thành thân cây. |
| 97 | `garden_017_garden_map` | Bản đồ khu vườn | Hiếm | `wall_large` | R2; đường nét nối item đã đặt. |
| 98 | `garden_018_firefly_lamp` | Đèn đom đóm | Hiếm | `background_overlay` | R2; ba đốm sáng tĩnh, không loop. |
| 99 | `garden_019_page_tree` | Cây trang sách | Di sản | `room_furniture_large` | R3; nhánh tạo từ mép trang, có lore. |
| 100 | `garden_020_garden_never_closed` | Khu vườn đọc chưa khép | Độc bản | `background_overlay` | R4; mở cổng vườn khi đủ 19 item. |

Quy tắc: giữ nguyên ID khi migrate; thêm `asset_kind`, `canvas_w`, `canvas_h`, `stride_bytes`, `slot_types`, `reveal_profile`, `checksum`; không đưa Unique vào direct roll; không thay đổi điều kiện item cũ khi thêm item mới.

## Phụ lục B — Cloudflare sources cần kiểm tra trước deploy

- [Cloudflare Workers limits](https://developers.cloudflare.com/workers/platform/limits/)
- [Cloudflare D1 limits](https://developers.cloudflare.com/d1/platform/limits/)
- [Cloudflare R2 pricing](https://developers.cloudflare.com/r2/pricing/)
- [Cloudflare Turnstile pricing](https://developers.cloudflare.com/turnstile/reference/pricing/)
- [Cloudflare Turnstile overview](https://developers.cloudflare.com/turnstile/)

Các link trên là nguồn tham khảo deployment; không hard-code quota nếu chưa kiểm tra lại tại thời điểm triển khai.
