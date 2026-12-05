# SPDX-License-Identifier: Apache-2.0
"""Theme 05: Địa danh Việt Nam (`theme_vietnam_landmarks`, 20 IP-safe silhouettes per Spec §4.1)."""
from __future__ import annotations

from badge_core import (
    CHARCOAL,
    INK,
    PAPER,
    WASH,
    diamond,
    el_circle,
    el_line,
    el_path,
    el_poly,
    el_rect,
)


def _fg(inv: bool) -> str:
    return PAPER if inv else INK


def _mid(inv: bool) -> str:
    return WASH if inv else CHARCOAL


def _vn01(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Vịnh Hạ Long: 3 layered limestone karsts + horizontal ripple water lines
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(14, 39), (20, 24), (27, 29), (32, 19), (39, 28), (44, 22), (50, 39)], closed=True, fill=fg),
        el_line(13, 42, 51, 42, stroke=fg, sw=2.0),
        el_line(17, 46, 47, 46, stroke=mid, sw=1.8),
        el_line(23, 50, 41, 50, stroke=mid, sw=1.4),
    ]


def _vn02(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Hồ Hoàn Kiếm: curved lake enclosure + 3-tier abstract Tortoise Tower silhouette
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(26, 31, 12, 8, fill="none", stroke=fg, sw=2.0),
        el_rect(28, 25, 8, 6, fill="none", stroke=fg, sw=1.8),
        el_poly([(26, 25), (32, 19), (38, 25)], closed=True, fill=fg),
        el_line(20, 39, 44, 39, stroke=fg, sw=2.2),
        el_path("M 14 44 Q 32 49 50 44", fill="none", stroke=mid, sw=1.8),
        el_path("M 18 49 Q 32 52 46 49", fill="none", stroke=mid, sw=1.4),
    ]


def _vn03(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Quần thể Cố đô Huế: wide citadel bastion + dual-tier pitched palace roofs + 3 arched gates
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(14, 34, 36, 13, fill="none", stroke=fg, sw=2.2),
        el_path("M 21 47 V 40 A 3 3 0 0 1 27 40 V 47", fill="none", stroke=fg, sw=1.8),
        el_path("M 29 47 V 39 A 3 3 0 0 1 35 39 V 47", fill="none", stroke=fg, sw=1.8),
        el_path("M 37 47 V 40 A 3 3 0 0 1 43 40 V 47", fill="none", stroke=fg, sw=1.8),
        el_poly([(18, 34), (24, 27), (40, 27), (46, 34)], closed=True, fill="none", stroke=fg, sw=2.0),
        el_poly([(23, 27), (32, 20), (41, 27)], closed=True, fill=fg),
    ]


def _vn04(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Phố cổ Hội An: low shophouse tiled roof ridge + geometric hanging octagon lantern
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(13, 27), (32, 17), (51, 27)], closed=True, fill="none", stroke=fg, sw=2.2),
        el_line(16, 48, 16, 27, stroke=mid, sw=1.8),
        el_line(48, 48, 48, 27, stroke=mid, sw=1.8),
        el_line(32, 22, 32, 27, stroke=fg, sw=1.8),
        el_rect(26, 27, 12, 14, rx=5, fill=fg),
        el_line(32, 41, 32, 47, stroke=fg, sw=2.0),
        el_line(14, 49, 50, 49, stroke=fg, sw=2.0),
    ]


def _vn05(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Thánh địa Mỹ Sơn: stylized stepped Cham brick sanctuary spire silhouette
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(21, 37, 22, 11, fill="none", stroke=fg, sw=2.2),
        el_rect(24, 29, 16, 8, fill="none", stroke=fg, sw=2.0),
        el_rect(27, 22, 10, 7, fill="none", stroke=fg, sw=1.8),
        el_poly([(28, 22), (32, 15), (36, 22)], closed=True, fill=fg),
        el_rect(29, 41, 6, 7, fill=fg),
        el_line(14, 48, 50, 48, stroke=mid, sw=2.0),
    ]


