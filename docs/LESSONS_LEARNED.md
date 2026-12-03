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
