# SPDX-License-Identifier: Apache-2.0
"""Theme 06: Địa danh thế giới (`theme_world_landmarks`, 20 IP-safe silhouettes per Spec §4.2)."""
from __future__ import annotations

from badge_core import (
    CHARCOAL,
    INK,
    PAPER,
    WASH,
    circle_ring_evenodd,
    el_circle,
    el_ellipse,
    el_line,
    el_path,
    el_poly,
    el_rect,
)


def _fg(inv: bool) -> str:
    return PAPER if inv else INK


def _mid(inv: bool) -> str:
    return WASH if inv else CHARCOAL


def _wl01(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Tháp Eiffel: converging lattice A-tower silhouette + arch base
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 21 48 Q 28 32 31 14 H 33 Q 36 32 43 48", fill="none", stroke=fg, sw=2.4),
        el_line(23, 38, 41, 38, stroke=fg, sw=2.0),
        el_line(27, 29, 37, 29, stroke=mid, sw=1.8),
        el_path("M 26 48 A 6 6 0 0 1 38 48", fill="none", stroke=fg, sw=2.0),
        el_line(16, 48, 48, 48, stroke=fg, sw=2.2),
    ]


def _wl02(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Colosseum: stepped elliptical tiered facade with clean alternating window arches
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 46 V 26 H 38 V 33 H 50 V 46 Z", fill="none", stroke=fg, sw=2.2),
        el_line(14, 36, 50, 36, stroke=mid, sw=1.6),
        el_path("M 18 46 V 41 A 2 2 0 0 1 22 41 V 46 M 26 46 V 41 A 2 2 0 0 1 30 41 V 46 M 34 46 V 41 A 2 2 0 0 1 38 41 V 46",
                fill="none", stroke=fg, sw=1.8),
        el_line(19, 31, 21, 31, stroke=mid, sw=2.0),
        el_line(26, 31, 28, 31, stroke=mid, sw=2.0),
        el_line(33, 31, 35, 31, stroke=mid, sw=2.0),
    ]


def _wl03(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Vạn Lý Trường Thành: crenelated stone parapet winding diagonally across twin hill curves
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 44 Q 24 27 33 35 T 50 21", fill="none", stroke=fg, sw=2.4),
        el_path("M 14 49 Q 24 33 33 41 T 50 27", fill="none", stroke=mid, sw=1.8),
        el_rect(20, 26, 7, 8, fill=fg),
        el_rect(42, 18, 7, 8, fill=fg),
    ]


def _wl04(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Taj Mahal: central onion-silhouette dome flanked by symmetric flanking minarets & mirror pool
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(22, 30, 20, 14, fill="none", stroke=fg, sw=2.0),
        el_path("M 24 30 C 23 23 28 19 32 16 C 36 19 41 23 40 30 Z", fill=fg),
        el_line(16, 24, 16, 44, stroke=fg, sw=2.2),
        el_line(48, 24, 48, 44, stroke=fg, sw=2.2),
        el_path("M 28 44 V 37 A 4 4 0 0 1 36 37 V 44", fill=fg),
        el_line(13, 47, 51, 47, stroke=mid, sw=2.0),
    ]


def _wl05(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Machu Picchu: stepped stone agricultural terraces beneath crisp pointed Andean peak
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(26, 30), (39, 17), (50, 34)], closed=False, fill="none", stroke=fg, sw=2.2),
        el_path("M 14 47 V 41 H 23 V 35 H 33 V 30", fill="none", stroke=fg, sw=2.2),
        el_line(14, 47, 50, 47, stroke=fg, sw=2.2),
        el_line(23, 41, 45, 41, stroke=mid, sw=1.8),
        el_line(33, 35, 48, 35, stroke=mid, sw=1.6),
    ]


