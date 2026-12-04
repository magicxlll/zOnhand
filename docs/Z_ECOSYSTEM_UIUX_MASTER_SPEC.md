# 🏛️ Z-ECOSYSTEM UI/UX MASTER SPECIFICATION & BRAND IDENTITY GUIDELINES
## ĐẶC TẢ TIÊU CHUẨN THIẾT KẾ GIAO DIỆN & BẢN SẮC THƯƠNG HIỆU HỆ SINH THÁI ỨNG DỤNG Z
> **Mã văn kiện**: `SPEC-Z-DESIGN-2026-v1.0`  
> **Áp dụng cho**: Toàn bộ các sản phẩm thuộc hệ sinh thái Z (`Z-Truyen`, `zOnhand`, `zFim`, `Z-Hub`, `Z-NoQC`, `Z-tienhiep`...)  
> **Mục đích**: Tài liệu chuẩn mực duy nhất để cung cấp cho các AI Agent (Claude, Gemini, Codex, Antigravity) và lập trình viên khi khởi tạo, thiết kế hoặc tái cấu trúc bất kỳ ứng dụng nào trong hệ sinh thái Z, bảo đảm mọi sản phẩm đều có chung đẳng cấp thẩm mỹ tinh tế, trải nghiệm người dùng cao cấp, vận hành mượt mà và nhận diện thương hiệu nhất quán 100%.

---

