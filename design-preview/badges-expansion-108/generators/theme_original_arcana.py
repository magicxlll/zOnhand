# SPDX-License-Identifier: Apache-2.0
"""Theme 03: Kho lưu trữ huyền ảo nguyên bản (`theme_original_arcana`, 16 IP-safe rare+ badges)."""
from __future__ import annotations

from badge_core import (
    CHARCOAL,
    INK,
    PAPER,
    WASH,
    circle_ring_evenodd,
    diamond,
    el_circle,
    el_ellipse,
    el_line,
    el_path,
    el_poly,
    el_rect,
    open_book_contour,
    star4,
)


def _fg(inv: bool) -> str:
    return PAPER if inv else INK


def _mid(inv: bool) -> str:
    return WASH if inv else CHARCOAL


def _a01(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Kho lưu trữ trên mây: floating arched vault atop 2 stepped geometric cloud tiers
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 21 36 V 24 A 11 11 0 0 1 43 24 V 36 Z", fill="none", stroke=fg, sw=2.2),
        el_line(27, 24, 27, 36, stroke=mid, sw=1.5),
        el_line(32, 20, 32, 36, stroke=mid, sw=1.5),
        el_line(37, 24, 37, 36, stroke=mid, sw=1.5),
        el_rect(14, 39, 36, 4, rx=2, fill=fg),
        el_rect(20, 46, 24, 4, rx=2, fill=mid),
    ]


def _a02(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Người học việc mực: faceted glass ink bottle crowned by a 4-point star nib tip
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(26, 22), (38, 22), (45, 32), (42, 48), (22, 48), (19, 32)],
                closed=True, fill="none", stroke=fg, sw=2.2),
        el_rect(26, 16, 12, 6, rx=1, fill=fg),
        el_poly([(23, 39), (41, 39), (40, 46), (24, 46)], closed=True, fill=mid),
        star4(32, 31, 4.5, 1.8, fill=fg),
    ]


def _a03(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Mục lục dưới trăng: tall catalog index slip illuminated by a crisp geometric crescent moon
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(19, 22, 26, 26, rx=2, fill="none", stroke=fg, sw=2.0),
        el_line(24, 30, 40, 30, stroke=fg, sw=2.0),
        el_line(24, 36, 38, 36, stroke=mid, sw=1.8),
        el_line(24, 42, 34, 42, stroke=mid, sw=1.8),
        el_path("M 42 13 A 5.5 5.5 0 1 0 42 24 A 3.0 5.5 0 1 1 42 13 Z", fill=fg),
    ]


def _a04(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Rễ của từ ngữ: symmetric branching geometric tree growing cleanly above & below a baseline horizon
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(15, 32, 49, 32, stroke=fg, sw=2.2),
        el_line(32, 16, 32, 48, stroke=fg, sw=2.4),
        el_path("M 32 25 L 22 18 M 32 25 L 42 18", fill="none", stroke=fg, sw=2.0),
        el_path("M 32 39 L 21 47 M 32 39 L 43 47 M 32 42 L 26 49 M 32 42 L 38 49",
                fill="none", stroke=mid, sw=1.8),
    ]