def _vn06(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Phong Nha — Kẻ Bàng: wide cavern arch framing tiered stalactite formations & subterranean water
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 15 47 V 31 A 17 17 0 0 1 49 31 V 47", fill="none", stroke=fg, sw=2.4),
        el_poly([(22, 19), (25, 29), (28, 21), (32, 33), (36, 20), (39, 28), (42, 21)], closed=False, fill="none", stroke=fg, sw=2.0),
        el_line(14, 44, 50, 44, stroke=mid, sw=1.8),
        el_line(19, 48, 45, 48, stroke=mid, sw=1.5),
    ]


def _vn07(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Ruộng bậc thang Sa Pa: 5 rising terraced contour bands ascending toward hillside peak
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(14, 29), (25, 19), (38, 25), (50, 17)], closed=False, fill="none", stroke=fg, sw=2.0),
        el_path("M 14 34 Q 32 28 50 31", fill="none", stroke=fg, sw=2.2),
        el_path("M 14 39 Q 32 34 50 37", fill="none", stroke=mid, sw=2.0),
        el_path("M 14 44 Q 32 40 50 43", fill="none", stroke=fg, sw=2.2),
        el_path("M 14 49 Q 32 46 50 49", fill="none", stroke=mid, sw=2.0),
    ]


def _vn08(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Fansipan: bold pyramidal alpine peak capped with summit beacon & a clean horizontal cloud band
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(13, 47), (32, 18), (51, 47)], closed=True, fill="none", stroke=fg, sw=2.4),
        el_poly([(25, 29), (32, 18), (39, 29)], closed=True, fill=fg),
        el_line(32, 13, 32, 18, stroke=fg, sw=2.0),
        el_line(14, 37, 27, 37, stroke=mid, sw=2.0),
        el_line(36, 34, 50, 34, stroke=mid, sw=2.0),
    ]


def _vn09(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Tràng An: twin steep limestone cliffs framing a winding S-curve river ribbon
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(14, 46), (17, 22), (24, 22), (28, 36)], closed=True, fill=fg),
        el_poly([(36, 36), (40, 19), (47, 19), (50, 46)], closed=True, fill=fg),
        el_path("M 26 49 Q 35 42 29 35 Q 24 29 33 23", fill="none", stroke=mid, sw=2.2),
        el_line(13, 47, 51, 47, stroke=fg, sw=2.0),
    ]


def _vn10(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Cầu Vàng: bold sweeping bridge deck arc supported by two abstract stylized palm columns
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 27 Q 32 19 50 27", fill="none", stroke=fg, sw=3.2),
        el_path("M 14 31 Q 32 23 50 31", fill="none", stroke=mid, sw=1.5),
        el_poly([(22, 48), (22, 32), (28, 28), (28, 48)], closed=True, fill=fg),
        el_poly([(36, 48), (36, 28), (42, 32), (42, 48)], closed=True, fill=fg),
        el_line(14, 48, 50, 48, stroke=fg, sw=2.0),
    ]


def _vn11(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Cầu Rồng Đà Nẵng: bold sinusoidal bridge spine with geometric arch ribs & minimal scale notch
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 14 34 Q 23 21 32 32 T 50 28", fill="none", stroke=fg, sw=2.8),
        el_line(13, 39, 51, 39, stroke=fg, sw=2.2),
        el_poly([(46, 24), (52, 27), (47, 31)], closed=True, fill=fg),
        el_line(21, 39, 21, 46, stroke=mid, sw=2.0),
        el_line(43, 39, 43, 46, stroke=mid, sw=2.0),
        el_line(16, 47, 48, 47, stroke=mid, sw=1.4, dash="3 2"),
    ]