def _wl06(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Nhà hát Opera Sydney: intersecting crisp geometric harbour shell sails above plinth
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 16 42 Q 18 24 29 22 L 26 42 Z", fill=fg),
        el_path("M 25 42 Q 28 19 41 18 L 36 42 Z", fill="none", stroke=fg, sw=2.2),
        el_path("M 36 42 Q 39 27 49 26 L 45 42 Z", fill=mid),
        el_line(13, 44, 51, 44, stroke=fg, sw=2.4),
        el_line(17, 48, 47, 48, stroke=mid, sw=1.4, dash="3 2"),
    ]


def _wl07(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Tượng Nữ thần Tự do: geometric stepped pedestal + raised torch arm & radiant 5-ray crown arc
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(23, 40, 18, 9, fill="none", stroke=fg, sw=2.2),
        el_poly([(27, 40), (29, 25), (35, 25), (37, 40)], closed=True, fill=fg),
        el_line(28, 28, 22, 17, stroke=fg, sw=2.6),
        el_circle(22, 15, 2.5, fill=fg),
        el_line(32, 18, 32, 22, stroke=mid, sw=1.8),
        el_line(37, 19, 34, 23, stroke=mid, sw=1.8),
        el_line(27, 19, 30, 23, stroke=mid, sw=1.8),
    ]


def _wl08(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Kim tự tháp Giza: bold overlapping desert pyramids + clean horizon & solar disc
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(13, 46), (28, 22), (43, 46)], closed=True, fill="none", stroke=fg, sw=2.4),
        el_poly([(33, 46), (43, 30), (51, 46)], closed=True, fill=fg),
        el_line(28, 22, 28, 46, stroke=mid, sw=1.5),
        el_circle(42, 20, 3.5, fill="none", stroke=mid, sw=1.8),
        el_line(12, 46, 52, 46, stroke=fg, sw=2.2),
    ]


def _wl09(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Cổng torii Kyoto: clean upturned double lintel beam balanced across twin vertical pillars
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 21 Q 32 24 50 21", fill="none", stroke=fg, sw=3.2),
        el_line(18, 29, 46, 29, stroke=fg, sw=2.2),
        el_line(22, 22, 22, 48, stroke=fg, sw=2.6),
        el_line(42, 22, 42, 48, stroke=fg, sw=2.6),
        el_line(32, 22, 32, 29, stroke=mid, sw=2.0),
        el_line(15, 48, 49, 48, stroke=mid, sw=1.8),
    ]


def _wl10(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Santorini: stepped cliff-side terrace blocks supporting twin crisp hemispherical domes
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 20 27 A 7 7 0 0 1 34 27 Z", fill=fg),
        el_path("M 35 32 A 5.5 5.5 0 0 1 46 32 Z", fill=mid),
        el_rect(17, 27, 20, 13, fill="none", stroke=fg, sw=2.0),
        el_rect(32, 32, 16, 15, fill="none", stroke=fg, sw=2.0),
        el_path("M 15 47 H 26 V 41 H 35", fill="none", stroke=fg, sw=2.0),
    ]


def _wl11(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Big Ben: slender Gothic-free geometric clock tower + circular dial + pointed spire
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(25, 25, 14, 24, fill="none", stroke=fg, sw=2.2),
        el_poly([(24, 25), (32, 13), (40, 25)], closed=True, fill=fg),
        el_circle(32, 32, 4.5, fill=fg),
        el_line(28, 41, 28, 47, stroke=mid, sw=1.6),
        el_line(32, 41, 32, 47, stroke=mid, sw=1.6),
        el_line(36, 41, 36, 47, stroke=mid, sw=1.6),
    ]


def _wl12(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Petra: monolithic rock-cut classical facade notched inside canyon walls
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(15, 16, 34, 32, rx=1, fill="none", stroke=fg, sw=2.2),
        el_poly([(22, 26), (32, 20), (42, 26)], closed=True, fill=fg),
        el_line(24, 27, 24, 46, stroke=fg, sw=2.0),
        el_line(29, 27, 29, 46, stroke=mid, sw=1.8),
        el_line(35, 27, 35, 46, stroke=mid, sw=1.8),
        el_line(40, 27, 40, 46, stroke=fg, sw=2.0),
        el_rect(30, 39, 4, 8, fill=fg),
    ]