def _a05(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Quỹ đạo bánh răng: precision 8-tooth astronomical gear ring with tilted orbital band
    fg, mid = _fg(inverted), _mid(inverted)
    import math
    out = [circle_ring_evenodd(32, 32, 11, 5.5, fill=fg)]
    for k in range(8):
        a = math.radians(k * 45.0)
        x1, y1 = 32 + 10.5 * math.cos(a), 32 + 10.5 * math.sin(a)
        x2, y2 = 32 + 14.5 * math.cos(a), 32 + 14.5 * math.sin(a)
        out.append(el_line(x1, y1, x2, y2, stroke=fg, sw=2.8, cap="butt"))
    out.append(el_ellipse(32, 32, 19, 6.5, fill="none", stroke=mid, sw=1.6))
    return out


def _a06(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Cầu thang khuất: ascending geometric stepped staircase tucked inside a narrow portal frame
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(17, 15, 30, 34, rx=2, fill="none", stroke=fg, sw=2.2),
        el_path("M 17 45 H 24 V 39 H 31 V 33 H 38 V 27 H 45", fill="none", stroke=fg, sw=2.4),
        el_path("M 26 24 A 5 5 0 0 1 36 24", fill="none", stroke=mid, sw=1.8),
        diamond(31, 21, 2.0, fill=fg),
    ]


def _a07(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Sách cổ qua mùa: weathered bound codex with four seasonal corner clasps & central knot
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(18, 15, 28, 34, rx=2, fill="none", stroke=fg, sw=2.4),
        el_line(23, 15, 23, 49, stroke=fg, sw=2.0),
        el_rect(18, 15, 7, 7, fill=fg),
        el_rect(39, 15, 7, 7, fill=fg),
        el_rect(18, 42, 7, 7, fill=fg),
        el_rect(39, 42, 7, 7, fill=fg),
        diamond(34, 32, 6.0, fill="none", stroke=mid, sw=2.0),
        el_circle(34, 32, 2.0, fill=fg),
    ]


def _a08(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Đèn của câu hỏi: hanging curiosity lantern cradling an inquiring geometric spark
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(32, 13, 32, 19, stroke=fg, sw=2.0),
        el_poly([(24, 19), (40, 19), (44, 41), (20, 41)], closed=True, fill="none", stroke=fg, sw=2.2),
        el_line(22, 46, 42, 46, stroke=fg, sw=2.4),
        star4(32, 30, 5.5, 2.0, fill=fg),
        el_line(14, 30, 17, 30, stroke=mid, sw=1.6),
        el_line(47, 30, 50, 30, stroke=mid, sw=1.6),
    ]


def _a09(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Hồ gương giữa trang: upright folio reflections mirrored above & below a tranquil lake line
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(13, 33, 51, 33, stroke=fg, sw=2.2),
        el_poly([(18, 33), (26, 20), (32, 27), (38, 18), (46, 33)], closed=True, fill=fg),
        el_poly([(18, 33), (26, 46), (32, 39), (38, 48), (46, 33)], closed=True, fill="none", stroke=mid, sw=1.8),
        el_line(20, 37, 44, 37, stroke=mid, sw=1.2, dash="3 2"),
    ]


def _a10(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Cầu treo giữa mây: catenary suspension span linking two cloud-deck pylons
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(20, 17, 20, 44, stroke=fg, sw=2.4),
        el_line(44, 17, 44, 44, stroke=fg, sw=2.4),
        el_path("M 20 20 Q 32 34 44 20", fill="none", stroke=fg, sw=2.0),
        el_line(15, 36, 49, 36, stroke=fg, sw=2.2),
        el_line(26, 26, 26, 36, stroke=mid, sw=1.4),
        el_line(32, 28, 32, 36, stroke=mid, sw=1.4),
        el_line(38, 26, 38, 36, stroke=mid, sw=1.4),
        el_rect(14, 46, 36, 3.5, rx=1.5, fill=mid),
    ]


def _a11(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Căn phòng chưa viết: isometric empty drafting room corner awaiting new worlds
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(16, 16, 32, 32, fill="none", stroke=fg, sw=2.2),
        el_line(16, 48, 26, 38, stroke=mid, sw=1.6),
        el_line(48, 48, 38, 38, stroke=mid, sw=1.6),
        el_rect(26, 22, 12, 16, fill="none", stroke=fg, sw=1.8, dash="3 2"),
        diamond(32, 30, 3.0, fill=fg),
    ]


def _a12(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Chìa khóa không cửa: original geometric key (octagon bow + comb bit), zero royal/franchise ornament
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        circle_ring_evenodd(23, 32, 8.5, 4.5, fill=fg),
        el_line(31, 32, 48, 32, stroke=fg, sw=2.8),
        el_line(41, 32, 41, 41, stroke=fg, sw=2.4),
        el_line(47, 32, 47, 39, stroke=fg, sw=2.4),
        diamond(23, 32, 2.0, fill=mid),
    ]


def _a13(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Sổ chim sao: abstract geometric swift bird + charted constellation ledger lines
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(16, 30), (30, 24), (48, 17), (35, 34), (43, 45), (27, 35)],
                closed=True, fill=fg),
        star4(20, 19, 3.5, 1.4, fill=mid),
        star4(44, 39, 3.0, 1.2, fill=mid),
        el_line(16, 47, 48, 47, stroke=fg, sw=2.0),
    ]


