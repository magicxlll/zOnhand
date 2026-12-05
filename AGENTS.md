# AGENT DIRECTIVES FOR zOnhand (`zonhand`)

> Thuộc hệ sinh thái **zApp** · Stack: `esp-idf-c` (Firmware ESP32-S31 + macOS SDL2 Host-Sim) · UI: `zen-eink` (`Z_ECOSYSTEM_UIUX_MASTER_SPEC.md`) · Bảo mật: `s1` · Hạ tầng: `ota`  
> Kho tri thức trung tâm: `$HOME/.zapp-brain` (`INDEX_MOC.md`) · Túi tri thức riêng: `05-Apps-Knowledge/zonhand/`

## 1. GIAO THỨC MỞ PHIÊN & DRIFT GUARD (BẮT BUỘC)
> **`Project_memory.md` và `.claude/rules/project-rules.md` là bộ nhớ & luật gốc của dự án.**
1. Khi bắt đầu phiên (hoặc khi người dùng mở phiên bằng `"đọc memory dự án và <yêu cầu>"`):
   - Chạy Drift Guard (`git branch --show-current`, `git status --short`, `git rev-list --left-right --count origin/main...HEAD`).
   - Đọc trọn vẹn `Project_memory.md`, `.claude/rules/project-rules.md` và kiểm tra tài liệu spec liên quan trong `docs/`.
   - Tra cứu chuẩn chung hệ sinh thái qua `zapp-brain` trước khi đọc lan man trong vault.
2. Nếu đang trong pha thiết kế tính năng mới chưa chốt spec, hoàn tất phỏng vấn định hướng và spec trước khi viết code firmware.

## 2. TRUY VẤN TRI THỨC TIẾT KIỆM TOKEN (`zapp-brain` + `graphify`)
- **KHÔNG** đọc tràn lan tài liệu trong `$HOME/.zapp-brain`. Cần tra cứu chuẩn kiến trúc, UI DNA, TTS, audio hay bài học dùng chung hãy chạy:
  ```sh
  zapp-brain query "<từ khóa>" --budget 1500
  ```
- Khi cần xem cụ thể một ghi chú từ kết quả query, chạy `zapp-brain read <slug>`.
- Khi dự án có `graphify-out/graph.json` (hoặc khi đối chiếu với `Z-Truyen`), ưu tiên `graphify query "<câu hỏi>" --budget 1500` trước khi đọc nhiều file thô.

## 3. NGUYÊN TẮC BẤT DI BẤT DỊCH CỦA `zOnhand` (METALIO E-INK 4 PLUS)
1. **Không sửa trực tiếp `vendor/` (`vendor/cloudzao/`, `vendor/dpReader31/`)** khi đang làm simulator host-shim. Khi fork sang nhánh firmware `zOnhand OS`, mọi thay đổi phải giữ khả năng build thật trên ESP-IDF / PlatformIO song song với SDL2 simulator.
2. **Không đoán GPIO / Hardware behavior**: mọi pinout, I2C (TCA9555 `0x20`, FT6336U `0x38`, BQ27220 `0x55`, PCF8563 `0x51`, SC7A20H `0x19/0x18`), I2S audio (`BH1098G` UART AT + `NS4150B` `PA_EN`), phím vật lý (4 nút thật + `P13` shutdown pulse + 3 virtual keys `Y=1600`) phải trích từ source/datasheet đã verify.
3. **Zero-PII & Zero-Secret**: tuyệt đối **CẤM** commit token (`ghp_`, `github_pat_`, `gho_`), `.git-credentials*`, key riêng hay đường dẫn tuyệt đối máy dev vào repo hoặc `zapp-brain`. Token GitHub đặt ở `.git/.git-credentials-local` (`chmod 600`).
4. **Không phá Git hooks hay pipeline build hiện tại** (`sim/dpReader-sim/Makefile`, `sim/run.sh`, `sim/test_phase1.sh`, `launcher/build_app.sh`).
5. **Quy chuẩn Kho Icon E-Ink 4 Nhóm Bắt Buộc (`tools/gen_ui_icons.py`):** Mọi yêu cầu cập nhật icon hoặc thiết kế UI/UX cho firmware **PHẢI** phân loại và dùng đúng nhóm kho icon tương ứng với khu vực UI trên E-Ink:
   - **Lucide Icons** (`lucide/`): Nét thoáng, sắc sảo ở ~297 PPI → **Thanh trạng thái (Status bar: Pin/sạc, Wi-Fi, Bluetooth, Giờ)**.
   - **Phosphor Icons** (`phosphor/`, bản `Fill` & `Duotone` 2 tông xám) → **Thanh điều hướng dưới cùng (Bottom Nav) & Các nút/thành phần lõi Thư viện, Đang đọc, Thành tích**.
   - **Tabler Icons** (`tabler/`) → **Menu cài đặt chi tiết & Bảng dàn trang trình đọc (Font, Lề trang, Đèn nền, Làm mới, Kết nối)**.
   - **Pixelarticons** (`pixelarticons/`, Nearest-Neighbor 1-bit không AA) → **Thông báo nhỏ (Popup, Dialog, Toast, Lock badge) & Giao diện chế độ tiết kiệm pin / Nguồn**.
   Khi thêm/sửa icon luôn chạy `python3 firmware/zonhand-os/tools/gen_ui_icons.py --board all` và kiểm định bằng `python3 firmware/zonhand-os/tools/ui_icon_generator_host_test.py`.
