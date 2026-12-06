#pragma once
#include "common.h"

static inline bool ble_pt_running(void) { return false; }
static inline esp_err_t ble_pt_network_acquire(void) { return ESP_OK; }
static inline void ble_pt_network_release(void) {}
