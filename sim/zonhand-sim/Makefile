CC ?= clang
CXX ?= clang++

VENDOR_FW := ../../firmware/zonhand-os
VENDOR_ROOT := $(VENDOR_FW)/main
AUDIO_ROOT := $(VENDOR_FW)/components/zonhand_audio

CFLAGS := -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-format -Wno-unused-variable \
          -DKIIKO_BOARD_METALIO47=1 \
          -DZONHAND_SIM=1 \
          -Iinclude \
          -I$(VENDOR_ROOT) \
          -I$(VENDOR_ROOT)/app \
          -I$(VENDOR_ROOT)/apps \
          -I$(VENDOR_ROOT)/font \
          -I$(VENDOR_ROOT)/ui \
          -I$(VENDOR_ROOT)/book \
          -I$(VENDOR_ROOT)/net \
          -I$(VENDOR_ROOT)/factory \
          -I$(VENDOR_ROOT)/ink \
          -I$(VENDOR_ROOT)/ink/platform \
          -I$(VENDOR_ROOT)/ink/renderer \
          -I$(VENDOR_ROOT)/ink/core \
          -I$(VENDOR_ROOT)/ink/ink_space \
          -I$(VENDOR_ROOT)/ink/ui \
          -I$(VENDOR_FW)/boards/metalio47/src/main \
          -I$(VENDOR_FW)/components/jpegdec/src \
          -I$(VENDOR_FW)/components/metalio_hw/include \
          -I$(AUDIO_ROOT)/include \
          -I$(AUDIO_ROOT)/third_party/minimp3 \
          -I$(AUDIO_ROOT)/third_party/sonic \
          -I$(AUDIO_ROOT)/third_party/vtts/include \
          -I$(AUDIO_ROOT)/third_party/vtts/src \
          -I/opt/homebrew/include \
          -I/opt/homebrew/include/SDL2 \
          -I/opt/homebrew/opt/freetype/include/freetype2 \
          -include sim_vfs_hook.h

VTTS_FLAGS := -Os -fno-math-errno -Wno-sign-compare \
              -DVTTS_BLOCK=64 -DVTTS_HEAD_BLOCK=16 -DVTTS_STREAM_STEP=64 \
              -DVTTS_ENABLE_AR=0 -DVTTS_ENABLE_DA=0 -DVTTS_ENABLE_DE=0 \
              -DVTTS_ENABLE_EL=0 -DVTTS_ENABLE_ES=0 -DVTTS_ENABLE_FI=0 \
              -DVTTS_ENABLE_FR=0 -DVTTS_ENABLE_HI=0 -DVTTS_ENABLE_ID=0 \
              -DVTTS_ENABLE_IT=0 -DVTTS_ENABLE_JA=0 -DVTTS_ENABLE_KM=0 \
              -DVTTS_ENABLE_KO=0 -DVTTS_ENABLE_LO=0 -DVTTS_ENABLE_MS=0 \
              -DVTTS_ENABLE_MY=0 -DVTTS_ENABLE_NL=0 -DVTTS_ENABLE_NO=0 \
              -DVTTS_ENABLE_PL=0 -DVTTS_ENABLE_PT=0 -DVTTS_ENABLE_RU=0 \
              -DVTTS_ENABLE_SV=0 -DVTTS_ENABLE_SW=0 -DVTTS_ENABLE_TH=0 \
              -DVTTS_ENABLE_TL=0 -DVTTS_ENABLE_TR=0 -DVTTS_ENABLE_ZH=0

CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
            -DKIIKO_BOARD_METALIO47=1 \
            -DZONHAND_SIM=1 \
            -Iinclude \
            -I$(VENDOR_ROOT) \
            -I$(VENDOR_FW)/boards/metalio47/src/main \
            -I$(VENDOR_FW)/components/jpegdec/src \
            -I/opt/homebrew/include

LDFLAGS := -L/opt/homebrew/lib -lSDL2 -lSDL2_image -lSDL2_ttf -lpng -lz -lm -lpthread -lfreetype -lcurl -framework Cocoa -framework AudioToolbox

SIM_C_SRCS := src/sim_main.c \
              src/sim_fw_profiles.c \
              src/sim_device_ui.c \
              src/sim_display.c \
              src/sim_eink.c \
              src/sim_touch.c \
              src/sim_hw.c \
              src/sim_sd.c \
              src/sim_assets.c \
              src/sim_stubs.c \
              src/tjpgd.c \
              src/cJSON.c

SIM_M_SRCS := src/sim_cocoa.m

SIM_CXX_SRCS := src/nvs_shim.cpp

VENDOR_CXX_SRCS := $(VENDOR_FW)/components/jpegdec/src/JPEGDEC.cpp \
                   $(VENDOR_FW)/components/jpegdec/src/jpegdec_shim.cpp

