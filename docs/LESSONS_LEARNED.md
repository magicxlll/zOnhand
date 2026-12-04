# zOnhand — Lessons Learned (`docs/LESSONS_LEARNED.md`)

> Kho bài học thực chiến của dự án `zOnhand` (Metalio E-Ink 4 Plus 4.7" + macOS Simulator + Firmware `zOnhand OS`).  
> Đồng bộ tự động sang `$HOME/.zapp-brain/05-Apps-Knowledge/zonhand/zonhand-LESSONS.md` qua `bash scripts/sync_to_brain.sh`.  
> Bài học dùng chung cho toàn hệ sinh thái Z gắn nhãn `[GLOBAL:uiux|audio|git|security]`.

1. **Map Phần Cứng Thật Metalio E-Ink 4 Plus vs Ảnh Marketing (`2026-10-28`)**:
   - **RCA:** Ảnh quảng cáo dễ gây nhầm là có núm xoay cạnh phải, nhưng đối chiếu `config.h` và `metalio_keys.cc` cho thấy máy có **4 nút thật** (`BOOT=GPIO61`, `VOL+=TCA P10`, `VOL-=TCA P11`, `POWER=TCA P17`), còn `TCA P13` là chân **output** phát 15 xung 100ms để tắt nguồn (không bấm được).
   - **Quy chuẩn:** 3 vạch cảm ứng dưới cằm/cạnh là **Virtual Keys** do chip chạm `FT6336U`/`CST836U` báo tọa độ ngoài màn hình (`Y=1600`, `X=100/200/300` -> Home/Prev/Next). Không bao giờ đoán GPIO từ ảnh marketing; luôn trích từ source BSP thật.

2. **Đường Âm Thanh Metalio E-Ink 4 Plus Qua BH1098G & NS4150B (`2026-10-28`)**:
   - **RCA:** ESP32-S31 không chạy Bluetooth A2DP Classic trực tiếp từ stack NimBLE (BLE only); loa ngoài và tai nghe Bluetooth Classic đi qua module phụ **BH1098G** giao tiếp **UART AT (115200 bps)** và **I2S Slave** (`BCLK=GPIO42`, `WS=GPIO43`, `DOUT=GPIO44`), bật nguồn qua `TCA P14` (`BT_PA_PWR`) và `TCA P04` (`NS4150B PA_EN`).
   - **Quy chuẩn:** Khi phát TTS hoặc Audiobook qua loa/tai nghe Bluetooth, phải gửi lệnh chuyển mode `AT+RX=2`/`AT+MODE=1` (loa) hoặc `AT+TX=1`/`AT+MODE=2` + `AT+BTSCO=0` + `AT+PP=1` (tai nghe BT) kèm độ trễ ổn định (500–700ms, tối thiểu 2000ms giữa 2 lần đổi mode) trước khi kiểm tra clock I2S.

3. **macOS Cocoa Main-Thread Guard Trong Shim FreeRTOS SDL2 `[GLOBAL:uiux]` (`2026-10-30`)**:
   - **RCA:** Trên macOS, việc gọi `SDL_PollEvent` hoặc API AppKit/Cocoa (`nextEventMatchingMask`) từ worker `std::thread` (mô phỏng `xTaskCreate`) gây crash `NSInternalInconsistencyException`.
   - **Quy chuẩn:** Mọi vòng lặp SDL2 event pump và render texture bắt buộc chạy trên main thread; `vTaskDelay` của thread khác chỉ sleep và đẩy frame buffer đã khóa mutex để main thread lấy ra hiển thị.

4. **Cô Lập `vendor/` Read-Only Và Không Nhúng Đường Dẫn Dev Hay Token `[GLOBAL:security]` (`2026-10-30`)**:
   - **RCA:** Simulator cần liên kết trực tiếp mã nguồn C/C++ firmware thật nhưng không được làm bẩn cây upstream hoặc vô tình đẩy token/đường dẫn tuyệt đối lên repo công khai.
   - **Quy chuẩn:** Đặt source firmware tham chiếu trong `vendor/` (gitignored, read-only), đặt mọi shim phần cứng trong `sim/shim/` hoặc `sim/dpReader-sim/src/`, dùng đường dẫn tương đối/`$HOME` và giữ credential Git ngoài working tree.

5. **Khắc Phục Lỗi Mac M4 Không Nhận USB ESP32-S31 & Giữ Zero-USB OTA (`2026-12-04`)**:
   - **RCA:** Trên Apple Silicon (Mac M4), cáp USB-C to USB-C trực tiếp thường không kích hoạt CC1/CC2 `5.1 kΩ` pull-down trên mạch ESP32-S31, khiến máy không cấp VBUS/USB CDC; đồng thời ESP32-S31 ROM bootloader dùng `esptool --no-stub` và phụ thuộc `GPIO36` USJ mux. Windows không hề bắt buộc.
   - **Quy chuẩn:** Giữ nguyên `.project_name` và layout phân vùng `5 MiB` của `dpReader31` để người dùng cài **Zero-USB** qua thẻ SD/Wi-Fi (`ota_update.c`) kèm rollback phần cứng; khi cần USB trên Mac M4, dùng **Hub USB-C → USB-A + cáp USB-A → USB-C có data**, mở `Cài đặt -> Nạp ROM (BOOT)`, chạy `esptool >= 5.6` hoặc Chrome Web Serial (`scripts/diagnose_mac_usb.sh`).

6. **Loại Bỏ Đường Dẫn Host Khỏi Binary ESP-IDF Bằng `-fmacro-prefix-map` `[GLOBAL:security]` (`2026-12-04`)**:
   - **RCA:** Ngay cả khi bật `CONFIG_COMPILER_HIDE_PATHS_MACROS=y`, ESP-IDF v6.1 chỉ map `${IDF_PATH}` và `${PROJECT_DIR}`, không map các file `.c` sinh động trong `${CMAKE_BINARY_DIR}` (như `s31_cache_compat`), làm lọt chuỗi đường dẫn máy dev vào `.bin`.
   - **Quy chuẩn:** Luôn thêm `idf_build_set_property(COMPILE_OPTIONS "-fmacro-prefix-map=${CMAKE_BINARY_DIR}=build" APPEND)` trong `CMakeLists.txt` gốc và kiểm tra `.bin` sau build bằng scanner tự động (`verify_zonhand_release.py`).

7. **Ngăn Cắt Chuỗi Silent Trong `snprintf` Với GCC `-Werror=format-truncation=` `[GLOBAL:uiux]` (`2026-12-04`)**:
   - **RCA:** Clang simulator cho phép `snprintf(dst, sizeof(dst), "%s", src)` khi `sizeof(src) > sizeof(dst)`, nhưng ESP-IDF GCC (`-Werror=format-truncation=`) sẽ chặn build để tránh cắt mất dữ liệu URL/ID tiếng Việt.
   - **Quy chuẩn:** Cấp đủ kích thước buffer đích theo tổng độ dài thực tế hoặc dùng giới hạn độ chính xác rõ ràng (`%.Ns`) tại mọi `snprintf` tạo URL/path động.

8. **Pipeline Audio 16 kHz Sạch Và Bù Tương Phản Zen Không Làm Bẩn Page Cache `[GLOBAL:audio]` (`2026-12-04`)**:
   - **RCA:** Đầu ra TTS MP3 (24 kHz) hoặc Sonic cần hạ mẫu mượt về chuẩn 16 kHz I2S Slave của phần cứng mà không aliasing hay méo giọng khi tăng tốc 0.7x–2.0x; đồng thời áp LUT tương phản E-Ink `-5..+5` trực tiếp vào frame đã cache sẽ làm cộng dồn sai lệch màu khi người dùng đổi nấc.
   - **Quy chuẩn:** Luôn chạy bộ lọc LPF Butterworth bậc 4 ở `6.5 kHz` trước resample + Sonic `16 kHz` (`pcm_pipeline.c`), và chỉ áp `ui_zen_apply_contrast_rect()` lên `body_rect()` sau khi lưu/tải `reader_page_cache`.

9. **Quy Tắc Tương Phản & Binarize Monochrome Trên E-Ink `display_monochrome_content()` `[GLOBAL:uiux]` (`2026-12-04`)**:
   - **RCA:** Trên màn hình danh sách/cài đặt (`app_files.c`, `app_device_settings.c`), hàm phần cứng `display_monochrome_content()` cắt ngưỡng nhị phân ở nibble `8` (`>= 0x80` -> `0xFF` trắng, `< 0x80` -> `0x00` đen) cho vùng `y < 1088`; do đó mọi chữ tối/họa tiết dùng màu `0x80`–`0xB0` đều biến mất hoàn toàn sau khi binarize, và mọi chữ tiêu đề đặt đè lên cung tròn `0x20` cũng thành đen trên đen.
   - **Quy chuẩn:** Giữ viền/họa tiết/mực cần hiển thị trên nền trắng ở mức `0x40`–`0x70` (`< 0x80`), tách cung tròn/vòng tròn Bauhaus khỏi hộp tiêu đề tối thiểu `18–30 px` theo trục Y hoặc đặt đối xứng sang phải ở trang không dời header, và tách lớp clear top bar (`ui_fill_rect_fast` cuộn danh sách) ra trước khi vẽ họa tiết trang trí.

10. **Vô Hiệu Hóa Frosted Glass Đè Bìa Sách & Vô Hiệu Hoá Cache Bìa Cũ Khi Đổi Template (`2026-12-04`)**:
    - **RCA:** Lớp `draw_shelf_guard()` (mô phỏng kệ acrylic mờ của `dpReader31` cũ) vẽ đè lên phần dưới bìa sách `top + 136..226`, biến dải tiêu đề sách dưới bìa thành vệt mờ khó đọc trong lưới thẻ BookMuse mới; đồng thời cache bìa `.metalio_s31/covers/*.bin` trên thẻ nhớ tiếp tục trả bitmap cũ nếu chưa xóa cache sau khi sửa renderer.
    - **Quy chuẩn:** Bỏ qua `draw_shelf_guard()` ở chế độ lưới `SHELF` khi dùng thẻ phẳng BookMuse, và sau khi chỉnh logic tạo bìa tự động cần làm mới thư mục cache `.metalio_s31/covers/` khi kiểm thử.

11. **Chống Vỡ Glyph `[NO GLYPH]` & Cắt Từ Dangling Trên Bìa Procedural E-Ink `[GLOBAL:uiux]` (`2026-12-04`)**:
    - **RCA:** Font built-in nhẹ trên firmware đọc sách Việt-Anh thường không có glyph CJK (`河边记事`), dẫn tới ô vuông `[NO GLYPH]`; ngoài ra việc nối/cắt chữ sau khi đo `wrap_title()` hoặc bỏ qua `line2` vì thiếu chiều cao làm rơi dấu `...` và để sót dấu `(` mở đầu dòng.
    - **Quy chuẩn:** Kiểm tra `ttf_font_slot_has_text()` / `ui_font_has_text()` **ngay trước khi wrap**, chuẩn hóa dấu `_` thành khoảng trắng để ngắt từ tự nhiên, và luôn chèn dấu `...` (cắt dấu `(`/khoảng trắng thừa ở đuôi) bất cứ khi nào `line2` bị lược bỏ do giới hạn chiều cao hoặc tràn bề rộng.

12. **Thiết Kế Độc Bản `Editorial Press` Kết Hợp Z-Truyen 70/30 Diptych & Danh Ngôn AI Bất Đồng Bộ Trên E-Ink `[GLOBAL:uiux]` (`2026-12-04`)**:
    - **RCA:** Việc giữ các chi tiết nhận diện của app khác (vòng tròn góc lớn, lưới halftone, sóng sin 4 nét, thanh pill nổi kèm FAB tách rời) làm UI mất bản sắc riêng; đồng thời `↻` (`U+21BB`) không có trong `builtin.ttf` (gây ô vuông tofu trên nút `"Đổi câu"`), và gọi HTTP AI đồng bộ khi vào Home sẽ làm đơ thao tác vuốt/bấm trên E-Ink.
    - **Quy chuẩn:** Tách hoàn toàn ngôn ngữ hình ảnh về **zOnhand Editorial Press** (vạch đôi ấn phẩm, thước định vị `⌜ ⌝ ⌞ ⌟`, thẻ folio viền gọn, thanh **Architectural Ink Rail 5 cột** `y=1096` phủ nền `0xE0` + thanh nhấn `5px`), kết hợp bố cục Home **Z-Truyen 70/30 Hero Diptych + cột thống kê không khung**; sinh danh ngôn AI qua worker nền (`zquote_daily`) cache thẻ nhớ + danh ngôn văn học offline; luôn thay ký tự mũi tên Unicode lạ bằng icon vector (`UI_ICON_REFRESH_CW`), chuẩn hóa `_` -> khoảng trắng trước khi wrap tên tệp, và dùng viền kép đen `2px` thay vì nền `0xD0` ở các trang qua hàm nhị phân `display_monochrome_content()`.

13. **Cơ Chế Giữ Chân Độc Giả Trên E-Ink: Xếp Lá Bài Chồng Lớp Sắc Nét & Tách Diamond Khỏi Dấu Colophon `[GLOBAL:uiux]` (`2026-12-04`)**:
    - **RCA:** Khi xếp 3 ảnh bìa sách chồng lớp (playing-card deck) trên màn hình 16 tông xám, ranh giới giữa hai bìa tối bị hòa lẫn nếu thiếu lớp nền cắt trắng; ngoài ra tái sử dụng hàm `ui_press_draw_diamond_mark` (vẽ kèm 2 vạch ngang `-- <> --`) làm hàng sao vật phẩm bị thừa nét gạch ở mép trái, và font chữ `11px` màu `0x60` dễ mờ khi anti-aliasing trên E-Ink.
    - **Quy chuẩn:** Trước khi vẽ mỗi lá bìa chồng lớp (theo thứ tự từ sau ra trước `2 -> 1 -> 0`), luôn đổ viền cắt trắng `UI_PRESS_PAPER` mở rộng `3px` + bóng đổ `4px` để tách từng lá bài sắc nét; tách riêng hàm vẽ kim cương sao đơn lẻ khỏi dấu colophon `-- <> --`; giữ nhãn telemetry nhỏ tối thiểu `12px` mực `UI_PRESS_CHARCOAL` (`0x20`); và mọi chữ trắng đảo ngược trên thẻ đen `UI_PRESS_INK` bắt buộc gọi `ui_text_fixed_vc(..., true)` (không dùng `ui_text_fixed_ink_vc(..., 0xFF)` vì hàm này mặc định nền `UI_INK_WHITE`). Đồng thời dùng hệ thống `zreading_awards` (Điểm Mực, 6×4 Huy Chương, Túi Mù Nhân Phẩm Pity `SR=5 / SSR=10`, trang bị Ấn Ký Ex-Libris & Khung Hero lên thẳng Home + Lock Screen) lưu bền vững trên NVS `zn_awards`.

14. **Chống Trùng Sách macOS NFC/NFD, Center-Crop Kệ Sách Chiều Sâu 3D & Tóm Tắt Chương Không Spoil (`zrecap_chapter`) `[GLOBAL:uiux]` (`2026-12-04`)**:
    - **RCA:** Trên macOS host-sim hoặc thẻ nhớ copy nhiều đường dẫn tương đương, cùng một cuốn sách (`Vạn Tộc Chi Kiếp`) có thể khác mã hóa Unicode NFC/NFD khiến `strcmp(path, ...)` bỏ sót và hiện 2 bìa trùng ở `ĐỌC GẦN ĐÂY`; đồng thời ảnh bìa tỷ lệ tự nhiên làm các cuốn trên kệ cao thấp lệch nhau, và GCC `-Werror=format-truncation` báo lỗi nếu copy chuỗi sau `strstr()` bằng `%s` không giới hạn độ dài.
    - **Quy chuẩn:** Chống trùng trong `consider_book()` bằng cả đường dẫn lẫn cặp `(st_size, st_mtime)` (với `st_size > 0`); dùng `book_cover_crop()` trong `draw_home_cover_crop()` để lấp đầy chính xác khung cao đều nhau (`176px`) kèm gáy trang 3D thu nhỏ dần (`6/5/4 px`) tạo hiệu ứng kệ sách có chiều sâu; và mô-đun tóm tắt chương (`zrecap_chapter`) chỉ đọc byte `0..byte_off` qua `book_open`/`book_chapter_load` rồi đóng ngay `book_close()`, dùng specifier giới hạn (`%.1190s`) trước khi đưa sang AI BYOK.

15. **Ánh Xạ Bìa Sách Hình Thang Phối Cảnh 3D Chuẩn Chiếu, Vô Hiệu Cache Bìa Cũ & Lọc Glyph Khi Fallback `[GLOBAL:uiux]` (`2026-12-04`)**:
    - **RCA:** Khi dựng 3 bìa sách gần nhất thành hình thang phối cảnh nghiêng chồng lớp (`draw_home_cover_trapezoid`) trên màn hình 4bpp E-Ink: (a) nếu chỉ nâng phiên bản code UI mà không tăng `BOOK_AUTO_COVER_VERSION` thì cache `.bin` cũ trên thẻ nhớ/SD ảo vẫn tiếp tục giữ mẫu bìa nhiều nét thừa trước đó; và (b) nếu hàm vẽ fallback hình thang nhận thẳng `item->title` thô chưa lọc glyph (`河边记事_ncx`) trong lúc ảnh bìa bất đồng bộ chưa tải xong ở khung đầu tiên sẽ in 4 ô vuông thiếu chữ (`▯▯▯▯`).
    - **Quy chuẩn:** Mọi thay đổi bố cục bìa auto (`book_cover_auto.c`) bắt buộc tăng `BOOK_AUTO_COVER_VERSION`; mọi điểm vẽ tựa sách thô trên Home/shelf fallback phải đi qua bộ lọc chung `ui_press_sanitize_cover_title()` (cùng chuẩn với thư viện); và ánh xạ ảnh bìa lên hình thang đứng nghiêng phải dùng nội suy phối cảnh xạ ảnh `u = (t * k) / (1 + t * (k - 1))` với `k = h_right / h_left`, vẽ từ sau ra trước (`idx = 2 -> 1 -> 0`) kèm vạch cắt trắng `2px` (`UI_PRESS_PAPER`) ở cạnh phải để giữ ảnh không méo hình và tách lớp sạch trên E-Ink.

16. **Kiến Trúc 4 Nhóm Icon E-Ink Chuyên Biệt, Nút Ngoặc Góc `"L"` & Chuẩn Hóa Monochrome Ngưỡng `0x80` `[GLOBAL:uiux]` (`2026-12-05`)**:
    - **RCA:** Trộn lẫn icon nét mảnh trên toàn bộ UI làm mất phân tầng thị giác ở 297 PPI E-Ink, thanh viền con nhộng lặp lại ở CTA Home dễ nhìn giống app clone, viền hoặc thanh tiến độ dùng màu nhạt `0x90..0xC8` trong màn hình monochrome (`display_monochrome_content()` cắt nhị phân tại nibble `0x80`) bị tẩy trắng hoàn toàn trên thiết bị thật, và `snprintf` chuỗi ghép nhiều biến không đủ kích thước làm compiler ESP-IDF GCC (`-Werror=format-truncation=`) chặn build dù Clang host simulator vẫn cho qua.
    - **Quy chuẩn:** Phân vùng bắt buộc 4 bộ icon trong `tools/gen_ui_icons.py`: **Lucide** (thanh trạng thái trên), **Phosphor `Fill`/`Duotone`** (alpha lớp phụ `0.36` cho Bottom Nav, nút Hero, Thư viện/Phòng nghe), **Tabler** (Cài đặt chi tiết & công cụ dàn trang), **Pixelarticons** (`Nearest-Neighbor` 1-bit không AA tại `ui_icon_is_pixelart()` cho Popup nguồn/khóa & tiết kiệm pin); thay viền con nhộng CTA bằng 2 ngoặc `"L"` đối chéo (`ui_press_draw_two_corners` / `ui_press_draw_bracket_btn`); giữ mọi viền/track trong view monochrome `<= 0x60` (`0x40`/`0x20`); và luôn kiểm tra lại bằng `build_zonhand.py` (`idf.py`) sau simulator để bắt sớm `-Werror=format-truncation=`.

17. **Hệ Thống Dual-Theme E-Ink (`Mực Giấy` & `Phím Nổi`) & Tự Động Tương Phản Nền Trong `ui_text_fixed_ink_vc()` `[GLOBAL:uiux]` (`2026-12-05`)**:
    - **RCA:** Khi bổ sung theme thứ 2 (`Phím Nổi`, keycap/chip nền đen `0x00` chữ trắng `0xFF`) song song theme gốc không viền (`Mực Giấy`), hàm `ui_text_fixed_ink_vc()` từng hardcode `bg = UI_INK_WHITE` (`15`) cho mọi mực xám — khiến toàn bộ chữ trắng (`0xFF`) trên chip/ô lịch hôm nay/pill active/tab dock bị tàng hình thành khối đen đặc.
    - **Quy chuẩn:** Trong `ui_text_fixed_ink_vc()` (`ui_kit.c`), luôn đặt `bg = (ink >= 8) ? UI_INK_BLACK : UI_INK_WHITE` để chữ trắng tự tương phản chuẩn trên nền tối; phân rẽ hành vi nút qua `ui_press_draw_action_btn()` (Theme 0 không viền không nền với hitbox ảo rộng + faux-bold/gạch chân cho nút chính; Theme 1 vẽ keycap đổ bóng cứng); giữ viền/bóng `Phím Nổi` ở `0x00..0x40` để rõ nét cả trên view `display_monochrome_content()`.

18. **Reset Cache Pixel `ui_click_feedback_begin()` Trước Khi Vẽ Trang Mới Để Không Dán Đè Keycap Đổi Màu `[GLOBAL:uiux]` (`2026-12-05`)**:
    - **RCA:** `ui_click_feedback_begin()` từng giữ lại vùng `s_pixels` (`56×56`) chụp từ bottom nav của **trang trước** qua lúc chuyển trang nếu hẹn giờ settle `65 ms` chưa hết (vì UI cũ giả định nền mọi tab đều trắng giống nhau). Ở theme `Phím Nổi` (tab chọn đổi từ trắng+Duotone sang đen+Fill trắng), `ui_click_feedback_nav_finish()` chạy sau `render()` lại ghi đè ô vuông trắng cũ lên giữa phím đen active (`Bàn Đọc`, `Tủ Sách`). Đồng thời lấy mẫu nền từ pixel tâm icon (`s_pixels[center]`) có thể đọc nhầm vào ruột trắng của icon Fill thay vì nền keycap.
    - **Quy chuẩn:** Reset `s_pixels` và `s_nav.tab = -1` ngay trong `ui_click_feedback_begin()` trước khi `render()` vẽ lại toàn trang (chỉ phóng to nhấn tức thời trong pha chuyển trước khi render trang mới), và luôn lấy mẫu màu nền từ góc hộp (`s_pixels[0]`) thay vì tâm glyph.

19. **ESP32 RISC-V 32-bit `int32_t` `%ld` & `-Werror=stringop-overread` Khi Cross-Compile ESP-IDF `[GLOBAL:standard]` (`2026-12-05`)**:
   - **RCA:** Trên host macOS ARM64 `clang`, `int32_t` là `int`, nên `snprintf(..., "%d", x)` và `strnlen(buf, 1024)` biên dịch êm ái; nhưng sang ESP-IDF v6.1 RISC-V GCC 32-bit, `int32_t` là `long int`, và GCC phát lỗi `-Werror=format=`, `-Werror=format-truncation=`, `-Werror=stringop-overread` khi `strnlen` truyền bound lớn hơn mảng khai báo trên struct.
   - **Quy chuẩn:** Mọi `int32_t` khi truyền vào `snprintf`/`printf` phải dùng `(long)` với `%ld` (hoặc `PRId32`), giới hạn `%.*s`/`%.Ns` cho chuỗi đầu vào, và dùng `strlen()` hoặc `MIN(bound, sizeof(field))` cho `strnlen()`. Luôn kiểm tra build thật ESP-IDF ngay sau test simulator host.

20. **Cô Lập Reader-First (`z_reading_engine`) Và Chỉ Quyết Toán Lúc Rời Trình Đọc `[GLOBAL:uiux]` (`2026-12-05`)**:
   - **RCA:** Ghi NVS/flash định kỳ mỗi 30 giây (`flush_ticket_stats`) hoặc gọi network sync trong khi người dùng đang lật trang đọc sách tạo độ trễ bất thường, hao pin và rủi ro hỏng giao dịch nếu sập nguồn giữa chừng.
   - **Quy chuẩn:** Trong suốt thời gian `ReadingEngine` giữ foreground, chỉ cập nhật bộ đếm RAM (`z_reading_engine_on_tick` / `on_activity`), chặn hoàn toàn HTTP/sync nền (`skipped_reader_active`), chống lùi đồng hồ (`clock_rollback_detected`), và chỉ gọi `z_reading_engine_complete_and_settle()` quyết toán atomically qua `zStore` (snapshot + append journal CRC32) khi rời sách (`free_book`).

21. **Chống Rách Nét Font Nhỏ 4bpp & Ký Tự Thiếu Glyph Trên Canvas E-Ink `[GLOBAL:uiux]` (`2026-12-05`)**:
   - **RCA:** Gọi `ui_font_draw_text_px(..., black_white=true)` ép ngưỡng nhị phân 1-bit làm chữ `11–14 px` bị đứt nét trên chữ đen và nhòe trên nút đảo màu trắng-trên-đen; đồng thời dùng ký tự Unicode trang trí ngoài `builtin.ttf` (`♥`, `♡`, `✓`) hoặc để sót file mẫu CJK trong thẻ nhớ tạo ô vuông tofu (`▯`).
   - **Quy chuẩn:** Dùng `black_white = false` (4bpp 16 mức xám có AA) trong `z_font_service.c`, nâng cỡ token tối thiểu (`CAPTION=13`, `META=15`, `BUTTON=16`, `BODY=17`), đặt `bg = (fg >= 8) ? 0 : 15` cho mọi chữ trắng trên nền đen, và dùng nhãn tiếng Việt / vẽ hình học chuẩn trên canvas thay cho emoji/symbol ngoài font.

22. **Kho Lưu Trữ Chịu Lỗi Mất Điện `zStore` Với Dual-Corrupt Explicit Recovery (`2026-12-05`)**:
   - **RCA:** Lưu state trò chơi/thành tích bằng NVS rời rạc thiếu checksum dễ mất đồng bộ khi người dùng rút thẻ hoặc sụt áp `TCA P13`; nếu tự động reset âm thầm khi hỏng sẽ gây mất Mực/Vật phẩm ngoài ý muốn.
   - **Quy chuẩn:** Dùng cặp `snapshot.bin` (CRC32) + `journal.bin` (bản ghi event kèm CRC32 + `idempotency_key` ring 128 khóa) tại `/flash/.zonhand_ink`. Khởi động nạp snapshot hợp lệ rồi replay journal; tự cắt đuôi journal dở dang (`truncated_tail_bytes`); và nếu cả hai hỏng thì bật cờ `recovery_needed = true` để hiện hộp thoại xác nhận khôi phục trên Home thay vì tự ý xóa ngầm.