## 🧭 MỤC LỤC
1. [Triết Lý Cốt Lõi & Bản Sắc Thương Hiệu (The Z DNA)](#1-triết-lý-cốt-lõi--bản-sắc-thương-hiệu-the-z-dna)
2. [Kiến Trúc Vỏ Kép Bắt Buộc & Chế Độ E-Ink (Mandatory Dual-Shell & E-Ink)](#2-kiến-trúc-vỏ-kép-bắt-buộc--chế-độ-e-ink-mandatory-dual-shell--e-ink)
   - 2.1. Classic Tactile Neo-Brutalism (Hoài Cổ Cơ Học)
   - 2.2. Modern Fluent Zen (Thiền Động Khí Quyển)
   - 2.3. Pure 1-Bit E-Ink (Mực Điện Tử Thuần Khiết)
3. [Hệ Thống Màu Ngữ Nghĩa Đồng Bộ (Semantic Color Tokens)](#3-hệ-thống-màu-ngữ-nghĩa-đồng-bộ-semantic-color-tokens)
4. [Hệ Thống Phân Cấp Typography (Typographic Hierarchy)](#4-hệ-thống-phân-cấp-typography-typographic-hierarchy)
5. [Quy Chuẩn Linh Kiện Giao Diện Chuẩn (Standard UI Components)](#5-quy-chuẩn-linh-kiện-giao-diện-chuẩn-standard-ui-components)
   - 5.1. Top Bar & Navigation Bar
   - 5.2. Thẻ Nội Dung & Phân Tầng Bề Mặt (Cards & Layering)
   - 5.3. Nút Bấm, Zen Pebble & Nút Cạnh Bên Nổi Khối (Buttons & Beveled Edge Keys)
   - 5.4. Hộp Thoại, Bottom Sheet & Side Drawer
   - 5.5. Thanh Tua, Slider & Vùng Điều Khiển Công Thái Học
6. [Công Thái Học, Phản Hồi Xúc Giác & Động Học (Ergonomics & Motion)](#6-công-thái-học-phản-hồi-xúc-giác--động-học-ergonomics--motion)
   - 6.1. Hiệu Ứng Nhấn Phím Tức Thì (Instant Flash Press Feedback)
   - 6.2. Thiết Kế Nổi Khối Phím Cạnh Bên & Loại Bỏ Background Trắng
   - 6.3. Hình Học Khung Viền Thiết Bị (Device Frame & Bezel Geometry)
   - 6.4. Haptic Feedback & Đường Cong Chuyển Động Nước
7. [Tuyên Ngôn Chống Thiết Kế AI Rác (Anti-AI Design Slop Manifesto)](#7-tuyên-ngôn-chống-thiết-kế-ai-rác-anti-ai-design-slop-manifesto)
8. [Bộ Quy Tắc Bắt Buộc Kiểm Soát AI Agent (Strict Enforcement Rules)](#8-bộ-quy-tắc-bắt-buộc-kiểm-soát-ai-agent-strict-enforcement-rules)
9. [Case Study Tiêu Biểu: Kiến Trúc Trang Chủ Home 3 Tầng Zen Fluid (The 3-Tier Home Stages)](#9-case-study-tiêu-biểu-kiến-trúc-trang-chủ-home-3-tầng-zen-fluid-the-3-tier-home-stages)
   - 9.1. Triết Lý Không Gian 3 Khấc Độc Lập (3-Stage Spatial Paradigm)
   - 9.2. Chi Tiết Khấc 1: Tiêu Điểm Bìa Khổng Lồ & Chỉ Số E-Ink Dọc (Grand Hero Stage)
   - 9.3. Chi Tiết Khấc 2: Bộ Sưu Tập Tuyển Chọn Đúng 3 Kệ Chuyên Biệt (Curated Shelves Stage)
   - 9.4. Chi Tiết Khấc 3: Toàn Bộ Kho Thư Viện - Lưới Ngang Vô Cực Gia Tốc (Infinite Accelerated Grid)
   - 9.5. Case Study Điển Hình: Triển Khai Cho App Xem Phim Điện Ảnh (Ví dụ: `zFim`)
   - 9.6. Tổng Hợp Bài Học Kinh Nghiệm Xương Máu Để Tránh Lỗi UI/UX Khi Triển Khai

---

## 1. TRIẾT LÝ CỐT LÕI & BẢN SẮC THƯƠNG HIỆU (THE Z DNA)

### 1.1. Tôn Chỉ Thương Hiệu
Hệ sinh thái ứng dụng **Z** được định hình bởi 3 giá trị bất biến:
- **Tập Trung Sâu (Deep Focus)**: Mọi chi tiết giao diện sinh ra để phục vụ nội dung chính (chữ đọc, thước phim, trang sách, âm thanh). Giao diện luôn lùi lại một bước để nhường trọn vẹn sự chú ý cho trải nghiệm người dùng.
- **Tính Xúc Giác & Chân Thật (Tactility & Authenticity)**: Giao diện kỹ thuật số nhưng phải tạo ra cảm giác vật lý rõ rệt — như chạm vào giấy dó sần mịn, bấm vào phím cơ nảy dứt khoát hay nâng trên tay một viên đá suối êm mát.
- **Thượng Tôn Sự Tĩnh Lặng (Mindful Restraint)**: Không màu mè khoe mẽ, không hiệu ứng hào nhoáng rẻ tiền, không thông báo làm phiền. Mọi chuyển động phải mềm mại như nước hoặc đĩnh đạc như phím cơ học.

### 1.2. Dấu Ấn Thương Hiệu & Bảng Màu Nhận Diện Brand
- **Ký tự biểu tượng**: Chữ cái **`Z`** viết hoa với cấu trúc góc cạnh dứt khoát, thanh thoát và kiên định.
- **Cặp màu Thương Hiệu Độc Tôn**:
  - **Z-Maroon (Đỏ Đô / Mận Chín)**: `#800020` hoặc `#991B1B` — Tượng trưng cho chiều sâu tri thức, sự kiên định, cổ điển và trang trọng.
  - **Z-Amber (Cam Cháy / Hổ Phách)**: `#E65C00` hoặc `#D97706` — Năng lượng ấm áp của ngọn lửa soi sáng trang sách đêm khuya.
- **Quy tắc pháp lý nhãn hiệu**:
  - Tuyệt đối **KHÔNG** sử dụng bất kỳ nhãn hiệu thương mại của bên thứ ba trong giao diện, mã nguồn, logs hay tài liệu (ví dụ: Google Drive, YouTube, Kindle, v.v.).
  - Sử dụng các thuật ngữ bản quyền thuộc hệ Z: `"Kho Nguồn Mở Rộng"`, `"Trạm Phát Z-Hub"`, `"Z-Engine"`, `"MĐS"`, `"Z-Cinema"`.

---

## 2. KIẾN TRÚC VỎ KÉP BẮT BUỘC & CHẾ ĐỘ E-INK (MANDATORY DUAL-SHELL & E-INK)

Mọi ứng dụng trong hệ sinh thái Z **BẮT BUỘC PHẢI HỖ TRỢ ĐỒNG BỘ 100%** hai cơ chế thẩm mỹ chính và một chế độ E-Ink tối ưu phần cứng, cho phép người dùng chuyển đổi 1-chạm mà không cần khởi động lại:

```
┌────────────────────────────────────────────────────────────────────────┐
│                      KIẾN TRÚC GIAO DIỆN HỆ SINH THÁI Z                │
├────────────────────────────────────────────────────────────────────────┤
│ 1. CLASSIC TACTILE NEO-BRUTALISM  │ Nét viền cơ học, bóng cứng, hoài cổ│
│ 2. MODERN FLUENT ZEN             │ Kính mờ, sương mai, chuyển động nước│
│ 3. PURE 1-BIT E-INK              │ Đơn sắc 1-bit, không bóng, chống lưu│
└────────────────────────────────────────────────────────────────────────┘
```

### 2.1. Classic Tactile Neo-Brutalism (Hoài Cổ Cơ Học)
- **Tư tưởng**: Phong cách công nghiệp Thụy Sĩ kết hợp nét thô mộc xúc giác của sách báo in và phím cơ học analog.
- **Đặc trưng thị giác**:
  - Viền đen rắn rỏi: `border: 1.5dp - 2.5dp solid #18181B`.
  - Bóng đổ cứng không làm mờ (Hard Drop Shadows): `BoxShadow(color: #18181B, offset: Offset(3, 3), blurRadius: 0.0)`.
  - Nền giấy ngà vintage: `#F5F2EB` (Light) hoặc `#121214` (Dark).
  - Độ tương phản cực cao, các khối thông tin dứt khoát, typography đậm nét có chân.
- **Hành vi tương tác**: Khi người dùng nhấn nút, nút bấm lún xuống đúng bằng độ lệch bóng `translate(2, 2)` và shadow giảm về `0`, mô phỏng chính xác phím cơ đàn hồi.

### 2.2. Modern Fluent Zen (Thiền Động Khí Quyển)
- **Tư tưởng**: *"Tĩnh lặng như mặt hồ phẳng lặng, Uyển chuyển như dòng nước luân chuyển"*. Mỹ học Á Đông tối giản kết hợp Fluent Design hiện đại.
- **Đặc trưng thị giác**:
  - Không gian thở rộng rãi (*Ma - 間*): Lề màn hình `20 - 24dp`, khoảng cách các khối `16 - 20dp`.
  - Bo góc hữu cơ Squircle mềm mại: `16dp` (Cards), `24dp` (Dialogs/Sheets), `32dp` (Pills/Buttons).
  - Thấu kính khí quyển (Frosted Glass): Lớp nền phủ `BackdropFilter(filter: ImageFilter.blur(sigmaX: 16, sigmaY: 16))`.
  - Viền sương mờ siêu mảnh (Hairline Border): `0.8 - 1.0dp` với `color: Colors.white.withValues(alpha: 0.15)` (Dark) hoặc `Colors.black.withValues(alpha: 0.06)` (Light).
  - Bóng đổ khuếch tán sương mù (Ambient Mist Diffusion): `blurRadius: 16 - 28dp`, `spreadRadius: -2dp`, `color: Colors.black.withValues(alpha: 0.04 - 0.08)`.
  - Khối sỏi thiền (*Zen Pebble*): Các cụm tương tác gom nhóm trong viên sỏi bo tròn tự nhiên.

### 2.3. Pure 1-Bit E-Ink Mode (Mực Điện Tử Thuần Khiết)
- **Tư tưởng**: Tối ưu hóa 100% cho màn hình máy đọc sách e-paper (Kindle, Boox, Kobo, Metalio 4.7, Hisense).
- **Đặc trưng thị giác**:
  - Bảng màu nhị phân tuyệt đối: Nền trắng `#FFFFFF`, chữ đen `#000000`.
  - **Triệt tiêu 100% bóng đổ và hiệu ứng mờ**: Zero BoxShadow, Zero Blur, Zero Gradients (để chống hiện tượng bóng ma - ghosting và tiết kiệm chu kỳ làm tươi vi sai màn hình EPD).
  - Viền đơn sắc 1.0dp: Nhận diện phân cấp bằng viền đôi (Double border) hoặc hoa văn dither 1-bit.
  - Tần số tương tác tĩnh, không sử dụng animation liên tục làm chớp màn hình.

---

## 3. HỆ THỐNG MÀU NGỮ NGHĨA ĐỒNG BỘ (SEMANTIC COLOR TOKENS)

Tuyệt đối **KHÔNG HARDCODE MÃ MÀU** trong UI Widget. Luôn truy xuất qua hệ thống Token ngữ nghĩa (`ModernThemeTokens` hoặc `NeoTheme`):

| Token Ngữ Nghĩa | Modern Zen (Light) | Modern Zen (Dark) | Neo-Brutalist (Light) | Neo-Brutalist (Dark) | E-Ink Mode | Vai Trò & Ứng Dụng |
| :--- | :---: | :---: | :---: | :---: | :---: | :--- |
| **`canvasBackground`** | `#F7F8FA` (Washi) | `#0B0F14` (Deep Night) | `#F5F2EB` (Vintage) | `#121214` (OLED Dark) | `#FFFFFF` | Nền gốc toàn bộ màn hình |
| **`surfaceCard`** | `#FFFFFF` (Mist) | `#151B23` (Slate) | `#FAFAF7` | `#18181B` | `#FFFFFF` | Nền thẻ sách, bài đọc, danh sách |
| **`surfacePebble`** | `#EEF1F5` (Stone) | `#1E2631` (Pebble) | `#EFECE4` | `#222226` | `#FFFFFF` | Nền cụm nút bấm, chip, thanh công cụ |
| **`brandAccent`** | `#2D6A4F` (Bamboo) | `#40916C` (Glow) | `#E65C00` (Ochre) | `#E65C00` (Ochre) | `#000000` | Điểm nhấn thương hiệu, thanh tiến trình |
| **`warmAccent`** | `#C97A3E` (Amber) | `#D97706` (Amber) | `#991B1B` (Maroon) | `#FBBF24` (Gold) | `#000000` | Yêu thích, đánh dấu, nhãn quan trọng |
| **`textPrimary`** | `#191D21` (Tàu đậm) | `#E6EDF3` (Trăng dịu) | `#18181B` (Đen) | `#FAFAFA` (Trắng) | `#000000` | Tiêu đề, tựa sách, nội dung đọc chính |
| **`textSecondary`** | `#58616B` (Mực phai) | `#8B949E` (Sương đêm) | `#52525B` | `#A1A1AA` | `#000000` | Tác giả, mô tả phụ, siêu dữ liệu |
| **`borderDefault`** | `rgba(0,0,0,0.08)` | `rgba(255,255,255,0.12)` | `#18181B` (2.0dp) | `#3F3F46` (2.0dp) | `#000000` (1.0dp) | Viền phân cách các khối giao diện |
| **`shadowAmbient`** | `rgba(0,0,0,0.04)` | `rgba(0,0,0,0.40)` | `#18181B` (Offset 3,3) | `#000000` (Offset 3,3) | `transparent` | Bóng đổ phân tầng |

---

## 4. HỆ THỐNG PHÂN CẤP TYPOGRAPHY (TYPOGRAPHIC HIERARCHY)

Hệ sinh thái Z sử dụng cặp phông chữ có bản quyền mở, hỗ trợ dấu tiếng Việt chuẩn xác 100%:
- **Display & Headline (Tiêu Đề & Điểm Nhấn)**: `Fraunces Serif` (Phông chữ có chân sang trọng, ấm áp, đậm chất văn học).
- **Body & Interface (Nội Dung & Giao Diện)**: `Be Vietnam Pro` (Sans-serif hiện đại, dấu thanh cân đối, độ nét hoàn hảo trên màn hình retina và E-ink).
- **Phông Sách E-Ink Bổ Sung (On-Demand)**: `Bookerly`, `Literata`, `Source Serif 4`.

```
CẤP ĐỘ TYPOGRAPHY CHUẨN TRONG APP Z:
├── Display 1 (28sp, Fraunces Light 300, line-height: 1.25): Tên Tab chính ("Kệ Sách", "Khám Phá", "Z-Cinema")
├── Headline 1 (20sp, Fraunces SemiBold 600, line-height: 1.3): Tựa sách lớn, tên phim, tiêu đề chương
├── Title Medium (15sp, Be Vietnam Pro Medium 500, line-height: 1.35): Tựa thẻ lưới, tiêu đề Dialog/Bottom Sheet
├── Body Regular (13.5sp, Be Vietnam Pro Regular 400, line-height: 1.5): Tác giả, văn bản nội dung, tóm tắt
├── Subtext Small (12sp, Be Vietnam Pro Light 300, line-height: 1.4): Tiến độ đọc, ngày giờ, số tập, thông số kỹ thuật
└── Badge Micro (10.5sp, Be Vietnam Pro Bold 700, letter-spacing: 0.5): Huy hiệu [EPUB], [PDF], [4K ULTRA HD], [CBZ]
```

---

## 5. QUY CHUẨN LINH KIỆN GIAO DIỆN CHUẨN (STANDARD UI COMPONENTS)

### 5.1. Top Bar & Navigation Bar
- **Top Bar (Thanh Tiêu Đề)**:
  - Chiều cao chuẩn: `56dp - 64dp`.
  - Hiệu ứng: Kính mờ trôi nổi (*Sticky Floating Frosted Header*), tích hợp logo chữ Z đặc trưng và tiêu đề Fraunces trang nhã.
  - Bên phải là cụm phím tắt dạng sỏi (*Zen Pebble Cluster*): Tìm kiếm, Bộ lọc, Cài đặt, Chuyển giao diện.
- **Floating Navigation Bar (Thanh Điều Hướng Đáy Nổi)**:
  - Thiết kế dạng viên thuốc bay lơ lửng (*Floating Island Pill*), cách đáy màn hình `16 - 20dp`.
  - Góc bo tròn tuyệt đối (`BorderRadius.circular(32)`).
  - Nút chuyển tab tích hợp hiệu ứng trượt mượt mà (*Sliding Active Bubble*) và haptic rung nhẹ khi đổi tab.

### 5.2. Thẻ Nội Dung & Phân Tầng Bề Mặt (Cards & Layering)
- **Tỉ lệ & Khung hình**:
  - Thẻ sách/truyện: Tỉ lệ chuẩn `2:3` (bìa sách) hoặc `16:9` (thẻ video/media).
  - Bo góc bìa: `10dp - 12dp`.
  - Bìa sách có lớp viền ánh sáng nhẹ `0.8dp` ở mép trái giả lập gáy sách dập nổi.
- **Cấu trúc phân tầng (Organic Double-Bezel)**:
  - Lớp vỏ ngoài (Outer Card): Chứa nền và đổ bóng khuếch tán.
  - Lớp lõi bên trong (Inner Core): Đặt ảnh, chữ và thanh tiến độ với khoảng lề thở `12 - 16dp`.

### 5.3. Nút Bấm, Zen Pebble & Nút Cạnh Bên Nổi Khối (Buttons & Beveled Edge Keys)
- **Primary Action Button (Nút Chính)**:
  - Bo góc `BorderRadius.circular(24)` (Zen) hoặc `BorderRadius.circular(8)` với viền 2px và bóng cứng (Brutalist).
  - Chiều cao chuẩn: `48dp` (đảm bảo touch target tối thiểu).
- **Zen Pebble Button (Nút Viên Sỏi)**:
  - Kích thước `40x40dp` hoặc `44x44dp` hình tròn, chứa icon vector nét mảnh `1.6 - 1.8dp`.
  - Sử dụng cho các nút phụ: Quay lại, Đóng, Thêm vào giỏ, Yêu thích, Chia sẻ.
- **Nút Cạnh Bên Nổi Khối (Beveled Edge Keys)**:
  - Áp dụng cho các nút lật trang, nút điều chỉnh phần cứng hoặc thanh điều khiển giả lập bên hông (như trong `zOnhand` hoặc thanh cuộn nhanh).
  - **Quy tắc tuyệt đối**: **LOẠI BỎ HOÀN TOÀN BACKGROUND TRẮNG ĐỒNG MÀU NỀN**. Nút cạnh bên phải có màu xám trung tính (Kim loại mờ hoặc nhựa E-ink cao cấp), có hiệu ứng vát mép nổi khối (*Beveled Chamfering*):
    - Cạnh trên và mép trái: Đổ viền sáng nhẹ (`rgba(255,255,255,0.4)`).
    - Cạnh dưới và mép phải: Đổ viền tối đậm (`rgba(0,0,0,0.25)`).
    - Nhờ đó khối phím tách hẳn ra khỏi vỏ máy, nhìn rõ hình khối xúc giác 3D.

### 5.4. Hộp Thoại, Bottom Sheet & Side Drawer
- **Modal Bottom Sheet (Bảng Trượt Đáy)**:
  - Bo tròn 2 góc trên lớn: `28dp`.
  - Thanh kéo điều hướng (*Grabber Handle*): Hình viên thuốc `36 x 4dp`, bo tròn hai đầu, màu xám sỏi nhẹ.
  - Nền mờ kính sương với độ mờ 85-92% để không che lấp hoàn toàn ngữ cảnh phía sau.
- **Side Drawer (Ngăn Kéo Phụ / Danh Sách Tập)**:
  - Trượt từ cạnh phải ra với đường cong `zenFluidCurve`.
  - Hiển thị danh sách tập được sắp xếp tự nhiên (*Natural Sort 1..16*), có hiệu ứng Equalizer chuyển động tại tập đang phát.

### 5.5. Thanh Tua, Slider & Vùng Điều Khiển Công Thái Học
- **Thanh Tua Scrubber Kép (Cinema Dual Scrubber)**:
  - Vạch nền mờ `3.0dp`, vạch đã tải đệm (buffered) mờ 40%, vạch tiến độ chính phủ màu accent rực rỡ.
  - Con trỏ tua (*Thumb*): Khi ngón tay chạm vào sẽ phóng to nhẹ từ `12dp` lên `18dp` kèm thời gian xem trước nổi phía trên ngón tay.
- **Vùng Điều Khiển Cảm Ứng Toàn Bề Mặt**:
  - Vuốt nửa trái màn hình: Điều chỉnh độ sáng màn hình kèm cột sóng hiển thị dạng viên thuốc mờ.
  - Vuốt nửa phải màn hình: Điều chỉnh âm lượng.
  - Vuốt ngang giữa màn hình: Tua nhanh thời gian (Seek scrubbing).
  - Chạm đúp nửa trái / nửa phải: Tua lùi / tua tiến 10 giây kèm hiệu ứng gợn sóng vòng tròn (*Ripple feedback*).

---

## 6. CÔNG THÁI HỌC, PHẢN HỒI XÚC GIÁC & ĐỘNG HỌC (ERGONOMICS & MOTION)

### 6.1. Hiệu Ứng Nhấn Phím Tức Thì (Instant Flash Press Feedback)
- **Vấn đề cần tránh**: Hiệu ứng chuyển động quá rườm rà, nhấp nháy nhiều lần hoặc trễ nải khiến người dùng cảm giác ứng dụng bị đơ giật.
- **Chuẩn mực của hệ Z**:
  - **Cơ chế**: Khi ngón tay vừa chạm vào nút bấm (`onTapDown`), phím bấm **SÁNG BỪNG LÊN NGAY TỨC THÌ (FLASH HIGHLIGHT)** trong khoảng `80ms - 120ms` bằng cách tăng nhẹ độ sáng nền hoặc viền (ví dụ: chuyển từ độ mờ 15% lên 45% hoặc bừng sáng viền `zenBamboo`), đồng thời bề mặt lún nhẹ (`scale: 0.97`).
  - Khi nhả tay (`onTapUp` hoặc `onTapCancel`): Phím tự động mờ êm trở về trạng thái bình thường trong `150ms`.
  - Người dùng cảm nhận được ngay lập tức phản hồi thị giác dứt khoát, súc tích và chính xác.

### 6.2. Thiết Kế Nổi Khối Phím Cạnh Bên & Loại Bỏ Background Trắng
- Khi dựng các linh kiện phím bấm gắn ở cạnh bên (như nút lật trang, nút bấm thanh trượt bên hông):
  - Tuyệt đối không để background màu trắng phẳng lì trùng với màu nền giấy hoặc nền màn hình, vì sẽ làm phím bị "chìm lỉm" vào trang sách.
  - Sử dụng bảng màu khối vật lý:
    - *Zen Light*: Nền phím màu xám đá `#DDE2EB`, viền đen mờ `0.8dp`, bóng đổ `Offset(2, 2)`.
    - *Zen Dark*: Nền phím màu than chì `#28303C`, viền phản quang `0.8dp`.
    - *Neo-Brutalist*: Nền phím màu cam cháy `#E65C00` hoặc đen tuyền `#18181B` với viền đen dày 2.0dp và bóng cơ học dứt khoát.

### 6.3. Hình Học Khung Viền Thiết Bị (Device Frame & Bezel Geometry)
- Khi vẽ các khung viền giả lập thiết bị (Simulator Frame) hoặc đường viền màn hình (Screen Bezel):
  - **Sửa triệt để lỗi góc bo bị ngược (Inverted Radius Bug)**:
    - Cạnh trên (Top Frame) và cạnh dưới (Bottom Frame) phải tuân thủ nguyên tắc đường cong đồng trục lồi ra ngoài (*Convex Outward Curve*).
    - Cấm tuyệt đối việc sử dụng bán kính âm hoặc các hàm bo cong ngược khiến phần đầu cạnh trên/dưới bị uốn lõm vào trong gây biến dạng khung viền.
    - Bán kính góc bo ngoài luôn phải lớn hơn bán kính màn hình bên trong theo công thức:
      $$\text{Radius}_{\text{outer}} = \text{Radius}_{\text{inner}} + \text{Padding}_{\text{bezel}}$$
      *(Ví dụ: Màn hình bo 16dp, viền dày 8dp thì khung ngoài phải bo 24dp để đảm bảo các góc bo song song tuyệt đối, không bị méo lệch).*

### 6.4. Haptic Feedback & Đường Cong Chuyển Động Nước
- **Tích hợp Haptic cấp độ hệ thống**:
  - `HapticFeedback.selectionClick()`: Khi lướt qua các tập, di chuyển thanh tua hoặc cuộn danh mục.
  - `HapticFeedback.lightImpact()`: Khi chạm nút phát/dừng, mở menu, chọn bộ lọc.
  - `HapticFeedback.mediumImpact()`: Khi vào chế độ PiP, phóng to toàn màn hình, chuyển vỏ giao diện.
- **Đường cong chuyển động dòng nước**:
  ```dart
  // Mềm mại, trôi nhẹ ở đuôi như dòng nước êm đềm
  static const Curve zenFluidCurve = Cubic(0.2, 0.9, 0.3, 1.0);

  // Đàn hồi hữu cơ như giọt nước rơi xuống mặt lá sen
  static const Curve zenSpringCurve = Cubic(0.175, 0.885, 0.32, 1.275);
  ```

---

## 7. TUYÊN NGÔN CHỐNG THIẾT KẾ AI RÁC (ANTI-AI DESIGN SLOP MANIFESTO)

Các mô hình AI mặc định thường sinh ra những thiết kế giao diện generic, rẻ tiền, thiếu bản sắc. Mọi AI Agent tham gia phát triển hệ sinh thái Z **PHẢI TUÂN THỦ NGHIÊM NGẶT CÁC ĐIỀU CẤM SAU**:

| Điều Cấm Kỵ (AI Design Slop) | Hậu Quả Xấu | Chuẩn Mực Bắt Buộc Của Hệ Sinh Thái Z |
| :--- | :--- | :--- |
| **Cấm màu Neon chói gắt** | Gây nhức mắt, phá vỡ trải nghiệm đọc sách thư giãn | Chỉ dùng màu hữu cơ lấy cảm hứng từ tự nhiên: giấy dó, sương mai, đá suối, tre non, mực tàu. |
| **Cấm bóng mờ đen xì bẩn thỉu** | Tạo cảm giác web rẻ tiền thập niên 2010 | Chỉ dùng bóng đổ khuếch tán đa tầng biên độ rộng (`blurRadius: 16-28dp`) với độ trong suốt cực loãng (`alpha: 0.04-0.08`). |
| **Cấm góc nhọn 90 độ vô hồn** | Tạo cảm giác thô cứng, đâm vào mắt | Mọi card, dialog, button đều phải bo góc squircle hữu cơ (`12dp - 28dp`). |
| **Cấm phím bấm phẳng lì không khối** | Mất đi cảm giác xúc giác, bấm không sướng tay | Phải có hiệu ứng nổi khối (Beveled edge), bóng xúc giác hoặc phản hồi sáng phím tức thời khi chạm. |
| **Cấm trộn lẫn phong cách icon** | UI bị lộn xộn, thiếu chuyên nghiệp | 100% icon đồng nhất một ngôn ngữ: nét vẽ mảnh `1.6 - 1.8dp`, bọc trong viên sỏi *Zen Pebble*. |
| **Cấm chữ dài dòng trên nút hành động** | Làm chật chội giao diện, thô kệch | Tối giản nhãn nút; các nút thoát, đóng, hủy chỉ cần Icon X tinh tế đặt trong khối tròn sỏi thanh lịch. |

---

## 8. BỘ QUY TẮC BẮT BUỘC KIỂM SOÁT AI AGENT (STRICT ENFORCEMENT RULES)

Mỗi khi một AI Agent được giao nhiệm vụ viết mã nguồn hoặc xây dựng màn hình mới cho bất kỳ ứng dụng Z nào, Agent đó **BẮT BUỘC PHẢI THỰC THI 6 QUY TẮC SAU**:

1. **Quy Tắc 1: Kiểm Tra Cờ Dual-Shell (`isModern`)**:
   Mọi widget giao diện sinh ra đều phải có nhánh xử lý song song:
   ```dart
   final isModern = ref.watch(isModernShellProvider);
   // if (isModern) -> Render Zen Fluid (Pebble, Glass, Soft Shadow)
   // else          -> Render Neo-Brutalist (2px border, hard shadow Offset(3,3))
   ```
2. **Quy Tắc 2: Touch Target Không Dưới 44x44dp**:
   Mọi vùng chạm của người dùng phải được bọc trong `Container` hoặc `IconButton` có `minWidth: 44.0, minHeight: 44.0` để không bao giờ bị bấm trượt trên màn hình cảm ứng di động.
3. **Quy Tắc 3: Phản Hồi Xúc Giác & Thị Giác Tức Thì (Instant Feedback)**:
   Mọi sự kiện `onTapDown` hoặc `onPressed` phải kích hoạt `HapticFeedback` và hiệu ứng sáng phím tức thời (Flash highlight), tuyệt đối không để người dùng bấm mà không có phản hồi trong 100ms đầu tiên.
4. **Quy Tắc 4: Không Phụ Thuộc Font Mạng Khi Runtime**:
   Phải sử dụng các bộ font nhúng sẵn trong ứng dụng (`Fraunces`, `Be Vietnam Pro`, `Bookerly`). Nếu cần nạp font bổ sung, phải có cơ chế bộ đệm ngoại tuyến (Offline Disk Cache) để người dùng đọc sách trong rừng hay trên máy bay không bao giờ bị vỡ phông chữ.
5. **Quy Tắc 5: Tối Ưu Hóa Bộ Nhớ & Streaming (Anti-OOM)**:
   Đối với các tác vụ đa phương tiện (Video, Audio, Sách scan dung lượng lớn): Bắt buộc dùng kiến trúc trực tiếp Fast-Path (direct CDN stream kèm Range headers), không nhồi dữ liệu khổng lồ qua TCP Socket Isolate Dart gây đứng hình và văng app.
6. **Quy Tắc 6: Kiểm Thử Tự Động Trước Khi Bàn Giao**:
   Mọi thành phần UI và logic mới tạo ra phải đi kèm ít nhất 1 bài kiểm thử tự động (Unit test / Widget test), bảo đảm `flutter test` và `flutter analyze` luôn đạt **100% XANH, 0 WARNING**.

---

## 9. CASE STUDY TIÊU BIỂU: KIẾN TRÚC TRANG CHỦ HOME 3 TẦNG ZEN FLUID (THE 3-TIER HOME STAGES)

> **Cờ Tham Chiếu Mẫu (Reference Flag)**: Đây là kiến trúc mẫu mực (Gold Standard) được kiểm chứng qua hàng triệu lượt tương tác tại `Z-Truyen`. Khi xây dựng màn hình Home cho bất kỳ ứng dụng nào trong hệ sinh thái Z (đặc biệt là các app giải trí, phim ảnh như `zFim`, trình đọc báo, hay kho tư liệu), AI Agent **BẮT BUỘC ĐỌC VÀ TUÂN THỦ 100%** cấu trúc không gian 3 khấc dưới đây.

### 9.1. Triết Lý Không Gian 3 Khấc Độc Lập (3-Stage Spatial Paradigm)

Trong khi các ứng dụng thông thường trên thị trường lạm dụng kiểu cuộn dọc vô tận dài lê thê (*Infinite Vertical Scrolling Slop*) khiến người dùng bị ngợp thông tin và phân tán tâm trí, Zen Fluid chia không gian màn hình chính thành **ĐÚNG 3 KHẤC MÀN HÌNH NGUYÊN VẸN (3 Full-Screen Stages)**:

```
┌────────────────────────────────────────────────────────────────────────┐
│          KIẾN TRÚC 3 KHẤC KHÔNG GIAN HOME ZEN FLUID ĐỘC QUYỀN          │
├────────────────────────────────────────────────────────────────────────┤
│ [KHẤC 1] GRAND HERO STAGE        │ Tiêu điểm bìa to 70% + Thống kê dọc │
│          ▲                       │ (Vuốt ngang đổi tác phẩm gần nhất)  │
│          │ Cử chỉ vuốt dọc Snap  │                                     │
│          ▼ (Ngưỡng nhạy 18%)     │                                     │
│ [KHẤC 2] CURATED SHELVES STAGE   │ Đúng 3 kệ chia đều 100% chiều cao   │
│          ▲                       │ (Mỗi kệ vuốt ngang lướt độc lập)    │
│          │ Cử chỉ vuốt dọc Snap  │                                     │
│          ▼ (Kèm Haptic Click)    │                                     │
│ [KHẤC 3] INFINITE ACCELERATED    │ Toàn bộ thư viện dạng lưới ngang    │
│          GRID STAGE              │ (Gia tốc vút bay vèo vèo + Lọc sâu) │
└────────────────────────────────────────────────────────────────────────┘
```

- **Cơ chế chuyển tầng Snapping Siêu Mượt**:
  - Chuyển động giữa 3 khấc bằng `PageView.builder` hướng dọc (`scrollDirection: Axis.vertical`).
  - Sử dụng bộ vật lý cuộn tuỳ biến `ZenStagePageScrollPhysics`: Thiết lập ngưỡng chuyển trang nhạy ở mức **18% - 22%** quãng đường vuốt (thay vì 50% thô cứng của Flutter mặc định), kết hợp với `HapticFeedback.selectionClick()` ngay khi chạm ngưỡng chuyển.
  - Hiển thị thanh dẫn đường khấc đứng (*Vertical Stage Rail / Segmented Dots*) trôi nổi siêu mờ ở mép phải màn hình, chỉ sáng lên khi người dùng chuyển tầng và tự động mờ ẩn sau 1.2 giây để trả lại không gian tĩnh lặng.
- **Nguyên Tắc Bất Di Bất Dịch Về Phương Hướng Chuyển Động**:
  - **Phương Dọc (Vertical)**: DUY NHẤT dành riêng cho việc nhảy khấc giữa 3 tầng.
  - **Phương Ngang (Horizontal)**: 100% chuyển động duyệt nội dung bên trong từng tầng.
  - **TUYỆT ĐỐI CẤM** lồng bất kỳ danh sách cuộn dọc nào bên trong các tầng.

---

### 9.2. Chi Tiết Khấc 1: Tiêu Điểm Bìa Khổng Lồ & Chỉ Số E-Ink Dọc (Grand Hero Stage)

- **Mục tiêu**: Đưa tác phẩm đang đọc/xem dở nhất vào ngay tầm mắt với vẻ đẹp thị giác choáng ngợp và hành động 1-chạm tiếp tục.
- **Cấu trúc bố cục Vàng**:
  - **Vùng Khung Cố Định (Fixed Anchor)**: Tựa đề tác phẩm (`Fraunces Serif 22sp`), Tên tác giả / Đạo diễn, Huy hiệu định dạng (`[EPUB]`, `[4K UHD]`, `[HDR]`) và Cụm phím hành động chính (`ĐỌC TIẾP` / `XEM TIẾP` màu Amber + `AUDIO / TRAILER` Zen Pebble) được **CỐ ĐỊNH VỮNG CHÃI**.
  - **Vùng Trượt Ngang (Horizontal PageView)**: Khi người dùng vuốt ngang, CHỈ CÓ Bìa tác phẩm và Cột thống kê bên cạnh lướt chuyển mượt mà giữa top 10 tác phẩm gần nhất.
  - **Tỉ lệ phân bổ 70 / 30**:
    - **Bìa tác phẩm (~70% bề rộng)**: Phóng lớn ấn tượng, bo góc `16dp`, bóng đổ khuếch tán `spatialHeroShadow`, tích hợp hiệu ứng bồng bềnh thở nhẹ (*Zen Floating Animation 3800ms*).
    - **Cột Thống Kê E-Ink Dọc (~30% bề rộng)**: Tinh giản tuyệt đối theo phong cách máy đọc sách cao cấp:
      + Con số tiến độ khổng lồ ở đỉnh cột (ví dụ `78%` hoặc `01:45`).
      + Đường chỉ phân cách sợi tóc (*Hairline Divider 0.8dp*).
      + Các cặp giá trị tối giản: Giá trị to đậm ở trên, nhãn mô tả nhỏ ở dưới (ví dụ: `142` / `Trang đã đọc`, `12` / `Chương còn lại`).
      + **Cấm**: Không dùng các khối hộp hình chữ nhật hay card bo góc cồng kềnh bọc từng con số gây rối mắt.

---

### 9.3. Chi Tiết Khấc 2: Bộ Sưu Tập Tuyển Chọn Đúng 3 Kệ Chuyên Biệt (Curated Shelves Stage)

- **Mục tiêu**: Phân loại theo chủ đề/thể loại yêu thích nhưng giữ kỷ luật thị giác, không làm loãng giao diện.
- **Quy tắc Bất Biến "Rule of 3"**:
  - Màn hình khấc 2 **CHIA ĐỀU VỪA VẶN 100% CHIỀU CAO KHẢ DỤNG CHO ĐÚNG 3 KỆ TRƯNG BÀY** (mỗi kệ chiếm ~33% chiều cao).
  - Không cuộn dọc! Người dùng muốn xem tiếp các mục trong kệ thì vuốt ngang thanh kệ đó.
  - Mỗi hàng kệ hoạt động hoàn toàn độc lập với vật lý đàn hồi `BouncingScrollPhysics`.
- **Thành phần mỗi kệ**:
  - *Shelf Header*: Tên kệ (`Fraunces 16sp`), Huy hiệu đếm số lượng hình viên sỏi nhỏ (`12 mục`), nút xem thêm/quản lý.
  - *Shelf Row*: Dãy thẻ tác phẩm cuộn ngang, khoảng cách lề `12dp`.
- **Quyền Tự Quyết Của Người Dùng (Customizable 3 Shelves)**:
  - Có nút viên sỏi *"Quản Lý 3 Kệ Trưng Bày"* cho phép người dùng mở Dialog đánh dấu chọn 3 kệ nào trong thư viện được quyền xuất hiện ở tầng này.

---

### 9.4. Chi Tiết Khấc 3: Toàn Bộ Kho Thư Viện - Lưới Ngang Vô Cực Gia Tốc (Infinite Accelerated Grid)

- **Mục tiêu**: Truy cập toàn bộ kho nội dung khổng lồ (hàng nghìn cuốn sách hoặc bộ phim) trong một không gian duy nhất mà không cần tải trang lắt nhắt.
- **Bố cục Ma Trận Ngang**:
  - Toàn bộ nội dung hiển thị dạng lưới ngang 2 hàng (bìa lớn chi tiết) hoặc 3 hàng (bìa gọn mật độ cao).
  - Người dùng chuyển đổi giữa 2 hàng / 3 hàng bằng 1 nút bấm Zen Pebble tức thì.
- **Vật Lý Lướt Gia Tốc Siêu Bay (`ZenFluidAcceleratedFlingPhysics`)**:
  - Đột phá UX: Giải quyết triệt để sự ì ạch của cuộn ngang mặc định khi danh sách có hàng trăm mục.
  ```dart
  class ZenFluidAcceleratedFlingPhysics extends BouncingScrollPhysics {
    const ZenFluidAcceleratedFlingPhysics({super.parent});
    @override
    double get minFlingVelocity => 35.0; // Bắt cử chỉ vuốt cực nhạy
    @override
    double get maxFlingVelocity => 28000.0; // Trần vận tốc siêu tốc
    @override
    double carriedMomentum(double v) => v.sign * math.min(0.0012 * v.abs() * v.abs(), 7000.0);
    @override
    Simulation? createBallisticSimulation(ScrollMetrics position, double velocity) {
      return super.createBallisticSimulation(position, velocity * 1.45); // Bơm 1.45x xung lượng quán tính
    }
  }
  ```
  - Kết quả: Khi người dùng phẩy tay nhẹ thì lướt từng bìa; khi vút mạnh thì danh mục "bay vèo vèo" lướt qua hàng trăm tác phẩm êm ru không giật khựng.
- **Bộ Lọc Đa Chiều Nhanh (Pill Filter Bar)**: Dãy viên sỏi lọc nhanh: Tất cả, Định dạng, Đám mây, Thẻ tag cá nhân, Trạng thái.

---

### 9.5. Case Study Điển Hình: Triển Khai Cho App Xem Phim Điện Ảnh (Ví dụ: `zFim`)

Khi khởi tạo một ứng dụng chuyên về xem phim, truyền hình trực tuyến hoặc rạp chiếu số (`zFim`), Agent chỉ cần ánh xạ trực tiếp mô hình 3 khấc theo bảng tiêu chuẩn sau:

| Không Gian Home | Ánh Xạ Trong App Đọc Sách (`Z-Truyen`) | Ánh Xạ Trong App Xem Phim (`zFim`) | Hành Vi Cử Chỉ & Tương Tác |
| :--- | :--- | :--- | :--- |
| **KHẤC 1 (Grand Hero)** | Bìa sách 2:3 to 70%, cột đọc dở, nút "Đọc Tiếp", "Nghe Audio". | Poster phim điện ảnh 16:9 hoặc 2:3 sắc nét, cột thống kê: Thời lượng xem (`01:24:10 / 02:15:00`), Độ phân giải (`4K HDR 60fps`), Tập tiếp theo (`Tập 8/16`), Nút "XEM TIẾP" (Amber) + "TRAILER / TẬP" (Pebble). | Vuốt ngang trượt giữa 10 phim đang xem dở nhất. Tựa phim, đạo diễn, nút phát cố định vững chãi. |
| **KHẤC 2 (Curated Shelves)** | Đúng 3 kệ: Sách đang đọc, Manga/Comic, Kệ Yêu thích. | Đúng 3 kệ phim tuyển chọn:<br>1. Phim Chiếu Rạp Bom Tấn Mới Nhất<br>2. Phim Bộ Đang Theo Dõi (kèm vạch đỏ tiến độ)<br>3. Tuyển Tập Vũ Trụ Điện Ảnh (Marvel, Ghibli, Christopher Nolan). | 3 kệ chia đều 100% chiều cao màn hình. Mỗi hàng phim vuốt ngang độc lập. Có nút cấu hình đổi 3 kệ. |
| **KHẤC 3 (Universal Grid)** | Lưới toàn bộ sách 2 hoặc 3 hàng, cuộn ngang có gia tốc. | Toàn bộ kho phim rạp & series dạng ma trận poster 2 hàng (khung lớn kèm tóm tắt) hoặc 3 hàng (poster nhỏ tinh gọn), lướt gia tốc siêu mượt. | Bộ lọc thể loại: Bom Tấn, Hoạt Hình, Hành Động, 4K Remux, Nguồn Stream (CDN / Drive / P2P). |

---

### 9.6. Tổng Hợp Bài Học Kinh Nghiệm Xương Máu Để Tránh Lỗi UI/UX Khi Triển Khai

Trong quá trình tối ưu hóa giao diện 3 khấc tại `Z-Truyen`, đội ngũ kỹ sư đã ghi nhận 6 bài học kinh nghiệm sinh tử. Bất kỳ Agent nào khi code màn hình Home 3 tầng **BẮT BUỘC PHẢI THUỘC LÒNG ĐỂ KHÔNG TÁI PHẠM**:

> [!CAUTION]
> **BÀI HỌC 1: Bẫy Cuộn Dọc Lồng Trong Cuộn Dọc (Nested Vertical Scroll Trap)**
> - **Triệu chứng lỗi**: Người lập trình đặt `SingleChildScrollView` hoặc `ListView(scrollDirection: Axis.vertical)` bên trong Khấc 2 hoặc Khấc 3. Khi người dùng đặt ngón tay vuốt dọc, cử chỉ bị bắt bởi danh sách con, màn hình bị kẹt cứng, không thể snap chuyển giữa các tầng.
> - **Giải pháp bắt buộc**: Tuyệt đối **KHÔNG CÓ BẤT KỲ CỬ CHỈ CUỘN DỌC NÀO** bên trong nội dung của từng khấc. Mọi danh sách bên trong 3 khấc đều là cuộn ngang (`Axis.horizontal`). Trục dọc thuộc quyền kiểm soát duy nhất của `PageView` tầng cha.

> [!IMPORTANT]
> **BÀI HỌC 2: Mất Trạng Thái Cuộn Khi Nhảy Tầng (Scroll Position Reset Bug)**
> - **Triệu chứng lỗi**: Người dùng ở Khấc 3 lướt ngang đến bộ phim thứ 50, vuốt lên Khấc 1 để xem thông tin, sau đó vuốt trở lại Khấc 3 thì danh sách bị reset về phim số 1.
> - **Giải pháp bắt buộc**:
>   1. Bắt buộc gán `PageStorageKey` riêng biệt và bất biến cho từng khấc: `PageStorageKey('stage_hero')`, `PageStorageKey('stage_shelves')`, `PageStorageKey('stage_grid')`.
>   2. Bọc nội dung mỗi stage trong widget có mixin `AutomaticKeepAliveClientMixin` hoặc widget bounded keep-alive (`_ZenBoundedStageKeepAlive`) với `wantKeepAlive => true` để Flutter không hủy `Element` và `ScrollController` khi trượt ra khỏi viewport.

> [!TIP]
> **BÀI HỌC 3: Căn Chỉnh Độ Nhạy Khi Chuyển Khấc (Snapping Friction & Threshold)**
> - **Triệu chứng lỗi**: `PageScrollPhysics` mặc định của Flutter bắt buộc ngón tay phải kéo qua 50% chiều cao màn hình mới chịu lật trang. Điều này khiến thao tác chuyển tầng trên điện thoại màn hình dài trở nên cực kỳ nặng nhọc và mỏi tay.
> - **Giải pháp bắt buộc**: Sử dụng `ZenStagePageScrollPhysics` tuỳ biến với ngưỡng kích hoạt ở mức **18% - 22%** chiều cao màn hình (`tolerance` nhạy), kết hợp kích hoạt tức thì `HapticFeedback.selectionClick()` ngay khi chạm ngưỡng để tạo cảm giác xúc giác cơ học như xoay bánh răng khấc analog.

> [!WARNING]
> **BÀI HỌC 4: Tràn Màn Hình Khi Xoay Ngang Hoặc Màn Hình Ngắn (RenderFlex Overflow)**
> - **Triệu chứng lỗi**: Cố định chiều cao các kệ ở Khấc 2 bằng số cứng (ví dụ `height: 220.0 * 3 = 660dp`). Khi chạy trên các điện thoại nhỏ, màn hình gập hoặc khi xoay ngang, màn hình lập tức bị lỗi vạch vàng đen "RenderFlex overflowed by 140 pixels".
> - **Giải pháp bắt buộc**: Bọc Khấc 2 trong `LayoutBuilder`. Đo đạc `constraints.maxHeight` thực tế:
>   - Nếu `maxHeight < 550dp` (màn hình thấp hoặc xoay ngang): Tự động co về 2 kệ trưng bày, hoặc tính toán chiều cao thẻ bìa linh hoạt theo công thức `cardHeight = (constraints.maxHeight - totalPadding) / 3`.

> [!TIP]
> **BÀI HỌC 5: Cháy Bộ Nhớ Đệm Ảnh Khi Lướt Gia Tốc Nhanh (Image Cache Thrashing & OOM)**
> - **Triệu chứng lỗi**: Ở Khấc 3, khi người dùng vút mạnh với gia tốc cao, hàng trăm ảnh bìa chất lượng cao cùng ùa vào bộ nhớ giải mã một lúc, gây drop FPS từ 120Hz xuống 25Hz và nguy cơ tràn RAM (Out-Of-Memory crash).
> - **Giải pháp bắt buộc**:
>   1. Toàn bộ ảnh thumbnail chỉ tải phiên bản nén với kích thước giới hạn giải mã: `ResizeImage(..., width: 320, height: 480)`.
>   2. Trong Flutter, luôn chỉ định `cacheWidth: 320` và `cacheHeight: 480` trên `Image.network` hoặc `ZCoverImage`.
>   3. Hủy bỏ tác vụ giải mã ảnh ngay khi thẻ trôi ra khỏi màn hình khả dụng bằng cơ chế ảo hóa `ListView.builder` / `GridView.builder`.

> [!NOTE]
> **BÀI HỌC 6: Tương Thích Hoàn Hảo Với Màn Hình Máy Đọc Sách E-Ink**
> - **Triệu chứng lỗi**: Hiệu ứng bồng bềnh thở nhẹ (*Floating Animation*) ở Khấc 1 chạy liên tục với chu kỳ 3.8 giây khiến màn hình E-ink (Kindle, Boox, Metalio) liên tục chớp nháy và tốn pin dữ dội.
> - **Giải pháp bắt buộc**: Kiểm tra cờ `modernTokens.isEink`. Nếu đang ở chế độ E-Ink, lập tức dừng toàn bộ các Animation vô tận (`_floatController.stop()`), hiển thị trạng thái tĩnh và tắt hoàn toàn các bóng đổ mờ sương.

---

> **Lời kết**: Bản đặc tả này là bộ luật tối cao định hình linh hồn và đẳng cấp của Hệ sinh thái Z. Mọi AI Agent và lập trình viên khi chung tay phát triển đều có trách nhiệm gìn giữ từng đường bo góc, từng khoảng thở và từng nhịp chuyển động để mang lại cho người dùng một không gian số tĩnh lặng, sang trọng và tràn đầy cảm xúc.
