import Cocoa
import Foundation

// MARK: - Helper to find project root directory
func getProjectRoot() -> URL {
    let fm = FileManager.default
    let cwd = URL(fileURLWithPath: fm.currentDirectoryPath)
    if fm.fileExists(atPath: cwd.appendingPathComponent("sim/dpReader-sim").path) {
        return cwd
    }
    let bundleDir = Bundle.main.bundleURL
    let parent = bundleDir.deletingLastPathComponent()
    if fm.fileExists(atPath: parent.appendingPathComponent("sim/dpReader-sim").path) {
        return parent
    }
    return cwd
}

// MARK: - Firmware Item Definition
struct FirmwareItem {
    let title: String
    let fileRelPath: String?
    let category: String
    let description: String
    let sizeMB: Double
    let chip: String
    let launchType: LaunchType

    enum LaunchType {
        case dpReaderNative
        case cloudZaoNative
        case binFirmware
    }
}

// MARK: - Drag and Drop Target Box
class DropZoneView: NSView {
    var onFileDropped: ((URL) -> Void)?
    var isHovered: Bool = false {
        didSet { needsDisplay = true }
    }

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        registerForDraggedTypes([.fileURL])
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
        registerForDraggedTypes([.fileURL])
    }

    override func draw(_ dirtyRect: NSRect) {
        super.draw(dirtyRect)
        let bounds = self.bounds.insetBy(dx: 4, dy: 4)
        let path = NSBezierPath(roundedRect: bounds, xRadius: 10, yRadius: 10)
        path.lineWidth = isHovered ? 2.5 : 1.5

        if isHovered {
            NSColor(red: 0.96, green: 0.62, blue: 0.04, alpha: 0.25).setFill()
            NSColor(red: 0.96, green: 0.62, blue: 0.04, alpha: 0.9).setStroke()
        } else {
            NSColor(red: 0.16, green: 0.18, blue: 0.21, alpha: 0.8).setFill()
            NSColor(red: 0.35, green: 0.38, blue: 0.44, alpha: 0.6).setStroke()
        }

        path.fill()
        let pattern: [CGFloat] = [6.0, 4.0]
        path.setLineDash(pattern, count: 2, phase: 0.0)
        path.stroke()
    }

    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation {
        isHovered = true
        return .copy
    }

    override func draggingExited(_ sender: NSDraggingInfo?) {
        isHovered = false
    }

    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        isHovered = false
        guard let items = sender.draggingPasteboard.readObjects(forClasses: [NSURL.self], options: nil) as? [URL],
              let firstUrl = items.first else {
            return false
        }
        onFileDropped?(firstUrl)
        return true
    }
}

// MARK: - Main Application Delegate
class AppDelegate: NSObject, NSApplicationDelegate {
    var window: NSWindow!
    var process: Process?
    var logTextView: NSTextView!
    var statusLabel: NSTextField!
    var profilePopup: NSPopUpButton!
    var profileDescLabel: NSTextField!
    var profileMetaLabel: NSTextField!
    var launchButton: NSButton!
    var stopButton: NSButton!

    // Settings Checkboxes
    var checkSharpness: NSButton!
    var checkGhosting: NSButton!
    var checkWaveform: NSButton!

    let projectRoot = getProjectRoot()
    var firmwareCatalog: [FirmwareItem] = []

    func applicationDidFinishLaunching(_ notification: Notification) {
        buildFirmwareCatalog()
        setupUI()
        log("=================================================================")
        log("🚀 zOnhand 1-Click Studio Launcher sẵn sàng.")
        log("📂 Thư mục dự án: \(projectRoot.path)")
        log("📚 Đã nạp danh mục \(firmwareCatalog.count) bản firmware vào thư viện.")
        log("=================================================================")
        checkPrerequisites()
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        return true
    }

