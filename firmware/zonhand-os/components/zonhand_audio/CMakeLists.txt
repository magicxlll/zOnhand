set(zonhand_audio_srcs
    "src/bh1098g_bt.c"
    "src/s31_i2s_audio.c"
    "src/pcm_pipeline.c"
    "third_party/sonic/sonic.c"
    "third_party/vtts/src/vtts_kernels_ref.c"
    "third_party/vtts/src/vtts_lex.c"
    "third_party/vtts/src/vtts_model.c"
    "third_party/vtts/src/vtts_runtime.c"
    "third_party/vtts/src/vtts_synth.c"
    "third_party/vtts/src/vtts_text_en.c"
    "third_party/vtts/src/vtts_text_lt.c"
    "third_party/vtts/src/vtts_text.c"
    "third_party/vtts/src/port/vtts_par_freertos.c"
)

idf_component_register(
    SRCS ${zonhand_audio_srcs}
    INCLUDE_DIRS
        "include"
        "third_party/minimp3"
        "third_party/sonic"
        "third_party/vtts/include"
    PRIV_INCLUDE_DIRS
        "src"
        "third_party/vtts/src"
    REQUIRES
        metalio_hw
        esp_driver_i2s
        esp_driver_uart
        esp_driver_gpio
        freertos
        esp_timer
    PRIV_REQUIRES
        nvs_flash
        heap
        esp_hw_support
)

set(vtts_sources
    "third_party/vtts/src/vtts_kernels_ref.c"
    "third_party/vtts/src/vtts_lex.c"
    "third_party/vtts/src/vtts_model.c"
    "third_party/vtts/src/vtts_runtime.c"
    "third_party/vtts/src/vtts_synth.c"
    "third_party/vtts/src/vtts_text_en.c"
    "third_party/vtts/src/vtts_text_lt.c"
    "third_party/vtts/src/vtts_text.c"
    "third_party/vtts/src/port/vtts_par_freertos.c"
)

set_source_files_properties(${vtts_sources}
    PROPERTIES COMPILE_OPTIONS
        "-Os;-fno-math-errno;-Wno-unused-function;-Wno-unused-variable;-Wno-sign-compare;-DVTTS_BLOCK=64;-DVTTS_HEAD_BLOCK=16;-DVTTS_STREAM_STEP=64;-DVTTS_ENABLE_AR=0;-DVTTS_ENABLE_DA=0;-DVTTS_ENABLE_DE=0;-DVTTS_ENABLE_EL=0;-DVTTS_ENABLE_ES=0;-DVTTS_ENABLE_FI=0;-DVTTS_ENABLE_FR=0;-DVTTS_ENABLE_HI=0;-DVTTS_ENABLE_ID=0;-DVTTS_ENABLE_IT=0;-DVTTS_ENABLE_JA=0;-DVTTS_ENABLE_KM=0;-DVTTS_ENABLE_KO=0;-DVTTS_ENABLE_LO=0;-DVTTS_ENABLE_MS=0;-DVTTS_ENABLE_MY=0;-DVTTS_ENABLE_NL=0;-DVTTS_ENABLE_NO=0;-DVTTS_ENABLE_PL=0;-DVTTS_ENABLE_PT=0;-DVTTS_ENABLE_RU=0;-DVTTS_ENABLE_SV=0;-DVTTS_ENABLE_SW=0;-DVTTS_ENABLE_TH=0;-DVTTS_ENABLE_TL=0;-DVTTS_ENABLE_TR=0;-DVTTS_ENABLE_ZH=0"
)
