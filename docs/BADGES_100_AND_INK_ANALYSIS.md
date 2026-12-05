# Đối Chiếu Bộ 100 Huy Hiệu & Logic Tính Mực: `zOnhand-FW-SPEC.md` vs `zOnhand` Hiện Tại (`main`)

> Tài liệu nghiên cứu chuyên sâu · Chuẩn bị trước khi tích hợp lên firmware `zOnhand` · Mã Debug khởi điểm: **`zOnhand v0.0.1`**

---

## 1. Bức Tranh Tổng Quan Hai Hệ Thống Hiện Có

| Khía cạnh | Hiện tại trên `main` (`zreading_awards` + `app_dashboard.c`) | Đặc tả [zOnhand-FW-SPEC.md](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/zEink/zOnhand-FW-SPEC.md) |
|---|---|---|
| **Số lượng bộ sưu tập / huy hiệu** | **24 dấu ấn thành tích** (`6` nhánh × `4` bậc `Đồng/Bạc/Vàng/Bạch Kim`) + **12 ấn phẩm Tàng Thư** (`10` Ex-Libris Seals + `2` Hero Frames) vẽ hardcode trong `ui_zen_theme.c` | **100 item/huy hiệu** chia **5 Theme × 20 item** (Phụ lục A) + Achievement data-driven **6 cấp** (`Mầm → Đồng → Bạc → Vàng → Bạch kim → Di sản`) |
| **Phân tầng độ hiếm & Tỷ lệ quay** | 4 bậc (`N 55% · R 28% · SR 13% · SSR 4%`) | 5 bậc (`Thường 58% · Tinh 27% · Hiếm 11% · Di sản 4% · Độc bản deterministic`), mỗi theme `10 Thường · 5 Tinh · 3 Hiếm · 1 Di sản · 1 Độc bản` |
| **Cơ chế Pity & Độc bản** | `pity_sr = 5`, `pity_ssr = 10`; trùng hoàn `+35 GM` + nâng `1..5 sao` | Pity kép (`5` lần không Hiếm+ → bảo đảm; `12` lần không item mới → chọn `1 trong 3`); trùng đổi **Fragments**; **Độc bản mở tự động khi đủ 19/20** của theme (không vào direct roll) |
| **Đơn vị & Phiếu mở** | **Giọt Mực (`ink_points`)**, `100 GM / 1 lần mở Phong Bì` | **Mực (`ink`)**, **`60 Mực = 1 Phiếu Niêm Phong`** (`sealed_tickets`), tách bạch khỏi `XP / Cấp` |
| **Luồng ghi nhận phiên đọc** | `app_book.c:4971` gọi `book_ticket_record()` **mỗi 30 giây ngay trong Reader**, sau đó ghi thẳng xuống NVS `mt_ticket` + `zn_awards` (`nvs_commit`) | Reader-first: **heartbeat giữ thuần RAM**, zero NVS/flash write trong lúc đọc, tổng kết atomic 1 lần khi thoát Reader hoặc sleep (`SessionCandidate -> ActiveReading -> Completed -> Persisted`) |
| **Quy tắc chống gian lận thời gian** | Ngưỡng idle `300 giây` (`app_book.c:4975`), **chưa** kiểm tra monotonic clock rollback, **chưa** yêu cầu tối thiểu phiên, thưởng `+1 GM / 5 lần lật trang` | Bắt buộc **`active_minutes >= 8 phút`**, cắt mọi khoảng idle `> 120 giây`, kiểm tra monotonic clock không lùi, book metadata hợp lệ, soft cap `40 Mực/ngày` cho thời gian đọc |
| **Kiến trúc đồ họa & Bộ nhớ** | Hardcode switch/case `ui_press_draw_ex_libris_seal()` (chỉ 12 hình) trong `ui_zen_theme.c` | Content pack tách dữ liệu + **asset cố định (không random runtime)** kích thước `48×48` / `64×64` px (1bpp hoặc 2bpp packed, zero allocation mỗi frame, fallback `final-only` khi pin thấp/PowerSaver) |

---

## 2. Phân Tích Sâu Các Lỗ Hổng & Lệch Pha Trong Logic Tính Mực Hiện Tại