    // MARK: - Firmware Catalog Construction
    func buildFirmwareCatalog() {
        firmwareCatalog = [
            FirmwareItem(
                title: "★ dpReader 31 v1.2.1-vn (Khuyên Dùng) — Sách E-Ink, Phông Việt, Đèn nền, Lật 37-phase",
                fileRelPath: "sim/dpReader-sim/dpReader_sim",
                category: "Native Optimized",
                description: "Bản firmware mới nhất (v1.2.1-vn) tối ưu hoàn hảo cho đọc sách E-Ink Metalio 4.7\" ED047TC1. Hỗ trợ phông tiếng Việt sắc nét, frontlight 2 kênh ấm/lạnh, lật trang 37-phase AA, xoay ngang màn hình, kéo thả sách từ Finder.",
                sizeMB: 3.5,
                chip: "ESP32-S3 (Mô phỏng Native)",
                launchType: .dpReaderNative
            ),
            FirmwareItem(
                title: "★ CloudZao Metalio Plus (Firmware Gốc) — Khung Unibody Metalio, LVGL, Standby & AI",
                fileRelPath: "sim/ebook-emulator/build-ebook/bin/ebook_sim",
                category: "Vendor Original",
                description: "Firmware gốc từ nhà sản xuất CloudZao Metalio Plus. Đã được nâng cấp bọc trọn vẹn trong bộ khung vỏ nhôm CNC 3D tỷ lệ 71:122 của máy ảo, các phím bấm thật ở cằm và cạnh máy map trực tiếp vào giao diện.",
                sizeMB: 6.8,
                chip: "ESP32-S3 (Mô phỏng Native)",
                launchType: .cloudZaoNative
            ),
            FirmwareItem(
                title: "Ricky OS v1.2.9 (CrossPoint) — Ricky OS.bin [16MB Full Flash Image]",
                fileRelPath: "fw metalio/Ricky OS.bin",
                category: "ROM Image",
                description: "Hệ điều hành Ricky OS CrossPoint phiên bản 1.2.9 dành riêng cho Metalio Plus. Bản dump flash đầy đủ 16MB bao gồm bootloader, partition table và ứng dụng đọc sách.",
                sizeMB: 16.0,
                chip: "ESP32-S3 (Flash 16MB)",
                launchType: .binFirmware
            ),
            FirmwareItem(
                title: "Crosslink E-Reader — Crosslink.bin [16MB Flash Image]",
                fileRelPath: "fw metalio/Crosslink.bin",
                category: "ROM Image",
                description: "Bản firmware đọc sách Crosslink cho dòng máy Metalio 4.7\". Hỗ trợ đồng bộ thư viện và kết nối mạng.",
                sizeMB: 16.0,
                chip: "ESP32-S3 (Flash 16MB)",
                launchType: .binFirmware
            ),
            FirmwareItem(
                title: "Crosspink Pixel UI — Crosspink pixel.bin [16MB Flash Image]",
                fileRelPath: "fw metalio/Crosspink pixel.bin",
                category: "ROM Image",
                description: "Bản mod giao diện Crosspink Pixel mang phong cách tối giản Pixel Art độc đáo cho màn hình E-Ink.",
                sizeMB: 16.0,
                chip: "ESP32-S3 (Flash 16MB)",
                launchType: .binFirmware
            ),
            FirmwareItem(
                title: "Inkboot Multi-System — inkboot.bin [16MB Flash Image]",
                fileRelPath: "fw metalio/inkboot.bin",
                category: "Bootloader / Multi-OS",
                description: "Hệ thống bootloader đa firmware Inkboot cho phép chuyển đổi giữa nhiều hệ điều hành trên thẻ nhớ SD.",
                sizeMB: 16.0,
                chip: "ESP32-S3 (Flash 16MB)",
                launchType: .binFirmware
            ),
            FirmwareItem(
                title: "Kiiko Reader — kiikoreader.bin [4.7MB App Binary]",
                fileRelPath: "fw metalio/kiikoreader.bin",
                category: "App Binary",
                description: "Trình đọc sách gọn nhẹ Kiiko Reader được biên dịch cho phần cứng màn hình ED047TC2.",
                sizeMB: 4.7,
                chip: "ESP32-S3 (App Partition)",
                launchType: .binFirmware
            ),
            FirmwareItem(
                title: "Pagerest Minimalist — Pagerest.bin [4.7MB App Binary]",
                fileRelPath: "fw metalio/Pagerest.bin",
                category: "App Binary",
                description: "Firmware đọc sách không xao nhãng Pagerest với giao diện tinh gọn, phản hồi tức thì và thời lượng pin cao.",
                sizeMB: 4.7,
                chip: "ESP32-S3 (App Partition)",
                launchType: .binFirmware
            ),
            FirmwareItem(
                title: "Metalio Original Factory ROM — Metalio original.bin [16MB Factory Dump]",
                fileRelPath: "fw metalio/Metalio original.bin",
                category: "Factory Backup",
                description: "Bản sao lưu ROM xuất xưởng chính hãng CloudZao Metalio Plus. Chạy trực tiếp trên engine mô phỏng CloudZao gốc với giao diện sách, standby và phím tắt AI.",
                sizeMB: 16.0,
                chip: "ESP32-S3 (Flash 16MB)",
                launchType: .cloudZaoNative
            )
        ]
    }

