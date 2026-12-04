#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generate versioned content/items_v1.json and compact C .rodata table z_content_pack_data.h
from the 5-theme / 100-item catalogue in zEink/zOnhand-FW-SPEC.md Appendix A.
"""
from __future__ import annotations

import json
import zlib
from pathlib import Path

TOOLS_DIR = Path(__file__).resolve().parent
FW_ROOT = TOOLS_DIR.parent
JSON_OUT = FW_ROOT / "content/items_v1.json"
H_OUT = FW_ROOT / "main/ink/core/z_content_pack_data.h"

THEMES = [
    ("theme_morning_desk", "Bàn đọc buổi sớm", "Ánh sáng sớm qua rèm mỏng, tách trà ấm và trang sách mở."),
    ("theme_rain_library", "Thư viện mưa", "Tiếng mưa bên ô cửa kính mờ, kệ gỗ sẫm và thẻ mượn cũ."),
    ("theme_old_bookshop", "Tiệm sách cũ", "Mùi giấy cũ, con dấu cao su, dây buộc sách và máy in chữ."),
    ("theme_night_train", "Chuyến tàu đêm", "Toa tàu khuya 00:17, ánh đèn bàn nhỏ và sân ga lướt qua."),
    ("theme_between_pages_garden", "Khu vườn giữa trang", "Lá ép giữa trang, chậu đất nung và lối nhỏ yên tĩnh."),
]

RARITY_ENUM = {
    "common": ("Z_RARITY_COMMON", 0),
    "fine": ("Z_RARITY_FINE", 1),
    "rare": ("Z_RARITY_RARE", 2),
    "heirloom": ("Z_RARITY_HEIRLOOM", 3),
    "unique": ("Z_RARITY_UNIQUE", 4),
}

REVEAL_PROFILE = {
    "common": ("R0", 2),
    "fine": ("R1", 3),
    "rare": ("R2", 4),
    "heirloom": ("R3", 5),
    "unique": ("R4", 5),
}

SLOT_ENUM = {
    "desk_surface": 0,
    "desk_small": 1,
    "desk_surface_large": 2,
    "book_stack": 3,
    "book_stack_large": 4,
    "wall_small": 5,
    "wall_large": 6,
    "room_furniture": 7,
    "room_furniture_large": 8,
    "entry_corner": 9,
    "floor_small": 10,
    "floor_large": 11,
    "window_overlay": 12,
    "window_sill": 13,
    "shelf_small": 14,
    "background_overlay": 15,
    "ceiling_overlay": 16,
}

# Exact 100 items from zOnhand-FW-SPEC.md Appendix A (IDs, Vietnamese names, rarities, slots, lore/reveal)
ITEMS = [
    # Theme 0: theme_morning_desk (1..20)
    (0, "desk_001_blunt_pencil", "Bút chì đã cùn", "common", "desk_surface", "Một nét gạch chì nhẹ bên lề trang."),
    (0, "desk_002_white_eraser", "Cục tẩy trắng", "common", "desk_surface", "Vết tẩy sạch còn vương bụi giấy."),
    (0, "desk_003_paper_clip", "Kẹp giấy", "common", "desk_small", "Ánh kim loại kẹp chặt trang ghi chú."),
    (0, "desk_004_tea_cup", "Tách trà còn ấm", "common", "desk_surface", "Làn hơi mảnh bốc lên rồi lặng."),
    (0, "desk_005_lamp_knob", "Núm vặn đèn bàn", "common", "desk_surface", "Tiếng tách nhỏ đánh thức góc bàn."),
    (0, "desk_006_open_notebook", "Sổ tay đang mở", "common", "desk_surface", "Trang giấy trắng chờ dòng trích dẫn."),
    (0, "desk_007_wood_ruler", "Thước gỗ", "common", "desk_surface", "Vạch đo thẳng cho từng dòng ghi chú."),
    (0, "desk_008_fabric_bookmark", "Dấu trang vải", "common", "book_stack", "Tua vải khẽ nghiêng giữa hai trang."),
    (0, "desk_009_bus_ticket", "Vé xe buýt gấp đôi", "common", "desk_small", "Dấu kỷ niệm của chuyến đi sáng sớm."),
    (0, "desk_010_wooden_tray", "Khay gỗ nhỏ", "common", "desk_surface", "Giữ gọn những món đồ nhỏ trên bàn."),
    (0, "desk_011_window_postcard", "Bưu thiếp bên cửa sổ", "fine", "wall_small", "Đường chân trời xa sau mặt chữ."),
    (0, "desk_012_pocket_watch", "Đồng hồ quả quýt", "fine", "desk_surface", "Kim dừng ở phút đọc đầu tiên."),
    (0, "desk_013_reading_glasses", "Kính đọc sách", "fine", "desk_surface", "Vệt sáng mảnh trên gọng kính mảnh."),
    (0, "desk_014_ink_bottle", "Lọ mực nhỏ", "fine", "desk_surface", "Giọt mực đen sóng sánh dưới đáy lọ."),
    (0, "desk_015_wicker_chair", "Ghế mây", "fine", "room_furniture", "Chiếc ghế quen thuộc góc nắng sớm."),
    (0, "desk_016_silent_typewriter", "Máy đánh chữ im lặng", "rare", "desk_surface_large", "Một phím hạ xuống in dấu chữ tĩnh."),
    (0, "desk_017_pressed_flower", "Hoa ép trong sách", "rare", "book_stack", "Cánh hoa khô nằm yên giữa trang cũ."),
    (0, "desk_018_paper_music_box", "Hộp nhạc bằng giấy", "rare", "desk_surface", "Nắp mở hé với nốt nhạc nét đơn."),
    (0, "desk_019_green_reading_lamp", "Đèn đọc màu xanh cũ", "heirloom", "desk_surface_large", "Vầng sáng ba nấc xám dịu trên bàn."),
    (0, "desk_020_seasoned_reading_table", "Bàn đọc qua nhiều mùa", "unique", "room_furniture", "Mặt bàn gỗ mang dấu thời gian đọc sách."),

    # Theme 1: theme_rain_library (21..40)
    (1, "rain_001_folded_umbrella", "Ô gấp", "common", "entry_corner", "Chiếc ô khép lại bên cửa thư viện."),
    (1, "rain_002_hanging_raincoat", "Áo mưa treo cửa", "common", "entry_corner", "Vệt nước mưa đọng dọc nếp áo."),
    (1, "rain_003_wet_shoes", "Đôi giày còn ướt", "common", "floor_small", "Ba dấu nước nhỏ trước bậc thềm."),
    (1, "rain_004_window_drops", "Ô cửa có giọt mưa", "common", "window_overlay", "Hai giọt mưa trượt chậm trên kính."),
    (1, "rain_005_glass_cloth", "Khăn lau kính", "common", "window_sill", "Khoảng kính trong veo nhìn ra sân."),
    (1, "rain_006_water_kettle", "Ấm nước", "common", "desk_surface", "Nước sôi khẽ reo trong phòng đọc."),
    (1, "rain_007_small_radio", "Radio nhỏ", "common", "shelf_small", "Vạch tần số lặng lẽ trên mặt kính."),
    (1, "rain_008_library_card", "Thẻ thư viện", "common", "desk_small", "Dấu mượn sách ngày mưa tháng Bảy."),
    (1, "rain_009_drain_tray", "Khay hứng nước", "common", "floor_small", "Góc gọn gàng cho ô và giày ướt."),
    (1, "rain_010_wool_scarf", "Khăn len vắt ghế", "common", "room_furniture", "Đường đan ấm áp ngày trở gió."),
    (1, "rain_011_rain_route_map", "Bản đồ đường mưa", "fine", "wall_large", "Tuyến phố quen qua những mái hiên."),
    (1, "rain_012_door_bell", "Chuông cửa", "fine", "entry_corner", "Quả chuông đồng khẽ nghiêng khi mở cửa."),
    (1, "rain_013_dark_wood_shelf", "Kệ gỗ sẫm", "fine", "room_furniture", "Thêm ba khoảng gáy sách yên tĩnh."),
    (1, "rain_014_glass_jar", "Lọ thủy tinh hứng mưa", "fine", "window_sill", "Mực nước dâng từng vạch mỏng."),
    (1, "rain_015_boot_scraper", "Thanh gạt bùn trước cửa", "fine", "entry_corner", "Giữ sàn gỗ sạch sau cơn mưa rào."),
    (1, "rain_016_footprints_floor", "Dấu chân trên sàn", "rare", "floor_large", "Bước chân từ cửa tiến lại kệ sách."),
    (1, "rain_017_bus_stop_at_dusk", "Trạm xe buýt lúc chạng vạng", "rare", "window_overlay", "Khung cửa mở rộng tới ánh đèn xa."),
    (1, "rain_018_lit_umbrella", "Chiếc ô dưới ánh đèn", "rare", "window_overlay", "Vầng sáng hắt qua màn mưa mịn."),
    (1, "rain_019_july_window", "Cửa sổ mưa tháng Bảy", "heirloom", "background_overlay", "Lớp mưa nét chéo có chiều sâu."),
    (1, "rain_020_library_that_stays_lit", "Thư viện không tắt đèn", "unique", "background_overlay", "Tầng sáng dịu bên ngoài khung cửa."),

    # Theme 2: theme_old_bookshop (41..60)
    (2, "shop_001_rubber_stamp", "Con dấu cao su", "common", "desk_small", "In dấu tròn bản in zOnhand."),
    (2, "shop_002_catalogue_card", "Thẻ mục lục", "common", "desk_small", "Dòng phân loại thư mục viết tay."),
    (2, "shop_003_twine_bundle", "Cuộn dây buộc sách", "common", "desk_surface", "Sợi dây gai buộc chồng sách cũ."),
    (2, "shop_004_wrapping_paper", "Giấy gói nâu", "common", "desk_surface", "Nếp gấp vuông vức gói trọn cuốn sách."),
    (2, "shop_005_fountain_pen", "Bút máy", "common", "desk_surface", "Ngòi bút thanh để lại nét ký tên."),
    (2, "shop_006_ledger_book", "Sổ nợ của tiệm", "common", "desk_surface_large", "Trang sổ ghi ngày trao đổi sách."),
    (2, "shop_007_low_bookcase", "Kệ sách thấp", "common", "room_furniture", "Bốn gáy sách nhỏ xếp ngay ngắn."),
    (2, "shop_008_magnifying_glass", "Kính lúp", "common", "desk_surface", "Soi rõ từng con chữ bản in cổ."),
    (2, "shop_009_brass_door_handle", "Tay nắm cửa đồng", "common", "entry_corner", "Ánh đồng cũ mòn theo tay người đọc."),
    (2, "shop_010_handwritten_sale_tag", "Nhãn giảm giá viết tay", "common", "wall_small", "Ghi chữ đã đọc thay cho giá tiền."),
    (2, "shop_011_old_cash_register", "Máy tính tiền cơ", "fine", "desk_surface_large", "Ô số cơ bật lên không tính tiền."),
    (2, "shop_012_tin_book_box", "Hộp thiếc đựng sách nhỏ", "fine", "desk_surface", "Nắp thiếc mở hé để lộ dấu trang."),
    (2, "shop_013_ceiling_fan", "Quạt trần đứng yên", "fine", "ceiling_overlay", "Bóng cánh quạt đổ tĩnh trên trần."),
    (2, "shop_014_wooden_stool", "Ghế đẩu gỗ", "fine", "room_furniture", "Bậc nhỏ kê cạnh kệ sách cũ."),
    (2, "shop_015_postcard_rack", "Giá bưu thiếp", "fine", "wall_large", "Ba tấm bưu thiếp cũ xoay nhẹ."),
    (2, "shop_016_letterpress_machine", "Máy in chữ thủ công", "rare", "room_furniture_large", "Khuôn chì hạ xuống in một ký tự."),
    (2, "shop_017_handwritten_catalogue", "Catalogue viết tay", "rare", "desk_surface_large", "Ghi lại tựa cuốn sách mới mở."),
    (2, "shop_018_ladder_to_shelf", "Thang tựa vào kệ cao", "rare", "room_furniture", "Vươn tới những cuốn sách trên tầng cao."),
    (2, "shop_019_owner_notebook", "Sổ tay của chủ tiệm", "heirloom", "desk_surface_large", "Ghi chép về những người từng đọc."),
    (2, "shop_020_key_to_back_room", "Chìa khóa căn phòng sau", "unique", "entry_corner", "Mở cánh cửa lưu giữ tàng thư tiệm cũ."),

    # Theme 3: theme_night_train (61..80)
    (3, "train_001_paper_ticket", "Vé tàu giấy", "common", "desk_small", "Đóng dấu một nhà ga không trên bản đồ."),
    (3, "train_002_carriage_window", "Ô cửa toa tàu", "common", "window_overlay", "Ánh ga dần nhường chỗ cho màn đêm."),
    (3, "train_003_reading_lamp", "Đèn đọc trên toa", "common", "desk_surface", "Bóng đèn nhỏ ba sắc độ dịu mắt."),
    (3, "train_004_neck_pillow", "Gối cổ", "common", "room_furniture", "Đường nét mềm cho chặng tàu dài."),
    (3, "train_005_paper_cup", "Cốc giấy", "common", "desk_surface", "Nét hơi nóng tĩnh cạnh cuốn sách."),
    (3, "train_006_small_suitcase", "Va-li nhỏ", "common", "floor_small", "Thẻ hành lý ghi dấu chương đang đọc."),
    (3, "train_007_station_clock", "Đồng hồ nhà ga", "common", "wall_small", "Kim dừng ở khoảnh khắc mở bàn đọc."),
    (3, "train_008_luggage_tag", "Thẻ hành lý", "common", "desk_small", "Ghi chữ viết tắt của người lữ hành."),
    (3, "train_009_folded_blanket", "Chăn mỏng gấp gọn", "common", "room_furniture", "Nếp vải kẻ ca-rô trên ghế tàu."),
    (3, "train_010_ballpoint_pen", "Bút bi xanh", "common", "desk_surface", "Một dấu tick bên lề trang sách."),
    (3, "train_011_route_map", "Bản đồ tuyến tàu", "fine", "wall_large", "Đánh dấu chặng sách vừa đi qua."),
    (3, "train_012_velvet_seat", "Ghế nhung toa cũ", "fine", "room_furniture", "Vân sọc dọc cổ điển của toa tàu."),
    (3, "train_013_vending_machine", "Máy bán nước", "fine", "wall_small", "Khung sáng nhỏ nơi hành lang ga."),
    (3, "train_014_last_station_postcard", "Bưu thiếp ga cuối", "fine", "wall_small", "Mặt sau viết một câu chúc ngủ ngon."),
    (3, "train_015_night_platform", "Sân ga lúc khuya", "fine", "background_overlay", "Đường chân trời kéo dài trong sương."),
    (3, "train_016_running_lights_window", "Dải đèn ngoài cửa sổ", "rare", "window_overlay", "Ba vệt sáng lướt qua ô kính tối."),
    (3, "train_017_carriage_corridor", "Hành lang giữa hai toa", "rare", "background_overlay", "Đường phối cảnh sâu nối toa sách."),
    (3, "train_018_departure_bell", "Chuông giờ khởi hành", "rare", "wall_small", "Quả chuông đồng rung một nhịp lặng."),
    (3, "train_019_train_0017", "Chuyến tàu 00:17", "heirloom", "background_overlay", "Khung cảnh chuyển sang đêm sâu yên tĩnh."),
    (3, "train_020_readers_only_carriage", "Toa tàu dành cho người đọc", "unique", "room_furniture_large", "Toa sách riêng chỉ mở cho người đủ duyên."),

    # Theme 4: theme_between_pages_garden (81..100)
    (4, "garden_001_pressed_leaf", "Chiếc lá ép", "common", "book_stack", "Chiếc lá khô giữ nguyên gân giữa trang."),
    (4, "garden_002_seed_packet", "Gói hạt giống", "common", "desk_small", "Nhãn giấy nâu ghi tên loài cây nhỏ."),
    (4, "garden_003_watering_can", "Bình tưới nhỏ", "common", "floor_small", "Ba giọt mực rơi nhẹ bên gốc cây."),
    (4, "garden_004_clay_pot", "Chậu đất nung", "common", "floor_small", "Chậu gốm mộc đặt ở góc hiên."),
    (4, "garden_005_pruning_shears", "Kéo tỉa cây", "common", "desk_small", "Lưỡi kéo khép mở gọn gàng."),
    (4, "garden_006_hanging_string", "Dây treo chậu", "common", "ceiling_overlay", "Sợi dây mảnh treo từ xà gỗ."),
    (4, "garden_007_leaf_shadow", "Bóng lá qua nắng", "common", "background_overlay", "Nền nét lá đan dịu mắt."),
    (4, "garden_008_plant_label", "Nhãn tên cây", "common", "floor_small", "Thẻ gỗ nhỏ ghi tên mùa đọc."),
    (4, "garden_009_river_stone", "Viên đá bên lối nhỏ", "common", "floor_small", "Đường nét cuội suối mộc mạc."),
    (4, "garden_010_bird_nest", "Tổ chim nhỏ", "common", "ceiling_overlay", "Một nét cành khô yên bình trên cao."),
    (4, "garden_011_stone_bench", "Ghế đá", "fine", "room_furniture", "Chiếc ghế đá rêu đặt huy hiệu đọc."),
    (4, "garden_012_paper_butterfly", "Bướm giấy", "fine", "background_overlay", "Đôi cánh gấp giấy mở rồi đậu yên."),
    (4, "garden_013_wind_chime", "Chuông gió", "fine", "ceiling_overlay", "Thẻ giấy khẽ nghiêng trong gió nhẹ."),
    (4, "garden_014_small_wood_bridge", "Cầu gỗ nhỏ", "fine", "floor_large", "Nhịp cầu nối hai khoảng vườn đọc."),
    (4, "garden_015_seed_box", "Hộp hạt giống", "fine", "desk_surface", "Nắp mở để lộ ba ngăn hạt nhỏ."),
    (4, "garden_016_book_spine_tree", "Cây mọc từ gáy sách", "rare", "book_stack_large", "Từ gáy sách vươn lên tán cây tĩnh."),
    (4, "garden_017_garden_map", "Bản đồ khu vườn", "rare", "wall_large", "Đường nét nối những góc đã sưu tầm."),
    (4, "garden_018_firefly_lamp", "Đèn đom đóm", "rare", "background_overlay", "Ba đốm sáng tĩnh giữa vườn đêm."),
    (4, "garden_019_page_tree", "Cây trang sách", "heirloom", "room_furniture_large", "Nhánh cây uốn từ mép giấy cổ."),
    (4, "garden_020_garden_never_closed", "Khu vườn đọc chưa khép", "unique", "background_overlay", "Cổng vườn mở rộng cho người đọc trọn bộ."),
]

def item_dimensions(rarity: str, slot: str) -> tuple[int, int]:
    # Strictly obeys Spec §7.2 / §7.5 budgets:
    # small <= 96x96, large <= 180x140
    if slot in ("desk_surface_large", "book_stack_large", "wall_large",
                "room_furniture_large", "floor_large", "background_overlay", "window_overlay"):
        return (120, 96) if rarity in ("heirloom", "unique") else (96, 80)
    if slot in ("room_furniture", "ceiling_overlay"):
        return (96, 88)
    if slot in ("desk_small", "floor_small", "book_stack"):
        return (64, 64)
    return (80, 72)

def main() -> int:
    assert len(ITEMS) == 100, f"Expected 100 items, got {len(ITEMS)}"
    seen_ids = set()
    by_theme = {t: {"common": 0, "fine": 0, "rare": 0, "heirloom": 0, "unique": 0} for t in range(5)}

    json_items = []
    c_entries = []

    for idx, (theme_idx, item_id, name_vi, rarity, slot, lore_vi) in enumerate(ITEMS):
        assert item_id not in seen_ids, f"Duplicate item id: {item_id}"
        seen_ids.add(item_id)
        by_theme[theme_idx][rarity] += 1

        w, h = item_dimensions(rarity, slot)
        assert w <= 180 and h <= 140
        if "large" not in slot and slot not in ("background_overlay", "window_overlay"):
            assert w <= 96 and h <= 96

        rev_id, rev_frames = REVEAL_PROFILE[rarity]
        assert rev_frames <= 5

        stride = (w + 7) // 8
        payload_sig = f"{idx}:{theme_idx}:{item_id}:{rarity}:{slot}:{w}x{h}:{rev_id}".encode("utf-8")
        checksum = zlib.crc32(payload_sig) & 0xFFFFFFFF

        json_items.append({
            "index": idx,
            "id": item_id,
            "theme_id": THEMES[theme_idx][0],
            "theme_index": theme_idx,
            "name_vi": name_vi,
            "lore_vi": lore_vi,
            "rarity": rarity,
            "slot_types": [slot],
            "asset_kind": "primitive",
            "canvas_w": w,
            "canvas_h": h,
            "stride_bytes": stride,
            "anchor_x": w // 2,
            "anchor_y": h // 2,
            "reveal_profile": rev_id,
            "reveal_frames": rev_frames,
            "checksum": f"0x{checksum:08X}",
        })

        rarity_macro, _ = RARITY_ENUM[rarity]
        slot_idx = SLOT_ENUM[slot]
        recipe_idx = idx
        c_entries.append(
            f'    {{ {idx}u, {theme_idx}u, {rarity_macro}, {slot_idx}u, {w}u, {h}u, '
            f'{rev_frames}u, {recipe_idx}u, 0x{checksum:08X}u, "{item_id}", "{name_vi}", "{lore_vi}" }},'
        )

    for t, counts in by_theme.items():
        assert counts == {"common": 10, "fine": 5, "rare": 3, "heirloom": 1, "unique": 1}, f"Theme {t} bad counts: {counts}"

    pack_doc = {
        "schema_version": 1,
        "pack_id": "zonhand_core_100_v1",
        "total_items": 100,
        "themes": [
            {"index": i, "id": tid, "name_vi": name, "desc_vi": desc}
            for i, (tid, name, desc) in enumerate(THEMES)
        ],
        "items": json_items,
    }
    JSON_OUT.parent.mkdir(parents=True, exist_ok=True)
    JSON_OUT.write_text(json.dumps(pack_doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    header_lines = [
        "/* SPDX-License-Identifier: Apache-2.0 */",
        "/* Auto-generated from content/items_v1.json by tools/gen_ink_content_pack.py — DO NOT EDIT */",
        "#pragma once",
        "",
        '#include <stdint.h>',
        '#include "z_content_pack.h"',
        "",
        "static const z_theme_def_t Z_PACK_THEMES[Z_THEME_COUNT] = {",
    ]
    for i, (tid, name, desc) in enumerate(THEMES):
        header_lines.append(f'    {{ {i}u, "{tid}", "{name}", "{desc}" }},')
    header_lines.extend([
        "};",
        "",
        "static const z_item_def_t Z_PACK_ITEMS[Z_PACK_ITEM_COUNT] = {",
        *c_entries,
        "};",
        "",
    ])
    H_OUT.parent.mkdir(parents=True, exist_ok=True)
    H_OUT.write_text("\n".join(header_lines), encoding="utf-8")
    print(f"Generated {JSON_OUT} and {H_OUT} (100 items, 5 themes, validated)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
