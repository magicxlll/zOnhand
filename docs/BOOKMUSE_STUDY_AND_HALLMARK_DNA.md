# Nghiên cứu App BookMuse (Craft Anything) & Trích xuất ADN UI/UX (Hallmark Study) cho zOnhand OS

> **Nguồn đối chứng:** Bộ split APK BookMuse (`muse/base.apk`, `muse/split_config.vi.apk`, `muse/split_config.arm64_v8a.apk`, `muse/split_config.xxhdpi.apk`, `muse/split_voices.apk`) + 3 ảnh chụp giao diện thực tế (`Trang chủ`, `Bảng tin`, `Thư viện`).  
> **Mục tiêu:** Chắt lọc tính năng đắt giá của BookMuse và chuyển hóa trọn vẹn **ADN UI/UX** (bố cục biên tập hình học Bauhaus, thẻ sách tối giản, thanh điều hướng viên thuốc nổi + nút FAB tìm kiếm tách rời, Bento thống kê, chuỗi ngày đọc) sang màn hình **E-Ink 16 tông xám (`684×1216`, 4bpp `0x00..0xF0`)** trên **Metalio E-Ink 4 Plus** (`zOnhand OS`).

---

## Phần 1 — Phân tích Craft Anything: Kiến trúc & Tính năng BookMuse (`com.leongo.bookmuse` v1.0.22)

### 1.1 Hồ sơ kỹ thuật xác thực từ APK (`ev_...`)
- **Định danh gói (`ev_5b27d587`):** `com.leongo.bookmuse`, `versionName="1.0.22"`, `versionCode=24`, `minSdkVersion=32`, `targetSdkVersion=37`, chữ ký v2/v3, 3 file DEX (`16,746` class), `46` components, `14` quyền (media playback foreground service, biometric, local network, TTS service).
- **Lõi hiển thị & đọc sách (`ev_895d1ba9`, `ev_39c9736a`):**
  - Readium engine (`assets/readium/readium-css/*`, `bookmuse/joined.html`, `bookmuse-readability.js`, `selection-pin.js`, `image-corners.js`).
  - Kiểu chữ hệ thống đóng gói sẵn: **`BeVietnamPro`** (`Regular`, `Medium`, `SemiBold`) dùng cho UI tiếng Việt & chữ bìa sách biên tập; **`Literata`** + Charter, Iowan Old Style, Georgia, Baskerville, Athelas, Palatino, OpenDyslexic cho nội dung đọc.
  - Bảng màu khai báo trong `resources.arsc`: `window_background [default] = #FFF4E9DC` (giấy kem ấm) và `window_background [night] = #FF1F1E1D` (than tối).
- **Cơ sở dữ liệu cục bộ (`ev_378fb426`, `BookmuseDatabase` — 22 bảng Room SQLite):**
  - Đọc & tiến độ: `book_local`, `folders`, `folder_entries`, `reading_days` (theo dõi số giây đọc & nghe theo từng ngày `dayKey`), `reminders` (nhắc nhở đọc).
  - Ghi chú & học từ: `annotations` (tô sáng, ghi chú, vị trí chương), `history_entries` (lịch sử tra/dịch từ theo ngữ cảnh sách), `review_logs` (ôn tập thẻ từ kiểu SRS), `chat_threads` (lịch sử hội thoại AI gắn theo `bookKey`).
  - Đồng bộ & ngoại tuyến: `outbox`, `sync_meta`, `merge_snapshot`.