def _vn12(inverted: bool = False, rarity: str = "Rare") -> list[str]:
    # Tháp Bitexco: clean tapered lotus-spire tower + cantilevered geometric skydeck ring (no brand logo)
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(25, 48), (28, 16), (37, 20), (39, 48)], closed=True, fill="none", stroke=fg, sw=2.2),
        el_line(36, 25, 49, 25, stroke=fg, sw=2.8),
        el_line(29, 32, 37, 32, stroke=mid, sw=1.5),
        el_line(28, 39, 38, 39, stroke=mid, sw=1.5),
        el_line(17, 48, 47, 48, stroke=fg, sw=2.4),
    ]


def _vn13(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Chùa Một Cột: single central stone pillar lifting a balanced upturned lotus pavilion
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_line(32, 33, 32, 49, stroke=fg, sw=3.6),
        el_line(24, 49, 40, 49, stroke=fg, sw=2.2),
        el_rect(22, 26, 20, 7, rx=1, fill="none", stroke=fg, sw=2.0),
        el_poly([(16, 26), (32, 16), (48, 26)], closed=True, fill=fg),
        el_line(20, 35, 25, 33, stroke=mid, sw=1.6),
        el_line(44, 35, 39, 33, stroke=mid, sw=1.6),
    ]


def _vn14(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Đồng bằng sông Cửu Long: branching river fork curves + sleek crescent sampan boat
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_path("M 15 19 Q 28 28 50 24", fill="none", stroke=mid, sw=1.8),
        el_path("M 14 33 Q 32 30 50 38", fill="none", stroke=fg, sw=2.0),
        el_path("M 22 39 L 42 39 L 37 45 H 27 Z", fill=fg),
        el_path("M 15 49 Q 32 46 49 49", fill="none", stroke=mid, sw=1.6),
    ]


def _vn15(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Côn Đảo: rugged headland cape topped by a clean coastal lighthouse beam
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(27, 42), (29, 22), (35, 22), (37, 42)], closed=True, fill="none", stroke=fg, sw=2.2),
        el_rect(28, 17, 8, 5, fill=fg),
        el_line(16, 17, 25, 19, stroke=mid, sw=1.8),
        el_line(39, 19, 48, 17, stroke=mid, sw=1.8),
        el_poly([(14, 48), (22, 41), (42, 41), (50, 48)], closed=True, fill=fg),
    ]


def _vn16(inverted: bool = False, rarity: str = "Common") -> list[str]:
    # Phú Quốc: calm island ridge silhouette resting above two single-stroke ocean swells
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(16, 35), (27, 24), (35, 28), (43, 25), (49, 35)], closed=True, fill=fg),
        el_circle(21, 20, 3.2, fill="none", stroke=mid, sw=1.8),
        el_path("M 14 40 Q 23 36 32 40 T 50 40", fill="none", stroke=fg, sw=2.0),
        el_path("M 17 46 Q 25 43 32 46 T 47 46", fill="none", stroke=mid, sw=1.6),
    ]


def _vn17(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Thác Bản Giốc: two stepped highland cliff shelves spilling 4 crisp vertical waterfall ribbons
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(14, 24), (30, 24), (34, 30), (50, 30)], closed=False, fill="none", stroke=fg, sw=2.4),
        el_line(19, 24, 19, 44, stroke=fg, sw=2.2),
        el_line(25, 24, 25, 44, stroke=mid, sw=2.2),
        el_line(37, 30, 37, 45, stroke=fg, sw=2.2),
        el_line(43, 30, 43, 45, stroke=mid, sw=2.2),
        el_line(14, 48, 50, 48, stroke=fg, sw=2.0),
    ]


def _vn18(inverted: bool = False, rarity: str = "Fine") -> list[str]:
    # Ga Đà Lạt: distinctive three-peak pointed alpine gables + converging perspective rail tracks
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_poly([(14, 34), (20, 22), (26, 34), (32, 18), (38, 34), (44, 22), (50, 34)],
                closed=False, fill="none", stroke=fg, sw=2.2),
        el_line(14, 34, 50, 34, stroke=fg, sw=2.0),
        el_line(25, 38, 17, 49, stroke=fg, sw=2.2),
        el_line(39, 38, 47, 49, stroke=fg, sw=2.2),
        el_line(22, 42, 42, 42, stroke=mid, sw=1.6),
        el_line(19, 46, 45, 46, stroke=mid, sw=1.6),
    ]


