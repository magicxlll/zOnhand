# zOnhand — trình máy ảo Metalio E-INK 4.7 Plus

Mô phỏng phần cứng **Metalio E-INK 4 Plus** (ESP32-S31, e-paper 4.7" 684×1216) trên macOS để **test firmware trước khi flash máy thật**, xây trên source firmware gốc [CloudZao/Metalio-E-INK4-Plus](https://github.com/CloudZao/Metalio-E-INK4-Plus.git) (ESP-IDF v6.1, C/C++, LVGL, MIT). Kiến trúc: **SDL2 native + shim ESP-IDF host-sim** — đúng model [crosspoint-simulator](https://github.com/crosspoint-reader/crosspoint-simulator).

## Đọc trước (thứ tự)

1. **`Project_memory.md`** — state ngắn, cập nhật sau mỗi debug (đọc trước hết).
2. **`docs/spec-phase-1.md`** — spec + plan + tasks (T1–T13) + acceptance + blockers. **Nếu là agent tiếp tục dự án: bắt đầu ở đây.**
3. **`.claude/rules/project-rules.md`** — rules bất di bất dịch (không sửa fw, không đoán GPIO, commit+push sau mỗi task).
4. `docs/adr/0001-sdl2-native-sim.md` — quyết định kiến trúc + bằng chứng.
5. `docs/ref/source-scan-2026-10-28.md` — evidence scan 4 nguồn (REA, reader-simulator, CloudZao, RickyOS).

## Layout repo

```
vendor/cloudzao/            # source fw (không sửa)
firmware-reference/         # RickyOS .bin + output REA
sim/                        # (T1+) code simulator: shim ESP-IDF host + SDL2
docs/                       # spec, adr, ref
.claude/skills/             # simulator-build, rickycap-research, firmware-verify
.claude/rules/             # project-rules.md
Project_memory.md           # memory cục bộ (cập nhật liên tục)
```

## Hướng dẫn Khởi Chạy 1-Click trên macOS

### Cách 1: Ứng Dụng Native macOS (Khuyến nghị cho người dùng cuối)
- Mở trực tiếp ứng dụng **`zOnhand.app`** nằm ở thư mục gốc của dự án.
- Giao diện Dark Studio trực quan:
  - **Chọn Profile Firmware**: dpReader31 (Tiếng Việt v1.1.9-vn), CloudZao Metalio (AI Assistant & Checklist), hoặc Custom Firmware.
  - **Kéo & Thả**: Kéo thả trực tiếp file `.bin` (Firmware), `.epub` / `.txt` (Sách), hoặc `.ttf` (Phông chữ) vào cửa sổ launcher để tự động phân tích và nạp vào Thẻ nhớ ảo SD (`storage/`).
  - **Nhấn "🚀 KHỞI CHẠY MÁY ẢO"**: Mở máy ảo ngay lập tức.
  - **Nhấn "📂 Thẻ SD"**: Mở thư mục thẻ nhớ ảo trực tiếp trong Finder.

### Cách 2: Double-click Script Finder
- Click đúp vào file **`Mo_May_Ao.command`** trong Finder để chọn nhanh menu khởi chạy.

### Cách 3: Dòng lệnh Terminal (Dành cho Developer)
```bash
./sim/run.sh         # Khởi chạy máy ảo trực tiếp
./sim/run.sh --test  # Chạy bộ kiểm thử tự động toàn diện (PASS 100%)
```

## Các Phím Tắt Điều Khiển Máy Ảo
- **Phím Chuột**: Chạm trực tiếp vào màn hình hoặc bấm vào các nút vật lý trên thân máy 3D.
- **Nút Cứng Thân Máy**:
  - `P` / `Esc`: Nút Nguồn (Giữ >1.5s mở Menu Nguồn / Sleep).
  - `Up` / `Down` hoặc `K` / `J`: Nút Tăng / Giảm Âm Lượng (Lật trang tới / lui khi đọc sách).
  - `A` / `M`: Nút AI (Giữ >800ms mở AI Voice Q&A).
  - `H` / `Esc` / `B`: Phím Home cảm ứng (Luôn quay về Trang chủ).
  - `[` / `]`: Phím cảm ứng Lật trang Lui / Tới ở cằm dưới.
- **Tính Năng Phần Cứng Mô Phỏng (~85%)**:
  - `F`: Bật / Tắt Đèn nền quang học 2 kênh (Cool Daylight & Warm Amber Candlelight).
  - `G`: Bật / Tắt Mô phỏng vật lý hạt mực điện tử E-Ink (Lưu ảnh vi hạt Ghosting & Chu kỳ làm tươi toàn phần Anti-fade Waveform).
  - `R`: Cảm biến trọng lực SC7A20H (Đổi hướng đọc dọc / ngang).
  - `T`: Bật / Tắt nhãn chú thích phím tắt trực tiếp trên thân máy.
  - Xúc giác âm thanh click cơ học tức thì (<1ms) qua `AudioToolbox`.

## Build / chạy

- Sim: `cd sim/dpReader-sim && make -j4`
- Test: `./sim/run.sh --test`


## Git

Backup: `https://github.com/magicxlll/zOnhand.git` (git HTTPS, token local trong `.git/.git-credentials-local` — không commit). Mỗi task = 1 commit + push.