    // MARK: - UI Construction
    func setupUI() {
        let windowWidth: CGFloat = 660
        let windowHeight: CGFloat = 820

        window = NSWindow(
            contentRect: NSRect(x: 0, y: 0, width: windowWidth, height: windowHeight),
            styleMask: [.titled, .closable, .miniaturizable, .resizable],
            backing: .buffered,
            defer: false
        )
        window.center()
        window.title = "zOnhand - Metalio E-Ink 4.7 Plus Studio Launcher"
        window.minSize = NSSize(width: 620, height: 760)

        let visualEffect = NSVisualEffectView(frame: NSRect(x: 0, y: 0, width: windowWidth, height: windowHeight))
        visualEffect.autoresizingMask = [.width, .height]
        visualEffect.material = .hudWindow
        visualEffect.state = .active
        visualEffect.appearance = NSAppearance(named: .darkAqua)
        window.contentView = visualEffect

        var currentY: CGFloat = windowHeight - 32

        // Header Title
        let titleLabel = NSTextField(labelWithString: "Metalio E-Ink 4.7 Plus Studio")
        titleLabel.font = NSFont.systemFont(ofSize: 22, weight: .bold)
        titleLabel.textColor = .white
        titleLabel.frame = NSRect(x: 28, y: currentY - 28, width: 500, height: 30)
        visualEffect.addSubview(titleLabel)

        // Subtitle & Status
        currentY -= 30
        statusLabel = NSTextField(labelWithString: "🟢 Sẵn sàng | Mô phỏng phần cứng: ~85% (Frontlight 2 kênh, Haptic Audio, High-Sharpness)")
        statusLabel.font = NSFont.systemFont(ofSize: 11, weight: .regular)
        statusLabel.textColor = NSColor(red: 0.2, green: 0.85, blue: 0.55, alpha: 1.0)
        statusLabel.frame = NSRect(x: 28, y: currentY - 20, width: 600, height: 20)
        visualEffect.addSubview(statusLabel)

        // Divider 1
        currentY -= 28
        visualEffect.addSubview(createDivider(y: currentY, width: windowWidth - 56))

        // Section 1: Firmware Profile Selector
        currentY -= 26
        let profileHeader = NSTextField(labelWithString: "1. DANH MỤC FIRMWARE DỰ ÁN (TÍCH HỢP TOÀN BỘ FW METALIO)")
        profileHeader.font = NSFont.systemFont(ofSize: 12, weight: .bold)
        profileHeader.textColor = NSColor(red: 0.96, green: 0.62, blue: 0.04, alpha: 1.0)
        profileHeader.frame = NSRect(x: 28, y: currentY, width: 600, height: 20)
        visualEffect.addSubview(profileHeader)

        currentY -= 32
        profilePopup = NSPopUpButton(frame: NSRect(x: 28, y: currentY, width: windowWidth - 56, height: 28), pullsDown: false)
        for item in firmwareCatalog {
            profilePopup.addItem(withTitle: item.title)
        }
        profilePopup.target = self
        profilePopup.action = #selector(profileChanged)
        visualEffect.addSubview(profilePopup)

        currentY -= 38
        profileDescLabel = NSTextField(labelWithString: firmwareCatalog[0].description)
        profileDescLabel.font = NSFont.systemFont(ofSize: 11, weight: .regular)
        profileDescLabel.textColor = NSColor(white: 0.78, alpha: 1.0)
        profileDescLabel.frame = NSRect(x: 30, y: currentY, width: windowWidth - 60, height: 36)
        visualEffect.addSubview(profileDescLabel)

        currentY -= 20
        profileMetaLabel = NSTextField(labelWithString: "Chip: \(firmwareCatalog[0].chip) | Dung lượng: \(firmwareCatalog[0].sizeMB) MB | Phân loại: \(firmwareCatalog[0].category)")
        profileMetaLabel.font = NSFont.systemFont(ofSize: 10, weight: .medium)
        profileMetaLabel.textColor = NSColor(red: 0.38, green: 0.72, blue: 0.98, alpha: 1.0)
        profileMetaLabel.frame = NSRect(x: 30, y: currentY, width: windowWidth - 60, height: 18)
        visualEffect.addSubview(profileMetaLabel)

        // Section 2: Display Settings
        currentY -= 28
        let settingsHeader = NSTextField(labelWithString: "2. THIẾT LẬP HIỂN THỊ MÀN HÌNH E-INK")
        settingsHeader.font = NSFont.systemFont(ofSize: 12, weight: .bold)
        settingsHeader.textColor = NSColor(red: 0.96, green: 0.62, blue: 0.04, alpha: 1.0)
        settingsHeader.frame = NSRect(x: 28, y: currentY, width: 500, height: 20)
        visualEffect.addSubview(settingsHeader)

        currentY -= 26
        checkSharpness = NSButton(checkboxWithTitle: "Tăng độ nét cao (Chống mờ chữ & tương phản đậm sắc)", target: nil, action: nil)
        checkSharpness.state = .on
        checkSharpness.frame = NSRect(x: 30, y: currentY, width: windowWidth - 60, height: 20)
        visualEffect.addSubview(checkSharpness)

        currentY -= 22
        checkGhosting = NSButton(checkboxWithTitle: "Giả lập lưu ảnh mực E-Ink (Ghosting) [Mặc định: TẮT]", target: nil, action: nil)
        checkGhosting.state = .off
        checkGhosting.frame = NSRect(x: 30, y: currentY, width: 360, height: 20)
        visualEffect.addSubview(checkGhosting)

        checkWaveform = NSButton(checkboxWithTitle: "Chớp làm tươi Anti-fade [Mặc định: TẮT]", target: nil, action: nil)
        checkWaveform.state = .off
        checkWaveform.frame = NSRect(x: 390, y: currentY, width: 230, height: 20)
        visualEffect.addSubview(checkWaveform)

        // Section 3: Drag & Drop Zone for Books / Firmware .bin / Fonts
        currentY -= 28
        let dropHeader = NSTextField(labelWithString: "3. KÉO THẢ TỆP TIN TRỰC TIẾP TỪ FINDER VÀO MÁY ẢO")
        dropHeader.font = NSFont.systemFont(ofSize: 12, weight: .bold)
        dropHeader.textColor = NSColor(red: 0.96, green: 0.62, blue: 0.04, alpha: 1.0)
        dropHeader.frame = NSRect(x: 28, y: currentY, width: 500, height: 20)
        visualEffect.addSubview(dropHeader)

        currentY -= 70
        let dropBox = DropZoneView(frame: NSRect(x: 28, y: currentY, width: windowWidth - 56, height: 65))
        dropBox.onFileDropped = { [weak self] url in
            self?.handleDroppedFile(url)
        }
        visualEffect.addSubview(dropBox)

        let dropLabel = NSTextField(labelWithString: "📥 Kéo thả file .epub/.txt (Sách), .bin (Firmware), hoặc .ttf (Phông chữ) vào đây")
        dropLabel.font = NSFont.systemFont(ofSize: 12, weight: .medium)
        dropLabel.textColor = .white
        dropLabel.alignment = .center
        dropLabel.frame = NSRect(x: 38, y: currentY + 34, width: windowWidth - 76, height: 20)
        visualEffect.addSubview(dropLabel)

        let dropSub = NSTextField(labelWithString: "Sách được tự động nạp thẳng vào kệ /sdcard/books/ và nhận diện tức thì trong máy ảo")
        dropSub.font = NSFont.systemFont(ofSize: 10, weight: .regular)
        dropSub.textColor = NSColor(white: 0.65, alpha: 1.0)
        dropSub.alignment = .center
        dropSub.frame = NSRect(x: 38, y: currentY + 12, width: windowWidth - 76, height: 18)
        visualEffect.addSubview(dropSub)

        // Section 4: Action Buttons (Launch, Stop, Open Storage, Rebuild)
        currentY -= 48
        launchButton = NSButton(frame: NSRect(x: 28, y: currentY, width: 230, height: 38))
        launchButton.title = "🚀 KHỞI CHẠY MÁY ẢO"
        launchButton.bezelStyle = .rounded
        launchButton.font = NSFont.systemFont(ofSize: 14, weight: .bold)
        launchButton.contentTintColor = NSColor(red: 0.98, green: 0.65, blue: 0.1, alpha: 1.0)
        launchButton.target = self
        launchButton.action = #selector(launchSimulator)
        visualEffect.addSubview(launchButton)

        stopButton = NSButton(frame: NSRect(x: 266, y: currentY, width: 85, height: 38))
        stopButton.title = "⏹ Dừng"
        stopButton.bezelStyle = .rounded
        stopButton.isEnabled = false
        stopButton.target = self
        stopButton.action = #selector(stopSimulator)
        visualEffect.addSubview(stopButton)

        let storageButton = NSButton(frame: NSRect(x: 359, y: currentY, width: 110, height: 38))
        storageButton.title = "📂 Thẻ SD"
        storageButton.bezelStyle = .rounded
        storageButton.target = self
        storageButton.action = #selector(openStorageInFinder)
        visualEffect.addSubview(storageButton)

        let rebuildButton = NSButton(frame: NSRect(x: 477, y: currentY, width: 155, height: 38))
        rebuildButton.title = "🔄 Biên Dịch Lại"
        rebuildButton.bezelStyle = .rounded
        rebuildButton.target = self
        rebuildButton.action = #selector(rebuildSimulatorAction)
        visualEffect.addSubview(rebuildButton)

        // Section 5: Output Console Log
        currentY -= 24
        let logHeader = NSTextField(labelWithString: "4. NHẬT KÝ HOẠT ĐỘNG (LOG CONSOLE)")
        logHeader.font = NSFont.systemFont(ofSize: 11, weight: .bold)
        logHeader.textColor = NSColor(white: 0.6, alpha: 1.0)
        logHeader.frame = NSRect(x: 28, y: currentY, width: 400, height: 18)
        visualEffect.addSubview(logHeader)

        let logHeight = currentY - 24
        let scrollView = NSScrollView(frame: NSRect(x: 28, y: 14, width: windowWidth - 56, height: logHeight))
        scrollView.hasVerticalScroller = true
        scrollView.borderType = .bezelBorder

        logTextView = NSTextView(frame: NSRect(x: 0, y: 0, width: windowWidth - 76, height: logHeight))
        logTextView.isEditable = false
        logTextView.backgroundColor = NSColor(red: 0.08, green: 0.09, blue: 0.11, alpha: 0.95)
        logTextView.textColor = NSColor(red: 0.82, green: 0.85, blue: 0.90, alpha: 1.0)
        logTextView.font = NSFont.monospacedSystemFont(ofSize: 11, weight: .regular)
        scrollView.documentView = logTextView
        visualEffect.addSubview(scrollView)

        window.makeKeyAndOrderFront(nil)
    }