def _vn19(inverted: bool = False, rarity: str = "Heirloom") -> list[str]:
    # Hoàng thành Thăng Long: central triple-arch gate tower crowned by abstract geometric flagpole
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(14, 33, 36, 15, fill="none", stroke=fg, sw=2.2),
        el_path("M 21 48 V 41 A 3 3 0 0 1 27 41 V 48", fill=fg),
        el_path("M 29 48 V 39 A 3 3 0 0 1 35 39 V 48", fill=fg),
        el_path("M 37 48 V 41 A 3 3 0 0 1 43 41 V 48", fill=fg),
        el_rect(25, 24, 14, 9, fill="none", stroke=fg, sw=2.0),
        el_line(32, 14, 32, 24, stroke=fg, sw=2.2),
        el_poly([(32, 14), (42, 17), (32, 20)], closed=True, fill=mid),
    ]


def _vn20(inverted: bool = False, rarity: str = "Unique") -> list[str]:
    # Tháp Bà Po Nagar (#20 Unique on black obsidian tile -> inverted=True):
    # Carved white tiered brick tower rising cleanly above coastal horizon line
    fg, mid = _fg(inverted), _mid(inverted)
    return [
        el_rect(22, 34, 20, 13, fill="none", stroke=fg, sw=2.0),
        el_rect(25, 26, 14, 8, fill="none", stroke=fg, sw=1.8),
        el_rect(28, 20, 8, 6, fill="none", stroke=fg, sw=1.8),
        el_poly([(28, 20), (32, 13), (36, 20)], closed=True, fill=fg),
        el_rect(29, 39, 6, 8, fill=fg),
        el_line(14, 49, 50, 49, stroke=mid, sw=1.8),
    ]