VENDOR_SRCS := $(VENDOR_ROOT)/app/app_registry.c \
               $(VENDOR_ROOT)/app/app_loop.c \
               $(VENDOR_ROOT)/apps/app_dashboard.c \
               $(VENDOR_ROOT)/apps/app_book.c \
               $(VENDOR_ROOT)/apps/book_toc.c \
               $(VENDOR_ROOT)/apps/app_files.c \
               $(VENDOR_ROOT)/apps/file_tree.c \
               $(VENDOR_ROOT)/apps/app_device_settings.c \
               $(VENDOR_ROOT)/apps/app_image.c \
               $(VENDOR_ROOT)/apps/app_boot_recovery.c \
               $(VENDOR_ROOT)/apps/app_ztruyen.c \
               $(VENDOR_ROOT)/apps/app_comic.c \
               $(VENDOR_ROOT)/apps/app_tts_player.c \
               $(VENDOR_ROOT)/apps/app_ai_assistant.c \
               $(VENDOR_ROOT)/apps/app_ink_space.c \
               $(VENDOR_ROOT)/ink/platform/z_display_port.c \
               $(VENDOR_ROOT)/ink/platform/z_refresh_sched.c \
               $(VENDOR_ROOT)/ink/renderer/z_renderer.c \
               $(VENDOR_ROOT)/ink/renderer/z_font_service.c \
               $(VENDOR_ROOT)/ink/renderer/z_primitives.c \
               $(VENDOR_ROOT)/ink/core/z_content_pack.c \
               $(VENDOR_ROOT)/ink/core/z_store.c \
               $(VENDOR_ROOT)/ink/core/z_reading_engine.c \
               $(VENDOR_ROOT)/ink/core/z_reward_engine.c \
               $(VENDOR_ROOT)/ink/core/z_achievement.c \
               $(VENDOR_ROOT)/ink/core/z_luck_engine.c \
               $(VENDOR_ROOT)/ink/core/z_home_engine.c \
               $(VENDOR_ROOT)/ink/ink_space/z_ink_space_model.c \
               $(VENDOR_ROOT)/ink/ink_space/z_ink_space_api.c \
               $(VENDOR_ROOT)/ink/ui/z_ink_home_views.c \
               $(VENDOR_ROOT)/net/zhub_client.c \
               $(VENDOR_ROOT)/net/zai_client.c \
               $(VENDOR_ROOT)/net/zquote_daily.c \
               $(VENDOR_ROOT)/net/zrecap_chapter.c \
               $(VENDOR_ROOT)/net/ztts_engine.c \
               $(VENDOR_ROOT)/ui/ui_kit.c \
               $(VENDOR_ROOT)/ui/ui_text_edit.c \
               $(VENDOR_ROOT)/ui/ui_text_input.c \
               $(VENDOR_ROOT)/ui/ui_ime.c \
               $(VENDOR_ROOT)/ui/ui_keyboard.c \
               $(VENDOR_ROOT)/ui/ui_gesture.c \
               $(VENDOR_ROOT)/ui/ui_pinpad.c \
               $(VENDOR_ROOT)/ui/ui_power_dialog.c \
               $(VENDOR_ROOT)/ui/ui_quick_menu.c \
               $(VENDOR_ROOT)/ui/ui_quick_menu_input.c \
               $(VENDOR_ROOT)/ui/ui_ai_menu.c \
               $(VENDOR_ROOT)/ui/ui_lock_feedback.c \
               $(VENDOR_ROOT)/ui/ui_click_feedback.c \
               $(VENDOR_ROOT)/ui/ui_menu.c \
               $(VENDOR_ROOT)/ui/ui_nav.c \
               $(VENDOR_ROOT)/ui/ui_home_widget.c \
               $(VENDOR_ROOT)/ui/ui_home_clock.c \
               $(VENDOR_ROOT)/ui/ui_image_dither.c \
               $(VENDOR_ROOT)/ui/ui_wallpaper.c \
               $(VENDOR_ROOT)/ui/ui_avatar.c \
               $(VENDOR_ROOT)/ui/ui_reader_background.c \
               $(VENDOR_ROOT)/ui/ui_zen_theme.c \
               $(VENDOR_ROOT)/ui/ui_online_fonts.c \
               $(VENDOR_ROOT)/ui/datamatrix.c \
               $(VENDOR_ROOT)/font/ttf_font.c \
               $(VENDOR_ROOT)/font/ttf_mono.c \
               $(VENDOR_ROOT)/font/ui_font.c \
               $(VENDOR_ROOT)/font/ui_hanzi.c \
               $(VENDOR_ROOT)/font/app_font_context.c \
               $(VENDOR_ROOT)/settings.c \
               $(VENDOR_ROOT)/book/book_store.c \
               $(VENDOR_ROOT)/book/book_progress.c \
               $(VENDOR_ROOT)/book/book_title.c \
               $(VENDOR_ROOT)/book/book_ticket.c \
               $(VENDOR_ROOT)/book/zreading_awards.c \
               $(VENDOR_ROOT)/book/book_excerpt.c \
               $(VENDOR_ROOT)/book/book_source.c \
               $(VENDOR_ROOT)/book/book_index_cache.c \
               $(VENDOR_ROOT)/book/book_txt.c \
               $(VENDOR_ROOT)/book/book_epub.c \
               $(VENDOR_ROOT)/book/book_cover.c \
               $(VENDOR_ROOT)/book/book_cover_auto.c \
               $(VENDOR_ROOT)/book/book_cover_jobs.c \
               $(VENDOR_ROOT)/book/zip_reader.c \
               $(VENDOR_ROOT)/book/html_text.c \
               $(VENDOR_ROOT)/book/book_layout.c \
               $(VENDOR_ROOT)/book/gbk.c \
               $(VENDOR_ROOT)/book/book_image_header.c \
               $(VENDOR_ROOT)/book/reader_page_cache.c \
               $(VENDOR_ROOT)/book/book_lock_collage.c \
               $(VENDOR_ROOT)/book/metalio_cover_cache.c \
               $(VENDOR_ROOT)/book/book_history_backup.c \
               $(VENDOR_ROOT)/boot_state.c \
               $(VENDOR_ROOT)/lock_screen.c \
               $(VENDOR_ROOT)/lock_pin_flow.c \
               $(VENDOR_ROOT)/anti_fade.c \
               $(VENDOR_ROOT)/app/sd_recovery.c \
               $(VENDOR_FW)/components/read_pico_search/read_pico_search.c \
               $(AUDIO_ROOT)/src/bh1098g_bt.c \
               $(AUDIO_ROOT)/src/pcm_pipeline.c \
               $(AUDIO_ROOT)/src/sim_audio_sdl.c \
               $(AUDIO_ROOT)/third_party/sonic/sonic.c