- **Thư viện native C/C++/AI (`ev_3c569c78`, `ev_8149d0c4`):**
  - **Voice TTS đa ngôn ngữ (`libbookmuse_phonon.so`, 5.99 MB):** chạy mô hình `model.q8.gguf` (`74.55 MB`) với **80+ giọng `.safetensors`** (`en, fr, de, pt, es`).
  - **Voice TTS Tiếng Việt chuyên biệt (`libbookmuse_seag2p.so`, 3.38 MB + ONNX Runtime 34.2 MB):** `sea_g2p.bin` (`50 MB`) + `text_encoder.onnx` + `duration_predictor.onnx` + `step.onnx` + `codec_decoder.onnx` + **12 giọng Việt Nam** (`ba_phuc`, `bao_tran`, `dang_khoa`, `dieu_linh`, `hai_dang`, `hoang_long`, `mai_chi`, `ngoc_han`, `tam_an`, `thu_ha`, `trung_hieu`, `van_thanh`).
  - **Truyện tranh & PDF (`libbookmuse_comic.so`, `RarNative`):** hỗ trợ đọc CBZ/CBR/PDF và công cụ **chuyển PDF văn bản sang EPUB (`pdf_convert`)** (cảnh báo khi PDF là trang scan).
  - **Dịch & nhận diện ngôn ngữ offline (`libtranslate_jni.so` + `liblanguage_id_l2c_jni.so` + `tflite_langid`)** và `TranslateActivity` dịch nhanh từ ứng dụng khác.
- **Hệ sinh thái kết nối nguồn & AI (`ev_9f158634`, 2,459 chuỗi Việt hóa):**
  - 5 nguồn nhập sách trực tiếp: `Tệp` (local), `Danh mục` (OPDS), `Dropbox`, `Drive` (`googleapis.com/auth/drive.readonly`), `Liên kết` (URL web readability + mã QR chia sẻ 7 ngày).
  - Tích hợp **MCP Connectors (`AiAgentsRoute`)** cho Claude, ChatGPT, Cursor, Claude Code thao tác thư viện/phần tô sáng.

### 1.2 Chọn lọc tinh túy BookMuse phù hợp phần cứng ESP32-S31 Metalio 4 Plus
| Khả năng của BookMuse | Khả thi trên ESP32-S31 (`684×1216`, 5 MiB `ota_0`) | Cách đưa vào `zOnhand OS` |
|---|---|---|
| **Kiến trúc UI/UX (Home Streak, Bảng tin/Danh mục, Thư viện 5 nguồn + Bento, Bìa hình học)** | **100% khả thi** bằng vector primitive C99 nhẹ (~6–10 KB code) | Áp dụng toàn bộ vào `ui_zen_theme`, `ui_nav`, `app_dashboard`, `app_book`, `app_ztruyen`, `app_files`, `app_tts_player`, `app_ai_assistant`, `app_device_settings` |
| **Theo dõi chuỗi ngày đọc (`reading_days`) & mục tiêu hàng ngày** | **Có sẵn nền NVS `mt_ticket` / `book_ticket_recent_days(30)`** | Tính streak liên tục thực tế từ `book_ticket_recent_days()` thay cho widget tĩnh, hiển thị huy hiệu `00 ngày liên tiếp` + dải 7 ngày `T2..CN` |
| **Bìa sách biên tập hình học tối giản cho sách không có ảnh bìa** | **100% khả thi** (hình học tròn, vòm sóng, lưới halftone + `•••` badge + tên sách) | Viết `ui_muse_draw_geometric_cover()` 4 biến thể deterministic theo hash tên sách cho Home, Thư viện, Z-Truyện và TTS Player |
| **Truy cập 5 nguồn sách ngay từ Thư viện (`Tệp`, `Z-Truyện`, `OPDS`, `Drive`, `Truyền`)** | **Có sẵn module** (`app_files`, `app_ztruyen`, `opds_client`, `app_transfer`) | Đưa dải 5 ô nguồn sách lên đầu trang `Thư viện` để mở 1 chạm |
| **TTS 3 tầng + BT + Sách nói (`ListeningService`)** | **Có sẵn `ztts_engine` (Edge/Gemini/VTTS/Studio) + BH1098G BT** | Bố cục lại `app_tts_player` theo phong cách Bento Speed/Volume + pill 3 tầng giọng + mini bìa |
| **ONNX/GGUF 250 MB trên máy** | Không vừa Flash 16 MB / S31 MCU | Giữ kiến trúc **Edge/Gemini Cloud + VTTS C99 onboard + Studio Audio** của zOnhand OS |