def _wl13(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Angkor Wat: three-spire Khmer temple silhouette symmetrically reflected below a lotus-pond line
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(29, 34), (32, 16), (35, 34)], closed=True, fill=fg),
        el_poly([(19, 34), (22, 21), (25, 34)], closed=True, fill=fg),
        el_poly([(39, 34), (42, 21), (45, 34)], closed=True, fill=fg),
        el_rect(16, 34, 32, 6, fill="none", stroke=fg, sw=2.0),
        el_line(14, 42, 50, 42, stroke=fg, sw=2.0),
        el_line(19, 46, 45, 46, stroke=mid, sw=1.6, dash="4 2"),
    ]


def _wl14(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Niagara Falls: sweeping horseshoe cliff rim + crisp multi-line vertical water veil
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 23 Q 32 30 50 23", fill="none", stroke=fg, sw=2.6),
        el_line(18, 25, 18, 43, stroke=fg, sw=2.0),
        el_line(25, 27, 25, 44, stroke=mid, sw=2.0),
        el_line(32, 28, 32, 44, stroke=fg, sw=2.0),
        el_line(39, 27, 39, 44, stroke=mid, sw=2.0),
        el_line(46, 25, 46, 43, stroke=fg, sw=2.0),
        el_path("M 15 47 Q 32 50 49 47", fill="none", stroke=fg, sw=2.0),
    ]


def _wl15(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Núi Phú Sĩ: symmetrical volcanic cone cut cleanly via evenodd snow-cap notch + cloud lines
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path(
            "M 13 47 L 28 20 H 36 L 51 47 Z "
            "M 27 25 L 29 21.5 H 35 L 37 25 L 34 27.5 L 30 26 Z",
            fill=fg,
            evenodd=True,
        ),
        el_line(14, 36, 27, 36, stroke=mid, sw=2.0),
        el_line(38, 34, 50, 34, stroke=mid, sw=2.0),
    ]


def _wl16(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Tượng Chúa Cứu Thế: clean minimalist geometric figure silhouette with wide outstretched arms on cliff plinth
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(23, 48), (27, 39), (37, 39), (41, 48)], closed=True, fill="none", stroke=fg, sw=2.2),
        el_line(32, 21, 32, 39, stroke=fg, sw=3.2),
        el_line(16, 24, 48, 24, stroke=fg, sw=2.6),
        el_circle(32, 18, 2.8, fill=fg),
        el_line(15, 48, 49, 48, stroke=mid, sw=1.8),
    ]


def _wl17(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Alhambra: symmetric Moorish-inspired horseshoe triple arcade + geometric diamond tile frieze
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(15, 17, 34, 31, rx=2, fill="none", stroke=fg, sw=2.2),
        el_line(15, 25, 49, 25, stroke=mid, sw=1.6),
        el_path("M 20 48 V 36 A 4 4 0 0 1 28 36 V 48", fill="none", stroke=fg, sw=2.0),
        el_path("M 29 48 V 34 A 3 3 0 0 1 35 34 V 48", fill=fg),
        el_path("M 36 48 V 36 A 4 4 0 0 1 44 36 V 48", fill="none", stroke=fg, sw=2.0),
        el_line(20, 21, 44, 21, stroke=mid, sw=1.6, dash="2 2"),
    ]


def _wl18(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Cực quang phương Bắc: sweeping vertical curtain rays & undulating ribbon above rugged fjord peaks
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 15 24 Q 26 16 34 25 T 49 20", fill="none", stroke=fg, sw=2.4),
        el_line(19, 22, 19, 32, stroke=mid, sw=1.8),
        el_line(25, 19, 25, 31, stroke=fg, sw=2.0),
        el_line(31, 22, 31, 33, stroke=mid, sw=1.8),
        el_line(37, 25, 37, 34, stroke=fg, sw=2.0),
        el_line(43, 22, 43, 32, stroke=mid, sw=1.8),
        el_poly([(14, 48), (24, 35), (33, 42), (43, 34), (50, 48)], closed=True, fill=fg),
    ]