SPECS = [
    ("landmark_vn_001_ha_long", "Vịnh Hạ Long", "Ha Long Bay", "Common",
     "Ba lớp đảo đá vôi vươn trên mặt nước phẳng biểu trưng vùng vịnh di sản.",
     "Ba tầng khối núi đá vôi & hai vạch sóng nước", "Chuỗi 3 đỉnh núi đặc rẽ tầng", "Ba đường chân trời nước phân lớp", _vn01),
    ("landmark_vn_002_hoan_kiem", "Hồ Hoàn Kiếm", "Hoan Kiem Lake", "Common",
     "Vòng nước êm đềm ôm lấy dáng tháp ba tầng tối giản soi bóng.",
     "Tháp rùa 3 tầng soi mặt hồ cong đôi", "Tháp hai tầng + mái chóp tam giác", "Hai nét hồ cong dịu dưới bệ tháp", _vn02),
    ("landmark_vn_003_hue_citadel", "Quần thể Cố đô Huế", "Hue Imperial Citadel", "Fine",
     "Ba cửa vòm thành lũy cùng hai tầng mái lầu cổ kính cân đối.",
     "Cổng thành 3 vòm & lầu hai tầng mái", "Khối thành ba vòm đối xứng", "Hai tầng mái vút cân tâm", _vn03),
    ("landmark_vn_004_hoi_an", "Phố cổ Hội An", "Hoi An Ancient Town", "Common",
     "Mái ngói phố cổ ôm chiếc đèn lồng tròn hình học đặc trưng.",
     "Mái nhà cổ treo đèn lồng hình học tâm", "Mái tam giác rộng nét 2.2px", "Đèn lồng đặc treo cân trục giữa", _vn04),
    ("landmark_vn_005_my_son", "Thánh địa Mỹ Sơn", "My Son Sanctuary", "Fine",
     "Nhịp tháp gạch ba tầng thu nhỏ vút lên từ bệ đá cổ.",
     "Tháp gạch giật cấp ba tầng & cửa vòm vuông", "Ba khối tháp thu dần lên đỉnh", "Chóp tam giác đặc & cửa tháp", _vn05),
    ("landmark_vn_006_phong_nha", "Phong Nha — Kẻ Bàng", "Phong Nha - Ke Bang", "Common",
     "Vòm hang đá rộng lớn ôm nhũ đá buông trên dòng sông ngầm.",
     "Vòm hang lớn với dải nhũ đá & mặt nước", "Cung tròn vòm hang r=17px", "Đường răng nhũ đá & hai nét nước", _vn06),
    ("landmark_vn_007_sapa", "Ruộng bậc thang Sa Pa", "Sa Pa Terraces", "Fine",
     "Năm dải bậc thang uốn lượn tăng dần nhịp điệu vùng cao Tây Bắc.",
     "Năm tầng ruộng cong xếp nhịp theo sườn núi", "Sườn núi gấp khúc đỉnh trên", "Bốn dải cong bậc thang song song", _vn07),
    ("landmark_vn_008_fansipan", "Fansipan", "Fansipan Peak", "Fine",
     "Đỉnh núi tam giác cao vút vén qua dải mây ngang.",
     "Đỉnh tam giác & cột mốc cắt qua 2 dải mây", "Tam giác núi cao 2.4px + đỉnh đặc", "Hai dải mây ngang phân tầng cao", _vn08),
    ("landmark_vn_009_trang_an", "Tràng An", "Trang An Landscape", "Rare",
     "Hai vách núi dựng đứng ôm dòng sông uốn lượn qua thung lũng.",
     "Núi đá đôi đứng kẹp dòng sông chữ S", "Hai khối vách đá đặc hai bên", "Dòng sông uốn lượn chính giữa", _vn09),
    ("landmark_vn_010_ba_na", "Cầu Vàng", "Golden Bridge", "Heirloom",
     "Nhịp cầu cong nâng trên hai trụ bàn tay cách điệu hình học hoàn toàn không sao chép logo du lịch.",
     "Nhịp cầu cung cong trên hai trụ cách điệu", "Cung cầu 3.2px uốn cong rộng", "Hai trụ đỡ hình học vững chắc", _vn10),
    ("landmark_vn_011_dragon_bridge", "Cầu Rồng Đà Nẵng", "Dragon Bridge Da Nang", "Rare",
     "Dải sóng cầu uốn lượn qua mặt sông cùng vây tam giác tối giản.",
     "Nhịp cầu sóng đôi bắc ngang hai trụ sông", "Sóng cầu uốn lượn 2.8px", "Thanh mặt cầu & hai trụ đứng", _vn11),
    ("landmark_vn_012_bitexco", "Tháp Bitexco", "Bitexco Financial Tower", "Rare",
     "Trục tháp thuôn vút kèm phần sân đỗ hình học tối giản không logo thương mại.",
     "Tháp vát chéo với bệ nhô ngang đặc trưng", "Khối tháp vát nghiêng nét 2.2px", "Thanh nhô ngang 2.8px & tầng kính", _vn12),
    ("landmark_vn_013_lotusseed", "Chùa Một Cột", "One Pillar Pagoda", "Fine",
     "Một trụ đá trung tâm nâng mái đình cong thanh nhã trên mặt nước.",
     "Cột trụ đơn nâng ngôi điện & mái tam giác", "Trụ đứng 3.6px chính tâm", "Điện vuông & mái chóp đặc", _vn13),
    ("landmark_vn_014_mekong_delta", "Đồng bằng sông Cửu Long", "Mekong Delta", "Common",
     "Nhánh sông chẻ êm ả cùng con thuyền nhỏ lướt trên sóng.",
     "Nhánh sông rẽ đôi & bóng thuyền tam bản", "Đường nhánh sông chụm về hạ lưu", "Thân thuyền đặc tối giản nét gọn", _vn14),
    ("landmark_vn_015_con_dao", "Côn Đảo", "Con Dao Islands", "Common",
     "Mũi đảo đá nhô ra biển với ngọn hải đăng rọi tia sáng hai phía.",
     "Hải đăng đứng trên mũi đảo hai dải sáng", "Thân hải đăng thuôn + chỏm đèn đặc", "Mũi đá đảo & hai tia sáng ngang", _vn15),
    ("landmark_vn_016_phu_quoc", "Phú Quốc", "Phu Quoc Island", "Common",
     "Đường chân trời đảo xanh nổi trên hai nhịp sóng biển đơn nét.",
     "Dải núi đảo & hai đường sóng hình sin", "Đường đỉnh đảo đặc giữa khung", "Hai lớp sóng biển lượn đều", _vn16),
    ("landmark_vn_017_ban_gioc", "Thác Bản Giốc", "Ban Gioc Waterfall", "Fine",
     "Hai tầng vách đá đổ bốn dòng thác trắng dọc đều xuống mặt hồ.",
     "Thác hai bậc bốn dải nước song song", "Bờ vách đá gãy bậc trên cao", "4 vạch thác đứng dọc rõ tách bạch", _vn17),
    ("landmark_vn_018_dalat_station", "Ga Đà Lạt", "Da Lat Railway Station", "Fine",
     "Ba chóp mái nhọn đặc trưng hội tụ về đường ray hướng xa.",
     "Ba đỉnh mái nhọn & hai ray tàu hội tụ", "Ba mái tam giác liền nhịp", "Đường ray chữ V & thanh tà vẹt", _vn18),
    ("landmark_vn_019_thang_long", "Hoàng thành Thăng Long", "Imperial Citadel of Thang Long", "Heirloom",
     "Cổng thành ba vòm nâng lầu trung tâm và cột cờ tối giản đầy uy nghi.",
     "Thành ba cửa vòm & cột cờ đỉnh cao", "Khối tường thành + 3 cửa vòm đặc", "Lầu gác & cột cờ dựng thẳng", _vn19),
    ("landmark_vn_020_nhatrang_tower", "Tháp Bà Po Nagar", "Po Nagar Cham Towers", "Unique",
     "Tháp gạch Chăm ba tầng khắc trắng sắc nét trên nền đá đen di sản.",
     "Tháp Po Nagar khắc âm bản trắng trên nền #000", "Ba tầng tháp Chăm thuôn gọn lên đỉnh", "Cửa tháp âm bản & đường chân trời", _vn20),
]