---

## Phần 2 — Hallmark `study`: Chẩn đoán ADN Giao diện BookMuse

### 2.1 Báo cáo Chẩn đoán (5 bước: Surface · Type · Structure · Motion · Rhythm)
- **Thể loại & Macrostructure:** Bộ 3 màn hình sử dụng **App Shell editorial hình học tối giản** kết hợp **Bottom Floating Pill Bar + Detached Circular Search FAB (`N5 Floating Pill + FAB`)**:
  - **Trang chủ (`Home`):** Header bất đối xứng (eyebrow ngày + chào buổi 2 dòng bên trái đối trọng **huy hiệu tròn Streak ngoại cỡ** cắt mép trên-phải + vòng quỹ đạo mảnh + cụm chấm halftone) → Dải lịch 7 ngày nằm ngang → **Featured Continue-Reading Card** (bìa trái + thanh tiến độ mảnh + pill CTA `[Đọc]` + mũi tên `→`) → **Today's Pick Bento Card** chia 2 tầng bằng đường kẻ hairline.
  - **Bảng tin (`Feed`):** Họa tiết hình học tròn góc trên-trái + **3 nút tròn viền mảnh** góc trên-phải + **họa tiết 4 đường sóng sin (`≈≈≈≈`)** căn giữa trên tiêu đề đậm → **Thanh tìm kiếm viên thuốc** → **Bộ chuyển 2 phân đoạn viên thuốc toàn chiều rộng** → Danh sách thẻ viền bo tròn lồng thông tin sách gọn.
  - **Thư viện (`Library`):** Hình tròn cắt mép + vòng quỹ đạo + 4 đường sóng sin + nút lọc tròn → Tiêu đề đậm `Thư viện` → **Dải 5 ô nguồn sách vuông bo góc** (`Tệp | Danh mục | Dropbox | Drive | Liên kết`) → **Lưới Bento 2+3** với chữ số tabular lớn → Mục `Gần đây` hiển thị thẻ bìa biên tập lớn.
- **Typography Roles:**
  - *Display Role:* Soft Geometric Sans đậm (`BeVietnamPro SemiBold/Medium`), không viết nghiêng (`no italic display` — đạt Hallmark Gate 38a), số liệu dùng dạng bảng (`tabular`).
  - *Body Role:* Sans trung tính sạch, phân cấp 2–3 dòng ngắn, cắt gọn gọn gàng.
  - *Label Role:* Micro-eyebrow chữ thường hoặc hoa nhỏ giãn nhẹ (`THỨ 2..CN`, `Lựa chọn hôm nay`).
- **Surface & Rhythm:**
  - Trên app di động: Dark Mode than ấm (`#1F1E1D` nền, `#262422` thẻ, `#F4EFE6` chữ kem, `#E05A50` nhấn san hô chiếm `~5–7%` viewport cho huy hiệu streak, chấm hôm nay, thanh tiến độ, tab đang chọn).
  - Nhịp thở (`Rhythm`): Rộng thoáng (`medium-generous`), lệch trục có chủ đích ở vùng Hero đầu trang, đường kẻ mảnh (`hairline`) phân tách thay vì xếp viền dày chồng chéo.