def _wl19(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Great Barrier Reef: layered geometric coral fan branches & surface ocean swell lines (zero specific fish)
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 21 Q 23 18 32 21 T 50 21", fill="none", stroke=mid, sw=1.8),
        el_line(24, 46, 24, 29, stroke=fg, sw=2.2),
        el_path("M 24 39 L 17 32 M 24 35 L 30 28", fill="none", stroke=fg, sw=2.0),
        el_line(39, 46, 39, 27, stroke=fg, sw=2.2),
        el_path("M 39 38 L 33 31 M 39 34 L 46 29", fill="none", stroke=fg, sw=2.0),
        el_line(14, 47, 50, 47, stroke=fg, sw=2.2),
    ]


def _wl20(inverted: bool = False, rarity: str = "Unique") -> list[str]:
    # Registan (#20 Unique on black obsidian tile -> inverted=True):
    # Carved white monumental pishtaq central portal arch flanked by twin symmetrical minarets
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(22, 22, 20, 26, fill="none", stroke=fg, sw=2.0),
        el_path("M 26 48 V 33 Q 32 25 38 33 V 48", fill="none", stroke=fg, sw=2.0),
        el_rect(15, 26, 5, 22, fill=fg),
        el_rect(44, 26, 5, 22, fill=fg),
        el_rect(14.5, 23, 6, 3, fill=mid),
        el_rect(43.5, 23, 6, 3, fill=mid),
        el_line(13, 48, 51, 48, stroke=fg, sw=2.0),
    ]