6. **Luật Chuẩn Vàng Build & Flash Máy Thật (`Project_memory.md` §9, bắt buộc từ `v0.0.7+`):**
   - Firmware thật luôn build bằng `ESP-IDF v6.1` (`16 MB DIO @ 80 MHz`, `PROJECT_NAME="Kiikoread_Metalio_S31"`), giữ phân vùng **`256 KiB NVS @ 0xFB0000` + `storage 5,760 KiB @ 0xA10000`**.
   - **Cấm** buffer/struct `> 512 B` trên stack; phải kiểm định `verify_zonhand_release.py`, **RISC-V ELF full-prologue stack audit** (`dpReader.elf`, boot `< 10 KB` / hàm `< 4 KB`), `sim/test_zonhand.sh` và `pack_1click_installer.sh` trước mọi bản phát hành.
   - Web Serial (`web/flasher/`) **bắt buộc mặc định `115,200 baud (Stub)`** (đã kiểm chứng trên Metalio 4.7 Plus: `460,800 baud` lỗi nạp, `115,200 baud` thành công 100%).

## 4. TỰ ĐỘNG ĐỒNG BỘ BÀI HỌC VỀ `zapp-brain` (SAU DEBUG / KẾT THÚC PHIÊN)
- **Sau MỖI lần debug xong, hoàn thành feature hoặc khi kết thúc phiên (BẮT BUỘC):**
  1. Ghi nhận RCA + giải pháp vào `docs/LESSONS_LEARNED.md` theo định dạng đánh số (`N. **Tiêu đề bài học:** ...`).
     - Nếu bài học dùng chung cho nhiều app trong hệ sinh thái Z (UI/UX E-Ink, TTS, Audio, Git, Bảo mật...), gắn nhãn **`[GLOBAL:uiux|audio|git|security]`** ngay trong tiêu đề để tự động thăng hạng về kho chung `04-Lessons-Learned/` của `zapp-brain`.
     - Nếu bài học chỉ đặc thù cho `zOnhand` / Metalio Plus 4.7, **không** gắn tag `[GLOBAL]` để giữ gọn trong `05-Apps-Knowledge/zonhand/zonhand-LESSONS.md`.
  2. Nếu có quyết định kiến trúc / mẫu tham chiếu quan trọng, ghi vào `docs/ARCHITECTURE_DECISIONS.md` dưới tiêu đề `### Case: <Tên case>` (hoặc chạy trực tiếp `zapp-brain learn --app zonhand --case --title "<Tên>" --summary "<Tóm tắt>"`).
  3. Cập nhật `Project_memory.md`.
  4. Chạy đồng bộ về `zapp-brain`:
     ```sh
     bash scripts/sync_to_brain.sh
     ```
     Hoặc ghi nhanh 1 bài học đơn lẻ kèm thăng hạng toàn cục:
     ```sh
     zapp-brain learn --app zonhand --category <security|uiux|audio|git|standard> --promote-global --title "<Tiêu đề>" --summary "<Tóm tắt RCA & cách phòng tránh>"
     ```
- **Cảnh báo Ngữ cảnh Phiên:** Chạm **Ngưỡng Vàng (~120k–150k tokens / ~12–15 lượt dày)** nhắc `/compact`; chạm **Ngưỡng Đỏ (~200k–250k tokens / ~18–20+ lượt)** chốt `Project_memory.md` + `docs/LESSONS_LEARNED.md` + `bash scripts/sync_to_brain.sh` + `git push` rồi đề xuất chuyển phiên sạch.
- **Mã phiên bản Debug tuần tự (`docs/DEBUG_LOG.md`):** Vì firmware chưa phát hành chính thức, **sau MỖI phiên debug/tích hợp (BẮT BUỘC)** tăng mã debug tuần tự bắt đầu từ **`zOnhand v0.0.1`** (`v0.0.2`, `v0.0.3`…), ghi vào `docs/DEBUG_LOG.md` và báo cuối phản hồi (`Debug Build: zOnhand v0.0.N`). Giữ nguyên `PROJECT_NAME = "Kiikoread_Metalio_S31"` để tương thích OTA.
- Cuối phiên có sửa code hoặc tri thức, báo kèm 2 dòng trạng thái:
  - `Git Sync: branch=<nhánh> | HEAD=<sha> | origin=<đã đồng bộ / lệch +N> | dirty=<0 / N file>`
  - `Brain Sync: app=zonhand | harvested=<+N lessons, +M cases, +G global> | brain_HEAD=<sha>`