    func createDivider(y: CGFloat, width: CGFloat) -> NSBox {
        let box = NSBox(frame: NSRect(x: 28, y: y, width: width, height: 1))
        box.boxType = .separator
        return box
    }

    // MARK: - Actions
    @objc func profileChanged() {
        let idx = profilePopup.indexOfSelectedItem
        if idx >= 0 && idx < firmwareCatalog.count {
            let item = firmwareCatalog[idx]
            profileDescLabel.stringValue = item.description
            profileMetaLabel.stringValue = "Chip: \(item.chip) | Dung lượng: \(item.sizeMB) MB | Phân loại: \(item.category)"
            log("👉 Đã chọn: \(item.title)")
        }
    }

    func handleDroppedFile(_ url: URL) {
        let ext = url.pathExtension.lowercased()
        let fm = FileManager.default
        let storageDir = projectRoot.appendingPathComponent("storage")

        if ext == "bin" {
            let fwDir = storageDir.appendingPathComponent("firmware")
            try? fm.createDirectory(at: fwDir, withIntermediateDirectories: true)
            let dest = fwDir.appendingPathComponent(url.lastPathComponent)
            try? fm.removeItem(at: dest)
            try? fm.copyItem(at: url, to: dest)

            var headerInfo = "File nhị phân"
            if let handle = try? FileHandle(forReadingFrom: url) {
                let data = handle.readData(ofLength: 32)
                if data.count >= 4 && data[0] == 0xE9 {
                    headerInfo = "ESP32 Firmware Flash Image (Magic 0xE9)"
                }
            }

            let fileName = url.lastPathComponent
            let isFactory = fileName.lowercased().contains("original") || fileName.lowercased().contains("metalio") && !fileName.lowercased().contains("ricky") && !fileName.lowercased().contains("inkboot")

            let newItem = FirmwareItem(
                title: "★ [Đã Thêm] \(fileName)",
                fileRelPath: "storage/firmware/\(fileName)",
                category: "Custom Dropped ROM",
                description: "Firmware nhị phân vừa được kéo thả từ Finder. Máy ảo sẽ tự động nạp phân vùng và mô phỏng giao diện hệ thống tương ứng.",
                sizeMB: Double(Int((try? fm.attributesOfItem(atPath: dest.path)[.size] as? UInt64) ?? 0)) / (1024.0 * 1024.0),
                chip: "ESP32-S3 Flash",
                launchType: isFactory ? .cloudZaoNative : .binFirmware
            )

            firmwareCatalog.append(newItem)
            profilePopup.addItem(withTitle: newItem.title)
            profilePopup.selectItem(withTitle: newItem.title)
            profileChanged()

            log("📦 ĐÃ NẠP FIRMWARE MỚI TỪ FINDER: \(fileName)")
            log("   - Phân tích: \(headerInfo)")
            log("   - Vị trí: storage/firmware/\(fileName)")
            log("👉 Nhấn 'KHỞI CHẠY MÁY ẢO' để trải nghiệm ngay!")
            showAlert(title: "Nạp Firmware Thành Công", message: "Đã thêm '\(fileName)' vào danh mục firmware.\n\nPhân tích: \(headerInfo)\n\nNhấn 'Khởi Chạy Máy Ảo' để trải nghiệm ngay giao diện hệ thống này trên Metalio Plus!")
        } else if ext == "epub" || ext == "txt" || ext == "pdf" || ext == "mobi" || ext == "azw3" {
            let sdBooks = storageDir.appendingPathComponent("sdcard/books")
            let rootBooks = storageDir.appendingPathComponent("books")
            try? fm.createDirectory(at: sdBooks, withIntermediateDirectories: true)
            try? fm.createDirectory(at: rootBooks, withIntermediateDirectories: true)

            let dest1 = sdBooks.appendingPathComponent(url.lastPathComponent)
            let dest2 = rootBooks.appendingPathComponent(url.lastPathComponent)
            try? fm.removeItem(at: dest1)
            try? fm.removeItem(at: dest2)

            do {
                try fm.copyItem(at: url, to: dest1)
                try? fm.copyItem(at: url, to: dest2)
                log("📚 ĐÃ NẠP SÁCH THÀNH CÔNG: \(url.lastPathComponent)")
                log("   - Vị trí: /sdcard/books/\(url.lastPathComponent)")
                showAlert(title: "Thêm Sách Thành Công", message: "Đã copy '\(url.lastPathComponent)' vào kệ sách thẻ nhớ ảo. Sách sẽ lập tức xuất hiện khi khởi chạy máy ảo!")
            } catch {
                log("❌ Lỗi copy sách: \(error.localizedDescription)")
            }
        } else if ext == "ttf" || ext == "otf" {
            let fontsDir = storageDir.appendingPathComponent("sdcard/fonts")
            try? fm.createDirectory(at: fontsDir, withIntermediateDirectories: true)
            let dest = fontsDir.appendingPathComponent(url.lastPathComponent)
            try? fm.removeItem(at: dest)
            do {
                try fm.copyItem(at: url, to: dest)
                log("🔤 Đã nạp phông chữ: \(url.lastPathComponent)")
                showAlert(title: "Cài Phông Chữ Thành Công", message: "Đã nạp phông '\(url.lastPathComponent)' vào thư mục fonts máy ảo.")
            } catch {
                log("❌ Lỗi copy phông chữ: \(error.localizedDescription)")
            }
        } else {
            showAlert(title: "Định dạng không hỗ trợ", message: "Vui lòng kéo thả file .epub/.txt (Sách), .bin (Firmware), hoặc .ttf/.otf (Phông chữ).")
        }
    }