def _a14(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Đài quan sát im lặng: clean hemispherical observatory dome + slit opening + brass spyglass tube
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 16 42 V 33 A 16 16 0 0 1 48 33 V 42 Z", fill="none", stroke=fg, sw=2.2),
        el_line(14, 46, 50, 46, stroke=fg, sw=2.6),
        el_line(34, 24, 46, 15, stroke=fg, sw=3.2),
        el_path("M 27 42 V 32 A 5 5 0 0 1 37 32 V 42", fill="none", stroke=mid, sw=1.8),
        star4(19, 17, 3.5, 1.3, fill=mid),
    ]


def _a15(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Cuốn sách ngoài bản đồ: open compass-chart book projecting past edge lines of known map
    fg, mid = _fg(inverted), _mid(inverted)
    return open_book_contour(32, 34, 34, 18, stroke=fg, sw=2.2) + [
        el_path("M 20 34 Q 32 25 46 20", fill="none", stroke=fg, sw=2.0, dash="3 2"),
        star4(46, 20, 4.2, 1.6, fill=fg),
        el_circle(21, 35, 2.2, fill=mid),
    ]


def _a16(inverted: bool = False, rarity: str = "Unique") -> list[str]:
    # Kho lưu trữ nhiều trăng (#16 Unique on #000 obsidian plate -> inverted=True):
    # Triple lunar phases carved cleanly in solid white (#FFFFFF) with wide crescent arcs for 32px 1bpp
    fg = _fg(inverted)
    return [
        el_path("M 21 17 A 6 6 0 1 0 21 29 A 2.2 6 0 1 1 21 17 Z", fill=fg),
        el_circle(32, 23, 5.4, fill=fg),
        el_path("M 43 17 A 6 6 0 1 1 43 29 A 2.2 6 0 1 0 43 17 Z", fill=fg),
    ] + open_book_contour(32, 41, 30, 14, stroke=fg, sw=2.4)


SPECS = [
    ("arcana_001_sky_archive", "Kho lưu trữ trên mây", "Rare", "arcana.three_fantasy",
     "Vòm lưu trữ ba cột nâng trên hai tầng mây phẳng thanh thoát, không gắn tên thương hiệu.",
     "Hoàn thành 3 cuốn sách thuộc dòng Kỳ ảo.",
     "Thư viện vòm nổi trên hai dải mây hình học", "Cổng vòm tròn khung nét 2.2px", "3 trục cột song song & 2 thanh mây ngang",
     "Generic floating archive dome; zero floating-castle or named-world crest.", ["castles_with_text", "named_fantasy_sigils"], _a01),
    ("arcana_002_ink_apprentice", "Người học việc mực", "Rare", "arcana.three_genres",
     "Lọ mực thủy tinh góc cạnh mang tia sao bốn cánh tượng trưng nghề chép sách.",
     "Mở khóa ít nhất 3 huy hiệu thể loại sách.",
     "Lọ mực vát cạnh có ngôi sao 4 cánh trên mặt mực", "Lọ đa giác cân + cổ lọ bo góc", "Mực ngang bên trong & sao 4 cánh tâm",
     "Plain faceted inkwell; zero school house badges or quill crests.", ["house_crest", "wand", "scar"], _a02),
    ("arcana_003_moonlit_index", "Mục lục dưới trăng", "Rare", "arcana.night_fantasy",
     "Tờ mục lục phân trang nằm dịu nhẹ dưới vầng trăng khuyết hình học.",
     "Hoàn thành phiên đọc Kỳ ảo vào buổi tối.",
     "Tờ mục lục 3 dòng soi bởi trăng khuyết trên góc phải", "Trang mục lục khung vuông nét 2px", "Trăng lưỡi liềm khuyết trên đỉnh phải",
     "Generic moon & catalog card motif; zero named lunar sect emblems.", ["celestial_house_seal"], _a03),
    ("arcana_004_roots_of_words", "Rễ của từ ngữ", "Rare", "arcana.literary_poetry",
     "Thân chữ vươn hai nhánh trên và ba nhánh rễ sâu cân xứng qua đường chân trời.",
     "Hoàn thành cả hai thể loại Văn học và Thơ.",
     "Cây đối xứng có nhánh và rễ tách hai phía mặt đất", "Đường trục chữ thập trung tâm", "Nhánh 45° phía trên & rễ đối xứng phía dưới",
     "Minimalist symmetrical root/branch geometry; zero copied mythic tree crest.", ["celtic_trademark_tree", "runic_ring"], _a04),
    ("arcana_005_clockwork_orbit", "Quỹ đạo bánh răng", "Heirloom", "arcana.sci_fantasy",
     "Bánh răng thiên văn tám chấu xuyên qua dải quỹ đạo nghiêng.",
     "Kết hợp hoàn thành sách Khoa học và Kỳ ảo.",
     "Bánh răng cơ khí kết hợp vòng ellipse quỹ đạo", "Vòng bánh răng 8 răng evenodd", "Vòng quỹ đạo nghiêng ôm ngang tâm",
     "Pure geometric cog and orbital ellipse; zero steampunk brand insignia.", ["trademark_compass", "franchise_cog"], _a05),
    ("arcana_006_hidden_stair", "Cầu thang khuất", "Rare", "arcana.five_collections",
     "Bốn bậc thang lên lặng lẽ ẩn bên trong khung cửa hẹp đầy khám phá.",
     "Khám phá tối thiểu 5 bộ sưu tập khác nhau.",
     "Khung cửa có bậc thang zig-zag dẫn lên vòm nhỏ", "Khung cửa đứng + bậc thang vuông góc", "Cung ánh sáng & kim cương phía trên",
     "Architectural stepped passage; zero moving-staircase school reference.", ["school_crest", "named_tower"], _a06),
    ("arcana_007_weathered_grimoire", "Sách cổ qua mùa", "Heirloom", "arcana.long_form",
     "Cuốn sách dày bốn góc bọc đồng bảo lưu tri thức bền vững qua nhiều mùa.",
     "Hoàn thành tác phẩm trường thiên dung lượng lớn.",
     "Bìa sách dày 4 góc khóa đồng & hình thoi chính tâm", "Bìa chữ nhật 2.4px + 4 góc vuông đặc", "Đường gáy & hình thoi khóa giữa bìa",
     "Sturdy generic codex binding; zero occult/franchise emblems or runes.", ["eye_symbol", "pentagram", "franchise_runes"], _a07),
    ("arcana_008_lantern_of_questions", "Đèn của câu hỏi", "Rare", "arcana.pop_science",
     "Chiếc đèn treo lăng trụ giữ ánh sao tò mò cho những câu hỏi mở rộng.",
     "Đạt mốc hoàn thành dòng sách Khoa học phổ thông.",
     "Đèn treo hình thang mang sao 4 cánh ở tâm", "Thân đèn hình thang + dây treo đỉnh", "Ngôi sao 4 cánh tỏa 2 tia ngang",
     "Simple geometric hanging lantern; zero named magical lamp IP.", ["genie_lamp", "trademark_lantern"], _a08),
    ("arcana_009_mirror_lake_page", "Hồ gương giữa trang", "Heirloom", "arcana.reread_literary",
     "Dãy núi trang sách phản chiếu đối xứng qua mặt hồ ngang thanh tĩnh.",
     "Đọc lại tác phẩm Văn học và chiêm nghiệm tầng nghĩa mới.",
     "Đỉnh núi đặc soi bóng đường viền rỗng dưới mặt hồ", "Đường chân trời chia đôi đối xứng", "Hình đặc trên & hình rỗng phản chiếu dưới",
     "Abstract mirrored mountain/page silhouette; zero named lake lore.", ["named_lake_sigil"], _a09),
    ("arcana_010_cloud_footbridge", "Cầu treo giữa mây", "Rare", "arcana.five_genres",
     "Nhịp cầu dây văng mảnh nối hai trụ tháp bắc qua tầng mây.",
     "Đọc trọn vẹn 5 thể loại sách đa dạng.",
     "Hai trụ cầu dây treo vòng cung bắc ngang tầng mây", "Hai cột đứng + dây văng parabol", "Ba dây treo đứng & dải mây đáy",
     "Generic suspension bridge silhouette; zero sky-kingdom IP markers.", ["branded_bridge_crest"], _a10),
    ("arcana_011_unwritten_room", "Căn phòng chưa viết", "Heirloom", "arcana.arcana_subset",
     "Góc phòng trống tối giản đặt khung trang nét đứt mời gọi chương sách chưa viết.",
     "Hoàn thành phân nhóm huy hiệu Kho Lưu Trữ Nguyên Bản.",
     "Góc phòng phối cảnh có ô khung nét đứt giữa tường", "Khung phòng vuông & 2 vạch góc đáy", "Ô khung nét đứt & viên kim cương tâm",
     "Minimalist perspective room geometry; zero named secret-room icon.", ["secret_chamber_snake", "franchise_door"], _a11),
    ("arcana_012_key_without_door", "Chìa khóa không cửa", "Rare", "arcana.magic_lock_quest",
     "Chiếc chìa khóa hình học phẳng với nhẫn tròn khoét rỗng và hai răng thẳng.",
     "Mở khóa nhiệm vụ Chuỗi Khóa Trang.",
     "Chìa khóa hình học hiện đại ngang giữa huy hiệu", "Vòng tay cầm evenodd + thân ngang 2.8px", "Hai răng lược vuông & kim cương tâm",
     "Modern geometric key silhouette; zero winged/ornate royal franchise keys.", ["winged_key", "royal_crest_key"], _a12),
    ("arcana_013_starling_ledger", "Sổ chim sao", "Rare", "arcana.twelve_books",
     "Cánh chim sải hình học bay giữa hai ngôi sao nhỏ trên sổ ghi thư viện.",
     "Hoàn thành 12 cuốn sách trong bộ sưu tập cá nhân.",
     "Cánh chim đa giác sắc nét giữa hai chấm sao", "Chim sải cánh tam giác khối đặc", "Hai sao 4 cánh nhỏ & đường nền đáy",
     "Geometric origami-like bird silhouette; zero mockingjay/house birds.", ["mockingbird_pin", "phoenix_crest"], _a13),
    ("arcana_014_silent_observatory", "Đài quan sát im lặng", "Heirloom", "arcana.science_scifi",
     "Mái vòm thiên văn hướng ống kính tĩnh lặng lên vì tinh tú phương xa.",
     "Hoàn thành các mốc sách Khoa học và Khoa học viễn tưởng.",
     "Vòm đài thiên văn có ống kính chéo hướng sao", "Khối bán nguyệt mái vòm + bệ ngang", "Ống kính chéo 3.2px & cửa nhỏ giữa",
     "Generic astronomical observatory dome; zero planetarium trademark.", ["named_observatory_logo"], _a14),
    ("arcana_015_book_beyond_map", "Cuốn sách ngoài bản đồ", "Heirloom", "arcana.landmark_milestone",
     "Hải trình nét đứt từ trang sách mở vươn vượt ra khỏi mép bản đồ cũ.",
     "Đạt cột mốc sưu tập huy hiệu Địa danh.",
     "Sách mở phóng tuyến đường đứt nét hướng ngôi sao ngoài bìa", "Sách mở đáy giữa", "Tuyến đường nét đứt vươn góc phải trên",
     "Abstract book and dotted route; zero real fantasy map names.", ["middle_earth_ring", "branded_compass"], _a15),
    ("arcana_016_archive_of_many_moons", "Kho lưu trữ nhiều trăng", "Unique", "arcana.master_collection",
     "Ba tuần trăng (khuyết, tròn, tàn) khắc trắng trên nền đá đen phía trên sách mở.",
     "Hoàn thành toàn bộ Kho Lưu Trữ Huyền Ảo & 5 nhóm thể loại.",
     "Bộ ba trăng khuyết-tròn-khuyết phía trên sách mở trên nền đen", "Sách mở nét trắng 2px trên nền đen #000", "Trăng tròn giữa kèm 2 trăng khuyết cân đối",
     "Celestial lunar trio geometry; 100% original IP-safe design.", ["named_moon_goddess_sigil"], _a16),
]

BADGES = [
    {
        "num": idx,
        "id": bid,
        "name": name,
        "rarity": rar,
        "slot": "room_furniture",
        "slot_types": ["room_furniture", "wall_small"],
        "theme_id": "theme_original_arcana",
        "theme_title": "Kho lưu trữ huyền ảo nguyên bản",
        "theme_num": "03",
        "category": "arcana",
        "unlock_rule_ref": rule,
        "unlock_story": story,
        "one_line_concept": concept,
        "visual_metaphor": metaphor,
        "primary_silhouette": p_sil,
        "secondary_detail": s_det,
        "negative_space": "Khoảng âm hình học rạch ròi giữ hình khối đọc tốt cả ở 1bpp 32px.",
        "ip_safety_note": ip_note,
        "avoid_list": avoid,
        "art_fn": fn,
    }
    for idx, (bid, name, rar, rule, concept, story, metaphor, p_sil, s_det, ip_note, avoid, fn) in enumerate(SPECS, start=1)
]