VTTS_SRCS := $(AUDIO_ROOT)/third_party/vtts/src/vtts_kernels_ref.c \
             $(AUDIO_ROOT)/third_party/vtts/src/vtts_lex.c \
             $(AUDIO_ROOT)/third_party/vtts/src/vtts_model.c \
             $(AUDIO_ROOT)/third_party/vtts/src/vtts_runtime.c \
             $(AUDIO_ROOT)/third_party/vtts/src/vtts_synth.c \
             $(AUDIO_ROOT)/third_party/vtts/src/vtts_text.c \
             $(AUDIO_ROOT)/third_party/vtts/src/vtts_text_en.c \
             $(AUDIO_ROOT)/third_party/vtts/src/vtts_text_lt.c \
             $(AUDIO_ROOT)/third_party/vtts/src/port/vtts_par_freertos.c

BUILD_DIR := build
OBJS := $(addprefix $(BUILD_DIR)/, $(SIM_C_SRCS:.c=.o)) \
        $(addprefix $(BUILD_DIR)/, $(SIM_M_SRCS:.m=.o)) \
        $(addprefix $(BUILD_DIR)/, $(SIM_CXX_SRCS:.cpp=.o)) \
        $(addprefix $(BUILD_DIR)/vendor/, $(notdir $(VENDOR_SRCS:.c=.o))) \
        $(addprefix $(BUILD_DIR)/vtts/, $(notdir $(VTTS_SRCS:.c=.o))) \
        $(addprefix $(BUILD_DIR)/vendor/, $(notdir $(VENDOR_CXX_SRCS:.cpp=.o)))

TARGET := zonhand_sim

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) $(LDFLAGS) -o $@
	@echo "Build complete: $(TARGET)"

$(BUILD_DIR)/src/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/src/%.o: src/%.m
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/src/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

define VENDOR_RULE
$$(BUILD_DIR)/vendor/$$(notdir $(1:.c=.o)): $(1)
	@mkdir -p $$(dir $$@)
	$$(CC) $$(CFLAGS) -c $$< -o $$@
endef
$(foreach src,$(VENDOR_SRCS),$(eval $(call VENDOR_RULE,$(src))))

define VTTS_RULE
$$(BUILD_DIR)/vtts/$$(notdir $(1:.c=.o)): $(1)
	@mkdir -p $$(dir $$@)
	$$(CC) $$(CFLAGS) $$(VTTS_FLAGS) -c $$< -o $$@
endef
$(foreach src,$(VTTS_SRCS),$(eval $(call VTTS_RULE,$(src))))

define VENDOR_CXX_RULE
$$(BUILD_DIR)/vendor/$$(notdir $(1:.cpp=.o)): $(1)
	@mkdir -p $$(dir $$@)
	$$(CXX) $$(CXXFLAGS) -c $$< -o $$@
endef
$(foreach src,$(VENDOR_CXX_SRCS),$(eval $(call VENDOR_CXX_RULE,$(src))))

clean:
	rm -rf $(BUILD_DIR) $(TARGET)

.PHONY: all clean