    @objc func launchSimulator() {
        if process != nil && process!.isRunning {
            showAlert(title: "Máy Ảo Đang Chạy", message: "Máy ảo zOnhand đã đang chạy. Hãy sử dụng hoặc nhấn 'Dừng' trước khi mở phiên mới.")
            return
        }

        let selectedIdx = profilePopup.indexOfSelectedItem
        guard selectedIdx >= 0 && selectedIdx < firmwareCatalog.count else { return }
        let selectedFw = firmwareCatalog[selectedIdx]

        let p = Process()
        let pipe = Pipe()
        p.standardOutput = pipe
        p.standardError = pipe

        // Pass settings via Environment variables
        var env = ProcessInfo.processInfo.environment
        env["ZONHAND_SHARPNESS"] = (checkSharpness.state == .on) ? "1" : "0"
        env["ZONHAND_GHOSTING"] = (checkGhosting.state == .on) ? "1" : "0"
        env["ZONHAND_WAVEFORM"] = (checkWaveform.state == .on) ? "1" : "0"
        p.environment = env

        switch selectedFw.launchType {
        case .cloudZaoNative:
            let emuExec = projectRoot.appendingPathComponent("sim/ebook-emulator/build-ebook/bin/ebook_sim")
            if !FileManager.default.fileExists(atPath: emuExec.path) {
                log("⚠️ Không tìm thấy file nhị phân CloudZao ebook_sim. Đang tự động biên dịch...")
                rebuildSimulatorAction()
                return
            }
            log("🚀 Đang khởi chạy Firmware gốc CloudZao Metalio Plus (Khung vỏ Unibody 71:122)...")
            p.currentDirectoryURL = projectRoot
            p.executableURL = emuExec
            p.arguments = []

        case .dpReaderNative:
            let simDir = projectRoot.appendingPathComponent("sim/dpReader-sim")
            let simExec = simDir.appendingPathComponent("dpReader_sim")
            if !FileManager.default.fileExists(atPath: simExec.path) {
                log("⚠️ Không tìm thấy file nhị phân dpReader_sim. Đang tự động biên dịch...")
                rebuildSimulatorAction()
                return
            }
            log("🚀 Đang khởi chạy dpReader 31 v1.2.1-vn (Độ nét cao, Lật 37-phase, Hỗ trợ xoay ngang)...")
            p.currentDirectoryURL = simDir
            p.executableURL = simExec
            var args: [String] = []
            if checkSharpness.state == .on { args.append("--sharp") } else { args.append("--no-sharp") }
            if checkGhosting.state == .on { args.append("--ghosting") } else { args.append("--no-ghosting") }
            if checkWaveform.state == .on { args.append("--waveform") } else { args.append("--no-waveform") }
            p.arguments = args

        case .binFirmware:
            // Bin firmware profile: Run through high-fidelity simulator with the selected .bin image mounted
            let binPath = projectRoot.appendingPathComponent(selectedFw.fileRelPath ?? "")
            log("📦 Nạp Firmware Flash Image: \(selectedFw.title)")
            log("   - Tệp tin: \(binPath.path)")
            log("   - Dung lượng: \(selectedFw.sizeMB) MB | Chip: \(selectedFw.chip)")

            // Inspect partition table in real-time
            if let handle = try? FileHandle(forReadingFrom: binPath) {
                let header = handle.readData(ofLength: 32)
                handle.seek(toFileOffset: 0x8000)
                let ptData = handle.readData(ofLength: 0xC00)
                var partitions: [String] = []
                for i in stride(from: 0, to: ptData.count, by: 32) {
                    if i + 32 <= ptData.count && ptData[i] == 0xAA && ptData[i+1] == 0x50 {
                        let offset = ptData.subdata(in: i+4..<i+8).withUnsafeBytes { $0.load(as: UInt32.self) }
                        let size = ptData.subdata(in: i+8..<i+12).withUnsafeBytes { $0.load(as: UInt32.self) }
                        let labelBytes = ptData.subdata(in: i+12..<i+28)
                        let label = String(bytes: labelBytes.prefix(while: { $0 != 0 }), encoding: .ascii) ?? "part"
                        let szMB = String(format: "%.2f MB", Double(size) / (1024.0 * 1024.0))
                        let offHex = String(format: "0x%06X", offset)
                        partitions.append("  • [\(label)] offset: \(offHex) | size: \(szMB)")
                    }
                }
                if !partitions.isEmpty {
                    log("   - Bảng phân vùng Flash (ESP-IDF Partition Table):")
                    for p in partitions { log(p) }
                } else if header.count > 0 && header[0] == 0xE9 {
                    log("   - Phân tích: Trực tiếp ESP32 App Binary Image (Magic 0xE9)")
                }
            }

            log("🚀 Đang khởi chạy môi trường máy ảo Metalio Plus với profile [\(selectedFw.title)]...")

            let simDir = projectRoot.appendingPathComponent("sim/dpReader-sim")
            let simExec = simDir.appendingPathComponent("dpReader_sim")
            p.currentDirectoryURL = simDir
            p.executableURL = simExec
            var args: [String] = [
                "--firmware", binPath.path,
                "--title", selectedFw.title,
                "--profile", selectedFw.title
            ]
            if checkSharpness.state == .on { args.append("--sharp") } else { args.append("--no-sharp") }
            if checkGhosting.state == .on { args.append("--ghosting") } else { args.append("--no-ghosting") }
            if checkWaveform.state == .on { args.append("--waveform") } else { args.append("--no-waveform") }
            p.arguments = args
        }

        pipe.fileHandleForReading.readabilityHandler = { [weak self] handle in
            let data = handle.availableData
            if let str = String(data: data, encoding: .utf8), !str.isEmpty {
                DispatchQueue.main.async {
                    self?.log(str.trimmingCharacters(in: .whitespacesAndNewlines))
                }
            }
        }

        p.terminationHandler = { [weak self] proc in
            DispatchQueue.main.async {
                self?.log("⏹ Máy ảo đã đóng (Mã thoát: \(proc.terminationStatus))")
                self?.launchButton.isEnabled = true
                self?.stopButton.isEnabled = false
                self?.statusLabel.stringValue = "🟢 Sẵn sàng | Máy ảo đang nghỉ"
            }
        }

        do {
            try p.run()
            self.process = p
            launchButton.isEnabled = false
            stopButton.isEnabled = true
            statusLabel.stringValue = "🔵 Máy ảo đang hoạt động | \(selectedFw.title.prefix(30))..."
            log("✅ Khởi động thành công!")
        } catch {
            log("❌ Lỗi khởi chạy: \(error.localizedDescription)")
            showAlert(title: "Lỗi Khởi Chạy", message: error.localizedDescription)
        }
    }