SPECS = [
    ("landmark_world_001_eiffel", "Tháp Eiffel", "Eiffel Tower", "Common",
     "Khung lưới tháp hội tụ thanh thoát đứng trên vòm chân cong, không dùng logo Paris.",
     "Tháp lưới chữ A hội tụ trên cung vòm đáy", "Hai đường cong hội tụ đỉnh 2.4px", "Hai thanh sàn ngang & vòm chân", _wl01),
    ("landmark_world_002_colosseum", "Colosseum", "Colosseum", "Common",
     "Vòng cung tầng giật bậc đặc trưng với hàng cửa vòm đều nhịp ở mặt tiền.",
     "Khối tường giật tầng kèm dãy cửa vòm La Mã", "Mặt cắt tường ba tầng nét 2.2px", "Ba cửa vòm dưới & ba khe trên", _wl02),
    ("landmark_world_003_great_wall", "Vạn Lý Trường Thành", "Great Wall", "Common",
     "Dải tường thành uốn lượn theo triền núi nối hai chòi canh hình vuông.",
     "Dải thành song song nối hai tháp canh trên núi", "Hai đường thành uốn 2.4px", "Hai chòi canh vuông đặc", _wl03),
    ("landmark_world_004_taj_mahal", "Taj Mahal", "Taj Mahal", "Heirloom",
     "Vòm củ hành trung tâm cân xứng cùng hai tháp thanh mảnh hai bên.",
     "Mái vòm trung tâm đối xứng giữa hai tháp mảnh", "Mái vòm giọt nước đặc tâm", "Cửa vòm lớn & hai tháp đối xứng", _wl04),
    ("landmark_world_005_machu_picchu", "Machu Picchu", "Machu Picchu", "Rare",
     "Những bậc đá cổ giật cấp ngay dưới bóng đỉnh núi nhọn vùng Andes.",
     "Bậc thang đá cổ dưới chân đỉnh núi nhọn", "Đường bậc thang 3 cấp nét 2.2px", "Đỉnh tam giác núi phía sau", _wl05),
    ("landmark_world_006_sydney_opera", "Nhà hát Opera Sydney", "Sydney Opera House", "Rare",
     "Ba cánh buồm vỏ sò giao nhau thanh nhã trên bệ cảng phẳng.",
     "Ba cánh buồm vỏ sò xếp lớp trên bệ ngang", "Ba khối buồm cong đặc-rỗng-xám", "Bệ cảng ngang & vạch sóng dưới", _wl06),
    ("landmark_world_007_statue_liberty", "Tượng Nữ thần Tự do", "Statue of Liberty", "Common",
     "Khối bệ đá hình học nâng cánh tay cầm đuốc cùng ba tia vương miện tối giản.",
     "Tượng giơ ngọn đuốc trên bệ vuông & 3 tia đỉnh", "Thân tam giác vươn trên bệ chữ nhật", "Cánh tay nâng đuốc & 3 tia tỏa", _wl07),
    ("landmark_world_008_pyramids", "Kim tự tháp Giza", "Pyramids of Giza", "Common",
     "Hai khối kim tự tháp tam giác chồng lớp dưới vầng mặt trời sa mạc.",
     "Hai kim tự tháp tam giác lớn nhỏ sát đường chân trời", "Kim tự tháp lớn rỗng & nhỏ đặc", "Vòng mặt trời nhỏ góc phải", _wl08),
    ("landmark_world_009_kyoto_gate", "Cổng torii Kyoto", "Kyoto Torii Gate", "Fine",
     "Hai thanh xà ngang vươn nhẹ tựa lên hai cột trụ đỏ đen giản dị.",
     "Cổng hai thanh ngang trên hai cột trụ đối xứng", "Xà đỉnh cong 3.2px & hai trụ 2.6px", "Thanh đỡ phụ & nhịp nối giữa", _wl09),
    ("landmark_world_010_santorini", "Santorini", "Santorini Coast", "Fine",
     "Cặp mái vòm tròn đặt trên những khối nhà bậc thang ven dốc biển.",
     "Hai mái vòm tròn trắng đen trên khối bậc thang", "Hai mái vòm bán nguyệt đặc & xám", "Đường bậc dốc đi lên ven nhà", _wl10),
    ("landmark_world_011_big_ben", "Big Ben", "Elizabeth Tower / Big Ben", "Rare",
     "Tháp đồng hồ thanh mảnh mang mặt số tròn và mái chóp nhọn cổ điển.",
     "Tháp đồng hồ đứng với mặt tròn & đỉnh nhọn", "Thân tháp chữ nhật & mái chóp đặc", "Mặt đồng hồ tròn & 3 ô cửa dọc", _wl11),
    ("landmark_world_012_petra", "Petra", "Petra Rock Facade", "Fine",
     "Mặt tiền khắc đá hẹp nằm gọn trong khung vách đá sa thạch.",
     "Mặt tiền cột cổ khắc gọn giữa khối vách đá", "Khung vách đá ngoài + mái tam giác", "4 trụ cột đứng & cửa tối tâm", _wl12),
    ("landmark_world_013_angkor", "Angkor Wat", "Angkor Wat", "Heirloom",
     "Ba ngọn tháp thuôn vút đối xứng soi bóng xuống hồ sen phía trước.",
     "Ba đỉnh tháp nhọn trên dãy hành lang soi mặt nước", "3 tháp tam giác thuôn đặc 3-1-3", "Bệ hành lang & mặt hồ đứt nét", _wl13),
    ("landmark_world_014_niagara", "Niagara Falls", "Niagara Falls", "Common",
     "Mép thác cong rộng đổ năm dòng nước thẳng đứng xuống vũng sương.",
     "Dải thác rộng 5 dòng thẳng trên lòng hồ cong", "Mép vực cong nét dày 2.6px", "5 vạch thác đứng cách đều", _wl14),
    ("landmark_world_015_mount_fuji", "Núi Phú Sĩ", "Mount Fuji", "Common",
     "Hình nón núi cân đối phủ chỏm tuyết trắng cắt qua hai dải mây ngang.",
     "Núi chóp tuyết cắt ngang dải mây yên tĩnh", "Khối nón đặc cắt đầu phẳng", "Chỏm tuyết trắng & 2 dải mây", _wl15),
    ("landmark_world_016_christ_redeemer", "Tượng Chúa Cứu Thế", "Christ the Redeemer", "Fine",
     "Hình khối tối giản dang rộng hai tay đứng trên bệ núi đá cao, không trace chi tiết tượng.",
     "Hình khối giang tay cân đối trên bệ đá", "Trụ đứng & thanh ngang dang tay", "Bệ núi hình thang đáy", _wl16),
    ("landmark_world_017_alhambra", "Alhambra", "Alhambra", "Rare",
     "Ba nhịp vòm uốn cung hài hòa dưới dải hoa văn gạch đối xứng.",
     "Ba cửa vòm cung dưới dải trang trí phẳng", "Khung tường ngoài & 3 cửa vòm", "Cửa giữa đặc tách hai cửa hai bên", _wl17),
    ("landmark_world_018_aurora_north", "Cực quang phương Bắc", "Aurora Borealis", "Heirloom",
     "Dải ánh sáng rèm dọc uốn lượn phía trên hai ngọn núi fjord phương Bắc.",
     "Dải sóng ánh sáng rủ sọc phía trên dãy núi đen", "Dải sóng lượn trên & núi đặc dưới", "5 tia đứng song song tạo hiệu ứng rèm", _wl18),
    ("landmark_world_019_great_barrier", "Great Barrier Reef", "Great Barrier Reef", "Fine",
     "Hai cụm san hô phân nhánh hình học nằm dưới làn sóng đại dương, không vẽ loài cụ thể.",
     "Hai nhánh san hô đối xứng dưới mặt sóng", "Hai thân nhánh san hô chữ Y", "Đường sóng mặt biển phía trên", _wl19),
    ("landmark_world_020_uzbek_registan", "Registan", "Registan Square", "Unique",
     "Tam vòm cổng lớn và cặp tháp góc khắc trắng sắc sảo trên nền đá đen.",
     "Cổng vòm trung tâm & hai tháp bên trên nền #000", "Khối cổng chính kèm vòm nhọn", "Hai tháp đứng đặc cân hai cạnh", _wl20),
]