### 2.2 Schema Trích xuất ADN (Hallmark Study Schema)
```json
{
  "source_mode": "image",
  "source": "public-reference (BookMuse v1.0.22 screenshots + APK tokens)",
  "refusal": "ok",
  "macrostructure": "Editorial Geometric Bento App Shell",
  "nav": { "archetype": "N5-Floating-Pill-Plus-FAB", "knobs": { "tabs": 4, "fab": "detached-right-search", "radius": "full-pill" } },
  "display_role": "soft geometric sans (roman, bold)",
  "display_face": "BeVietnamPro SemiBold (verified in APK)",
  "body_role": "neutral grotesque / editorial sans",
  "body_face": "BeVietnamPro Regular + Literata (verified in APK)",
  "label_role": "compact geometric sans",
  "paper_band": "light >85 (E-Ink 16-gray inversion: #FFFFFF paper, #F0/#E0 stone) mapped from #1F1E1D dark / #F4E9DC light APK",
  "accent_hue_band": "neutral charcoal anchor (0x20) on E-Ink (5-7% area footprint)",
  "density": "medium-generous",
  "asymmetry": "top-left editorial title vs top-right oversized circular medallion & orbital motif",
  "treatments": ["oversized-cropped-circle-medallion", "halftone-dot-cluster", "thin-orbital-ring", "4-line-sine-wave-ornament", "floating-pill-nav", "geometric-minimalist-covers"],
  "reveal": "none (E-Ink zero-flash static layout + localized DU/GL16 partial updates)",
  "anti_patterns": ["zero-emoji-icons", "zero-hover-bloat", "zero-italic-display", "no-solid-black-fullpage-fill-on-eink"]
}
```

---

## Phần 3 — Chiến lược Chuyển thể sang Màn hình E-Ink 16 Tông Xám (`684×1216`, 4bpp)

1. **Nghịch đảo bề mặt thông minh cho E-Ink (`ED047TC2` 16 mức xám `0x00..0xF0`):**
   - Toàn màn hình dùng **giấy trắng tinh (`0xFF`)** làm nền chính để triệt tiêu bóng ma (ghosting) và chớp đen khi chuyển trang.
   - Bề mặt thẻ nổi dùng **xám đá dịu (`0xF0` / `0xE0`)** kết hợp **viền bo `r = 20..24px` dày `2px` màu than (`0x40`)** — sắc nét ngay cả ở chế độ làm mới nhanh `DU/BW`.
   - **Điểm nhấn ~6% diện tích (thay cho màu đỏ san hô trên OLED)** được quy đổi thành **Than chì đậm (`0x20`) kèm chữ/biểu tượng trắng (`0xFF`)**:
     - Huy hiệu tròn ngoại cỡ **Chuỗi ngày đọc (`00 ngày liên tiếp`)** ở góc trên-phải Trang chủ.
     - Vòng tròn cắt mép trang trí trên đầu `Thư viện`, `Z-Truyện`, `Tệp`, `Bạn`.
     - **Thanh điều hướng viên thuốc nổi đáy màn hình (`y = 1106..1200`)** màu than `0x20` với tab đang chọn là **viên thuốc trắng `0xFF` chữ đen**, đi kèm **nút tròn FAB tách rời bên phải (`cx = 608`)**.
     - Nút CTA chính (`[Đọc]`, `[Phát]`, `[Tải SD]`, `[Lưu]`), thanh tiến độ đã đọc, chấm ngày hôm nay.
2. **Bảo toàn tuyệt đối Vùng an toàn Hệ thống & Phần cứng:**
   - Thanh trạng thái `y = 0..68` luôn sạch — mọi họa tiết tròn ngoại cỡ ở đầu trang đều cắt biên trên tại `clip_top = 68`.
   - Ngưỡng `UI_NAV_TOP = 1096`, `UI_NAV_TOUCH_TOP = 1080`, `UI_NAV_REFRESH_END = 1088` giữ nguyên để khóa vùng quét cục bộ phần cứng `epdiy` không làm lem đáy.
   - Chế độ đen trắng đơn sắc (`display_monochrome_content()` trên `Tệp tin` và `Cài đặt`) vẫn đạt tương phản >7:1 vì chữ đen/trắng nằm trên nền sạch `0xFF`/`0x20`.