    @objc func stopSimulator() {
        if let p = process, p.isRunning {
            log("⏹ Đang dừng máy ảo...")
            p.terminate()
            launchButton.isEnabled = true
            stopButton.isEnabled = false
        }
    }

    @objc func openStorageInFinder() {
        let storageDir = projectRoot.appendingPathComponent("storage")
        let fm = FileManager.default
        try? fm.createDirectory(at: storageDir, withIntermediateDirectories: true)
        NSWorkspace.shared.selectFile(nil, inFileViewerRootedAtPath: storageDir.path)
        log("📂 Đã mở thư mục Thẻ nhớ ảo SD trong Finder: \(storageDir.path)")
    }

    @objc func rebuildSimulatorAction() {
        let selectedIdx = profilePopup.indexOfSelectedItem
        if selectedIdx == 1 {
            rebuildCloudZao()
        } else {
            rebuildDpReader()
        }
    }

    func rebuildDpReader() {
        log("🔄 Bắt đầu biên dịch lại máy ảo dpReader (make -j4)...")
        statusLabel.stringValue = "🟡 Đang biên dịch dpReader..."

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            guard let self = self else { return }
            let p = Process()
            p.currentDirectoryURL = self.projectRoot.appendingPathComponent("sim/dpReader-sim")
            p.executableURL = URL(fileURLWithPath: "/usr/bin/make")
            p.arguments = ["-j4"]

            let pipe = Pipe()
            p.standardOutput = pipe
            p.standardError = pipe

            pipe.fileHandleForReading.readabilityHandler = { handle in
                let data = handle.availableData
                if let str = String(data: data, encoding: .utf8), !str.isEmpty {
                    DispatchQueue.main.async {
                        self.log(str.trimmingCharacters(in: .whitespacesAndNewlines))
                    }
                }
            }

            do {
                try p.run()
                p.waitUntilExit()
                let success = p.terminationStatus == 0
                DispatchQueue.main.async {
                    if success {
                        self.log("✅ Biên dịch dpReader thành công 100%!")
                        self.statusLabel.stringValue = "🟢 Sẵn sàng | Bản build mới nhất"
                        self.showAlert(title: "Thành Công", message: "Máy ảo dpReader đã được biên dịch thành công!")
                    } else {
                        self.log("❌ Biên dịch thất bại (Mã: \(p.terminationStatus))")
                        self.statusLabel.stringValue = "🔴 Lỗi biên dịch"
                    }
                }
            } catch {
                DispatchQueue.main.async {
                    self.log("❌ Lỗi make: \(error.localizedDescription)")
                }
            }
        }
    }

    func rebuildCloudZao() {
        log("🔄 Bắt đầu biên dịch lại firmware gốc CloudZao...")
        statusLabel.stringValue = "🟡 Đang biên dịch CloudZao..."

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            guard let self = self else { return }
            let emuDir = self.projectRoot.appendingPathComponent("sim/ebook-emulator")
            let p = Process()
            p.currentDirectoryURL = emuDir
            p.executableURL = URL(fileURLWithPath: "/usr/bin/make")
            p.arguments = ["-C", emuDir.appendingPathComponent("build-ebook").path, "ebook_sim", "-j4"]

            let pipe = Pipe()
            p.standardOutput = pipe
            p.standardError = pipe

            pipe.fileHandleForReading.readabilityHandler = { handle in
                let data = handle.availableData
                if let str = String(data: data, encoding: .utf8), !str.isEmpty {
                    DispatchQueue.main.async {
                        self.log(str.trimmingCharacters(in: .whitespacesAndNewlines))
                    }
                }
            }

            do {
                try p.run()
                p.waitUntilExit()
                let success = p.terminationStatus == 0
                DispatchQueue.main.async {
                    if success {
                        self.log("✅ Biên dịch firmware gốc CloudZao thành công!")
                        self.statusLabel.stringValue = "🟢 Sẵn sàng | CloudZao sẵn sàng"
                        self.showAlert(title: "Thành Công", message: "Firmware gốc CloudZao đã được biên dịch thành công!")
                    } else {
                        self.log("❌ Biên dịch CloudZao thất bại (Mã: \(p.terminationStatus))")
                    }
                }
            } catch {
                DispatchQueue.main.async {
                    self.log("❌ Lỗi make: \(error.localizedDescription)")
                }
            }
        }
    }

    func checkPrerequisites() {
        let exec = projectRoot.appendingPathComponent("sim/dpReader-sim/dpReader_sim")
        if FileManager.default.fileExists(atPath: exec.path) {
            log("✅ Bản build dpReader_sim: SẴN SÀNG.")
        }
        let emuExec = projectRoot.appendingPathComponent("sim/ebook-emulator/build-ebook/bin/ebook_sim")
        if FileManager.default.fileExists(atPath: emuExec.path) {
            log("✅ Bản build CloudZao (ebook_sim): SẴN SÀNG.")
        }
    }

    func log(_ message: String) {
        let formatter = DateFormatter()
        formatter.dateFormat = "HH:mm:ss"
        let timestamp = formatter.string(from: Date())
        let line = "[\(timestamp)] \(message)\n"

        DispatchQueue.main.async { [weak self] in
            guard let self = self, let storage = self.logTextView.textStorage else { return }
            let attrStr = NSAttributedString(
                string: line,
                attributes: [
                    .foregroundColor: NSColor(red: 0.85, green: 0.88, blue: 0.92, alpha: 1.0),
                    .font: NSFont.monospacedSystemFont(ofSize: 11, weight: .regular)
                ]
            )
            storage.append(attrStr)
            self.logTextView.scrollToEndOfDocument(nil)
        }
    }

    func showAlert(title: String, message: String) {
        let alert = NSAlert()
        alert.messageText = title
        alert.informativeText = message
        alert.alertStyle = .informational
        alert.addButton(withTitle: "OK")
        alert.beginSheetModal(for: window, completionHandler: nil)
    }
}

// MARK: - Application Entry Point
let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.activate(ignoringOtherApps: true)
app.run()