BADGES = [
    {
        "num": idx,
        "id": bid,
        "name": name_vi,
        "display_name_vi": name_vi,
        "display_name_en": name_en,
        "region": "world",
        "rarity": rar,
        "slot": "landmark_token",
        "slot_types": ["landmark_token", "wall_small", "shelf_small"],
        "theme_id": "theme_world_landmarks",
        "theme_title": "Địa danh thế giới",
        "theme_num": "06",
        "category": "landmark",
        "generic_cue": concept,
        "silhouette_notes": f"{metaphor}; nét chính >=2.0px đọc rõ ở 48px 1bpp.",
        "avoid_notes": "Không dùng logo du lịch địa phương hay hình trace từ ảnh bản quyền.",
        "unlock_rule_ref": f"landmark.world.quest_{idx:02d}",
        "unlock_story": f"Mở khóa bằng hành trình đọc sách gắn với biểu tượng văn hóa {name_vi} (deterministic, không loot ngẫu nhiên).",
        "one_line_concept": concept,
        "visual_metaphor": metaphor,
        "primary_silhouette": p_sil,
        "secondary_detail": s_det,
        "negative_space": "Đường cung vòm & cạnh núi dùng khoảng âm rạch ròi giữ hình tốt khi lượng tử 1bpp.",
        "ip_safety_note": "Original geometric silhouette from public architectural geometry; zero trade dress or copied logos.",
        "avoid_list": ["city_tourism_logo", "photo_trace", "trademark_emblem"],
        "art_fn": fn,
    }
    for idx, (bid, name_vi, name_en, rar, concept, metaphor, p_sil, s_det, fn) in enumerate(SPECS, start=1)
]