BADGES = [
    {
        "num": idx,
        "id": bid,
        "name": name_vi,
        "display_name_vi": name_vi,
        "display_name_en": name_en,
        "region": "vietnam",
        "rarity": rar,
        "slot": "landmark_token",
        "slot_types": ["landmark_token", "wall_small", "shelf_small"],
        "theme_id": "theme_vietnam_landmarks",
        "theme_title": "Địa danh Việt Nam",
        "theme_num": "05",
        "category": "landmark",
        "generic_cue": concept,
        "silhouette_notes": f"{metaphor}; nét chính >=2.0px đọc rõ ở 48px 1bpp.",
        "avoid_notes": "Không trace ảnh du lịch, không sao chép logo địa phương hay thương hiệu tòa nhà.",
        "unlock_rule_ref": f"landmark.vn.quest_{idx:02d}",
        "unlock_story": f"Mở khóa bằng hành trình đọc sách gắn với di sản {name_vi} (deterministic, không loot ngẫu nhiên).",
        "one_line_concept": concept,
        "visual_metaphor": metaphor,
        "primary_silhouette": p_sil,
        "secondary_detail": s_det,
        "negative_space": "Đường chân trời và cửa vòm tách bạch giúp silhouette kiến trúc giữ nguyên hình khối khi in 1bpp.",
        "ip_safety_note": "Original geometric silhouette from public architectural traits; zero tourism logos or photo tracing.",
        "avoid_list": ["tourism_logo", "photo_trace", "trademark_skyline_badge"],
        "art_fn": fn,
    }
    for idx, (bid, name_vi, name_en, rar, concept, metaphor, p_sil, s_det, fn) in enumerate(SPECS, start=1)
]
