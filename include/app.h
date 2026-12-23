#ifndef APP_H
#define APP_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
  float temp_c;
  float vdda_v;
} app_telemetry_t;

void app_init(void);
void app_start_tasks(void);

void app_led_set_brightness(int brightness);
int app_led_get_brightness(void);

void app_get_telemetry(app_telemetry_t *out);
void app_requests_inc(void);
const char *app_uid_string(void);
uint16_t app_flash_kb(void);
uint16_t app_device_id(void);
uint32_t app_uptime_ms(void);

size_t app_build_status_json(char *buf, size_t buf_size);
size_t app_build_tasks_json(char *buf, size_t buf_size);

void app_runtime_stats_init(void);
uint32_t app_runtime_stats_counter(void);

#endif /* APP_H */
