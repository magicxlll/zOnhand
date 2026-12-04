/* SPDX-License-Identifier: Apache-2.0 */
#define ZONHAND_HOST_TEST 1

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "zink_space_model.h"
#include "zink_space_api.h"

int main(void) {
    system("rm -rf /tmp/zonhand_zink_test");
    mkdir("/tmp/zonhand_zink_test", 0755);
    zink_space_test_set_storage_dir("/tmp/zonhand_zink_test");
    zink_space_api_init();

    /* 1. UTF-8 validation & boundary checks */
    assert(zink_validate_commentary("Một cuốn sách đáng đọc chậm.", false));
    assert(!zink_validate_commentary("", false));
    assert(zink_validate_commentary("", true));
    assert(zink_validate_quote("Tôi sống độc lập từ thuở bé."));
    assert(!zink_validate_quote(""));
    assert(zink_validate_display_name("Người đọc đêm"));
    assert(!zink_validate_display_name(""));

    /* 281-char commentary rejected */
    char long_utf8[300];
    memset(long_utf8, 'a', 281);
    long_utf8[281] = '\0';
    assert(!zink_validate_commentary(long_utf8, false));
    assert(!zink_validate_quote(long_utf8));
    long_utf8[280] = '\0';
    assert(zink_validate_commentary(long_utf8, false));
    assert(zink_validate_quote(long_utf8));

    /* 2. Canonical book_ref stability */
    char ref1[64], ref2[64], ref3[64];
    zink_canonical_book_ref(NULL, "  Dế Mèn Phiêu Lưu Ký ", "Tô Hoài", ref1, sizeof(ref1));
    zink_canonical_book_ref(NULL, "Dế Mèn Phiêu Lưu Ký", "Tô Hoài", ref2, sizeof(ref2));
    zink_canonical_book_ref("978-604-2-00001-1", "Dế Mèn", "Tô Hoài", ref3, sizeof(ref3));
    assert(strcmp(ref1, ref2) == 0);
    assert(strncmp(ref1, "bk_", 3) == 0);
    assert(strcmp(ref3, "isbn_9786042000011") == 0);

    /* 3. Bounded JSON feed parsing (>64KiB rejected, limit <= 8, book & quote kinds) */
    const char *sample_json =
        "{\"next_cursor\":\"1700\",\"posts\":["
        "{\"post_id\":\"p1\",\"title_snapshot\":\"Số Đỏ\",\"author_snapshot\":\"Vũ Trọng Phụng\","
        "\"status\":\"finished\",\"post_kind\":\"book\",\"commentary\":\"Hay\",\"like_count\":5},"
        "{\"post_id\":\"p2\",\"title_snapshot\":\"Dế Mèn\",\"author_snapshot\":\"Tô Hoài\","
        "\"status\":\"currently_reading\",\"post_kind\":\"quote\",\"quote_text\":\"Tôi sống độc lập.\",\"commentary\":\"\"}"
        "]}";
    zink_book_post_t parsed[16];
    size_t count = 0;
    char cur[48] = {0};
    assert(zink_parse_feed_json(sample_json, strlen(sample_json), parsed, 16, &count, cur, sizeof(cur)));
    assert(count == 2);
    assert(strcmp(cur, "1700") == 0);
    assert(parsed[0].post_kind == ZINK_POST_BOOK);
    assert(parsed[1].post_kind == ZINK_POST_QUOTE);
    assert(strcmp(parsed[1].quote_text, "Tôi sống độc lập.") == 0);

    char *oversize = (char *)malloc(ZINK_MAX_RESP_BYTES + 100);
    memset(oversize, ' ', ZINK_MAX_RESP_BYTES + 99);
    oversize[ZINK_MAX_RESP_BYTES + 99] = '\0';
    assert(!zink_parse_feed_json(oversize, ZINK_MAX_RESP_BYTES + 50, parsed, 8, &count, cur, sizeof(cur)));
    free(oversize);

    /* 4. Offline enqueue + idempotency + local save */
    assert(zink_space_enqueue_book_post("Sách A", "Tác giả A", NULL, "Văn học",
                                        ZINK_BOOK_STATUS_READING, "Rất hay", "Một người đọc", "idem_test_1"));
    assert(zink_space_enqueue_book_post("Sách A", "Tác giả A", NULL, "Văn học",
                                        ZINK_BOOK_STATUS_READING, "Rất hay", "Một người đọc", "idem_test_1"));
    assert(zink_space_outbox()->count == 1);

    assert(zink_space_enqueue_quote_post("Sách B", "Tác giả B", NULL, "Triết lý",
                                         ZINK_BOOK_STATUS_FINISHED, "Câu trích hay.", "", "Bạn đọc ẩn danh", "idem_test_2"));
    assert(zink_space_outbox()->count == 2);
    assert(zink_space_feed_cache()->count == 2);

    assert(zink_space_toggle_save_book("bk_test", "Sách A", "Tác giả A"));
    assert(zink_space_is_book_saved("bk_test"));
    assert(!zink_space_toggle_save_book("bk_test", "Sách A", "Tác giả A"));
    assert(!zink_space_is_book_saved("bk_test"));

    /* 5. Reader-active & low-battery guards refuse network sync */
    zink_space_test_set_guards(true, 90, false);
    zink_sync_status_t st = zink_space_sync_and_fetch(ZINK_FEED_NEW, NULL, NULL, NULL, true);
    assert(st.skipped_reader_active);
    assert(st.using_cached_offline);

    zink_space_test_set_guards(false, 5, false);
    st = zink_space_sync_and_fetch(ZINK_FEED_NEW, NULL, NULL, NULL, true);
    assert(st.skipped_low_battery);
    assert(st.using_cached_offline);

    printf("PASS: zink_space_host_test (UTF-8, canonical ref, bounded JSON, idempotency, save, reader/battery guards)\n");
    return 0;
}