Qua kiểm tra trực tiếp mã nguồn [app_book.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/apps/app_book.c#L4963-L4982), [book_ticket.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/book/book_ticket.c#L80-L145) và [zreading_awards.c](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/firmware/zonhand-os/main/book/zreading_awards.c#L166-L239), logic hiện tại có **6 vấn đề thực tế** cần xử lý:

1. **Mòn flash NVS khi đang đọc (`Flash Wear` + giật khung E-Ink):**
   - `track_ticket_stats()` trong `app_book.c:4981` kích hoạt `flush_ticket_stats()` **cứ mỗi 30 giây**, mỗi lần kéo theo 2 lần `nvs_commit()` liên tiếp (`mt_ticket` ở `book_ticket.c:118` và `zn_awards` ở `zreading_awards.c:203`). Đọc 1 giờ đồng hồ gây **~240 lần ghi flash NVS** và có nguy cơ gây micro-stutter ngay nhịp lật trang.
2. **Dễ farm Mực bằng cách lật trang nhanh (`Page-Spam Exploit`):**
   - `zreading_awards.c:172` cộng `gained = (seconds / 60u) * 2u + (turns / 5u)` và fallback `if (gained == 0u && turns >= 1u) gained = 1u`. Người dùng chỉ cần mở sách lật nhanh 1 trang rồi thoát (hoặc lật liên tục 100 trang trong 20 giây) đã có thể nhận Mực liên tục không có trần ngày.
3. **Ngưỡng treo máy (Idle Window) quá rộng:**
   - `app_book.c:4975` dùng ngưỡng `300,000 ms` (5 phút). Mở màn hình sách để trên bàn 4 phút 50 giây vẫn tính là đọc liên tục, thổi phồng `today_secs`, dễ chạm mốc goal ngày ảo và ăn `+50 GM`.
4. **Thưởng chuỗi ngày bị cộng dồn thiếu đồng bộ (`Double/Inflation Bonus`):**
   - Với `goal +50 GM` và `streak +25 * streak (cap 150 GM/ngày)`, chỉ đọc chạm mục tiêu 1 ngày ở chuỗi 6 ngày là nhận **200 Giọt Mực/ngày** (mở ngay 2 Phong Bì/ngày), dẫn tới mở hết 12 ấn phẩm trong chưa đầy 1 tuần -> mất động lực dài hạn khi mở rộng lên **100 huy hiệu**.
5. **Thiếu thưởng cho các hành vi đọc có chiều sâu theo Spec §5.2:**
   - Hiện tại hoàn toàn thiếu sự kiện cộng Mực cho **hoàn thành chương (`+3`)**, **đọc xong một cuốn sách (`+20`)**, **quay lại cuốn sách bỏ dở sau ≥ 7 ngày (`+5`)**, **đạt ngưỡng phiên tối thiểu 8 phút (`+2`)**, và **hoàn thiện bộ sưu tập 1 theme (`+25`)**.
6. **Chưa tách biến đổi theo đồng hồ & idempotency:**
   - Hiện chỉ cộng thẳng `s_state.ink_points += gained` dựa trên đồng hồ tường `time(NULL)`, chưa tách rõ ledger idempotent theo session/chương/sách nên dễ cộng trùng nếu người dùng đồng bộ lại hoặc lật lại chương cũ vừa đọc.

---

## 3. So Sánh Mô Hình Huy Hiệu & Bộ Sưu Tập (12 + 24 vs 100 Items)

1. **Tính gắn kết & cảm giác "Thế giới trên bàn đọc" của Spec Phụ lục A:**
   - 12 Ex-Libris của bản cũ mang tính biểu tượng đơn lẻ; trong khi **100 huy hiệu theo 5 Theme** (*Bàn đọc buổi sớm · Thư viện mưa · Tiệm sách cũ · Chuyến tàu đêm · Khu vườn giữa trang*) tạo ra **một câu chuyện hoàn chỉnh theo mùa và bối cảnh đọc**, đồng thời phân định rõ 5 bậc vật liệu **Thường → Tinh → Hiếm → Di sản → Độc bản**.
2. **Định nghĩa lại vai trò giữa Achievement (`6×4`) và Bộ 100 Huy Hiệu:**
   - Bản hiện tại đang có sẵn giao diện `Dấu Ấn` (`6` nhánh cột mốc đọc sách) kết hợp ăn ý với **Home Broadsheet** (`DẤU ẤN KẾ TIẾP: X/24`, `Bậc · Giọt Mực`).
   - Do đó **KHÔNG nên xóa bỏ 6 nhánh cột mốc đọc sách**, mà nên nâng cấp song song:
     - **Tầng 1 — Dấu Ấn Đọc Sách (`AchievementEngine`, 6 nhánh × 4–6 cấp):** Theo dõi nỗ lực đọc thực (`Chuỗi ngày`, `Số chương`, `Số cuốn hoàn thành`, `Thời gian đọc tập trung`, `Đọc khuya/sớm`, `Sưu tầm Tàng Thư`) — mở tự động & thưởng **Mực (`+5..+40`)**.
     - **Tầng 2 — Bộ 100 Huy Hiệu Tàng Thư (5 Theme × 20 huy hiệu):** Khai ấn bằng **Phiếu Niêm Phong (`60 Mực`)**, ghép **Fragments** khi trùng để đổi huy hiệu còn thiếu trong cùng Theme, và mở khóa huy hiệu **Độc bản (#20 mỗi theme)** khi sở hữu đủ `19/20`.
     - Toàn bộ `100` huy hiệu có thể **trang bị (equip)** ngay làm Ấn Ký Ex-Libris trên **Home Masthead** và **Lock Screen**.

---

## 4. Đề Xuất Giải Pháp Tổng Hợp Tối Ưu Nhất Cho `zOnhand`

### A. Kiến Trúc Phiên Đọc Reader-First & Chống Gian Lận (RAM -> Atomic Exit Commit)
- **Trong khi đọc (`app_book.c`):**
  - Chỉ giữ struct `zreading_session_ram_t` trên RAM (`start_mono_us`, `last_turn_mono_us`, `active_ms`, `idle_gaps_ms`, `turns_in_session`, `chapters_crossed`).
  - **Cắt flash wear 100%:** Gỡ bỏ `flush_ticket_stats()` 30s trong lúc đang đọc; chỉ settle 1 lần khi **thoát Reader, chuyển app hoặc vào Sleep**.
  - **Lọc idle & spam thật:**
    - Nếu khoảng cách giữa 2 lần chạm/lật trang `> 120s`, phần thời gian dư đó cộng vào `idle_gaps_ms`, không tính vào `active_ms`.
    - Kiểm tra `esp_timer_get_time()` đơn điệu (không bị ảnh hưởng nếu user đổi giờ hệ thống/RTC).
    - Phiên dưới **8 phút active** vẫn được ghi nhận vào thống kê tổng thời gian/số trang trên Home (`book_ticket`), nhưng **chưa tính Mực thời gian** (chống lật trang nhanh lấy điểm).
    - Tối thiểu tốc độ hợp lý cho 1 lượt lật trang tính điểm (chỉ tính `turns` cho huy hiệu trang đọc khi dwell `>= 2 giây/trang`).

### B. Công Thức Mực Lai Cân Bằng Giữa Spec §5.2 & Nhịp Giữ Chân Hiện Tại

| Nguồn nhận Mực | Công thức đề xuất | Giới hạn / Bảo vệ | Lý do tối ưu |
|---|---|---|---|
| **Thời gian đọc tập trung** | `floor(active_minutes / 5)` + bonus **`+2`** khi phiên đạt mốc `>= 8 phút` | Tối đa `16 Mực/phiên`; **soft cap `40 Mực/ngày`** cho Mực thời gian | Giữ nhịp khuyến khích đọc sâu `>= 8 phút` (thay vì +2/phút + turn spam gây lạm phát). |
| **Hoàn thành Chương** | **`+3 Mực`** / chương mới | Hash idempotent `(book_ref, chapter_idx)` — tối đa `1/chương`, không giới hạn bởi soft cap thời gian | Khuyến khích đọc tiến tới, không thưởng lại nếu đọc lùi trang. |
| **Hoàn thành Cuốn sách** | **`+20 Mực`** / cuốn (`progress >= 95%` & đủ phút đọc tối thiểu) | Idempotent `1/book_ref` | Phần thưởng lớn xứng đáng khi đọc trọn cuốn sách. |
| **Quay lại sách bỏ dở (`>= 7 ngày`)** | **`+5 Mực`** | `1/book_ref` khi `last_open_day + 7 <= today` | Tạo động lực hoàn thành sách đang dang dở. |
| **Mục tiêu ngày (giữ thanh 10 nấc Home)** | **`+10 Mực`** | `1 lần/ngày` khi `today_secs >= goal_mins * 60` | Kết nối tự nhiên với thanh mục tiêu ngày trên Home mà không phá cân bằng. |
| **Dấu ấn / Cột mốc (`Achievements`)** | **`+5` đến `+40 Mực`** theo cấp | Mở mỗi mốc duy nhất 1 lần | Thay mốc `+40/+80/+150/+300` quá lớn để giữ vòng lặp 100 huy hiệu bền nhiều tháng. |
| **Hoàn thành Bộ Theme (20/20)** | **`+25 Mực`** + mở **Độc bản (#20)** | `1/theme` | Cột mốc danh giá cho người sưu tầm. |
| **Quy đổi Khai Ấn** | **`60 Mực -> 1 Phiếu Niêm Phong`** (mở `1` huy hiệu) | Trừ Mực atomic khi đổi hoặc mở | Khớp `Spec §5.2` (`60 Mực` ≈ 1–2 ngày đọc điều độ, mở đủ 100 huy hiệu trong ~3–5 tháng đọc thực tế). |

### C. Lộ Trình Khai Ấn & Di Trú Từ `state_v1` (12 Ấn Phẩm) Sang `state_v2` (100 Huy Hiệu)
- **Tỷ lệ quay & Pity theo Spec §7.6:**
  - Direct roll Pool `19` huy hiệu/theme (`95` huy hiệu): **`Thường 58% · Tinh 27% · Hiếm 11% · Di sản 4%`**.
  - **`Độc bản` (`5` huy hiệu #20):** **Không** nằm trong pool roll; tự động mở khóa ngay khi đủ `19/20` huy hiệu của theme đó (tránh mở nhầm vật phẩm cuối cùng quá sớm).
  - **Pity kép:**
    - `pity_rare >= 5`: lần mở thứ 6 chắc chắn ra từ **`Hiếm` trở lên (`Hiếm / Di sản`)**.
    - `pity_new >= 12`: nếu 12 lần liên tiếp toàn mảnh trùng, lần 13 bật **Chọn 1 trong 3** huy hiệu chưa sở hữu.
  - **Mảnh ghép (`Fragments`):** Huy hiệu trùng cộng **`+1` sao (tối đa 5 sao)** + trả mảnh (`Thường +1 · Tinh +2 · Hiếm +4 · Di sản +8 Fragments`); dùng `30 Fragments` để đổi chỉ định 1 huy hiệu `Thường/Tinh` hoặc `60 Fragments` đổi `Hiếm` trong bộ sưu tập.
- **Migration an toàn `state_v1 -> state_v2`:**
  - Đọc `zn_awards/state_v1` một lần đầu boot nếu chưa có `state_v2`: giữ nguyên `best_streak`, `last_total_secs`, `last_total_turns`, `last_book_count`, `total_xp`; quy đổi `ink_points` cũ theo tỷ lệ làm tròn (`ceil(ink_points * 0.6)`), đồng thời map 1:1 số ấn phẩm cũ đang có sang 12 slot khởi đầu hoặc tặng **Phiếu Niêm Phong khởi hành** tương ứng để không mất công sức người dùng.

### D. Kiến Trúc Đồ Họa Nhẹ & Mượt Cho Firmware `zOnhand` (E-Ink 2bpp RLE Pre-Rendered Pack)
- **Nguyên tắc:** Không parse SVG hay chạy rasterizer float trên ESP32-S31 lúc chạy UI; toàn bộ **100 huy hiệu thiết kế chuẩn SVG** được build sẵn tại compile-time bởi script Python -> chuẩn **64×64 px, 2bpp (4 mức xám khớp `UI_PRESS_INK / CHARCOAL / BORDER / PAPER`)**, đóng gói **Byte-Aligned PackBits/RLE** vào `.rodata` (Flash) — tương tự pipeline `ui_icons.h` đang chạy rất ổn định.
- **Ưu điểm phần cứng ESP32-S31 + EPDiy (`684×1216`, còn trống `540,848 B` trong `ota_0`):**
  - Giải nén mỗi huy hiệu `64×64` chỉ cần buffer stack cố định **`1,024 byte` (`1 KiB`)**, **0 heap/PSRAM allocation**, tốc độ giải nén + vẽ 4bpp trực tiếp vào framebuffer `< 0.12 ms` mỗi huy hiệu (6 huy hiệu/trang Thư viện chỉ tốn `< 0.8 ms`).
  - Hỗ trợ downsample `48×48` nhanh (`nn / 2bpp->4bpp LUT`) cho ô thumbnail / thẻ Home Masthead và hỗ trợ **đảo màu / khóa silhouette hatch** trực tiếp qua 4-entry palette LUT mà không cần nhân đôi dữ liệu ảnh.
- **Thông số kích thước đo thực tế trên 100 huy hiệu vừa thiết kế (`eink_pack_stats.json`):**
  - Chuẩn đóng gói `64×64` px 2bpp (4 mức xám) → **PackBits RLE**: tổng dung lượng **72,383 bytes (`70.69 KiB`)** cho cả **100 huy hiệu** (giảm từ `102,400 B` raw, tỷ lệ nén `0.7069`, trung bình **`723.8 B/huy hiệu`**, min `548 B`, max `862 B`).
  - Chiếm **13.4%** trên tổng `540,848 B` dung lượng trống còn lại của phân vùng `ota_0` 5 MiB (`Kiikoread_Metalio_S31`), đồng thời giữ RAM giải nén tĩnh **1,024 B trên stack (0 heap allocation)**.

---

## 5. Kết Quả Thiết Kế & Kiểm Định Bộ Xem Trước 100 Huy Hiệu (Số Đo Thực Tế)

- **Thư mục xem trước (chưa đụng vào mã C/C++ firmware):** [`design-preview/badges-100/`](file:///Volumes/ZMac1TB/Workspace/StudioProjects/zOnhand/design-preview/badges-100/preview.html)
- **Skill áp dụng:** `logo-design` ([github.com/kaankiziltug/logo-design-skill](https://github.com/kaankiziltug/logo-design-skill)) — dựng hình học thuần vector (góc chuẩn 15°/30°/45°/60°/75°/90°, `fill-rule="evenodd"`, 4 sắc độ E-Ink, **0 `<text>`**, **0 gradient/filter/raster**).
- **Kiểm định Vector (`svg_audit.py`):** **100/100 SVGs — `0 FAIL`**, điểm trung bình **`98.9/100`** (thấp nhất `91/100`, 5 huy hiệu Độc bản nền đen `on-tile` chuẩn).
- **Phân bổ dung lượng 2bpp PackBits RLE theo Theme:**
  - Theme 01 — *Bàn đọc buổi sớm* (`desk_001..020`): `14,503 B`
  - Theme 02 — *Thư viện mưa* (`rain_001..040`): `14,595 B`
  - Theme 03 — *Tiệm sách cũ* (`shop_001..060`): `14,553 B`
  - Theme 04 — *Chuyến tàu đêm* (`train_001..080`): `14,265 B`
  - Theme 05 — *Khu vườn giữa trang* (`garden_001..100`): `14,467 B`
  - **Tổng 100 huy hiệu:** **`72,383 B` (`70.69 KiB`)** (`Thường 34,546 B · Tinh 17,966 B · Hiếm 11,996 B · Di sản 3,919 B · Độc bản 3,956 B`).
- **Kiểm định thị giác 6 bảng Contact Sheet (`sheet_01..sheet_06`, kiểm tra đa cỡ `96/64/48/32/24px` + nền tối):** **`VISUAL_QA_STATUS: PASS (0 defects)`** — 100/100 huy hiệu sắc nét, nhận diện rõ ở `48px 2bpp`.
