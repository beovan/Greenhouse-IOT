#include "wokwi-api.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct {
  pin_t sig;
  uint32_t moisture;
  timer_t timer;
} chip_state_t;


static void update_sensor(void *user_data) {
  chip_state_t *chip = (chip_state_t *)user_data;

  // Đọc giá trị Soil Moisture từ thanh điều khiển 0-100%
  uint32_t moisture = attr_read(chip->moisture);

  // Giới hạn giá trị
  if (moisture > 100) {
    moisture = 100;
  }

  // Chuyển độ ẩm (%) thành điện áp 0-3.3V
  float voltage = (moisture / 100.0f) * 3.3f;

  // Xuất điện áp analog tại chân SIG
  pin_dac_write(chip->sig, voltage);
}


void chip_init(void) {

  chip_state_t *chip = malloc(sizeof(chip_state_t));

  // SIG là chân analog
  chip->sig = pin_init("SIG", ANALOG);

  // Giá trị mặc định = 50%
  chip->moisture = attr_init("moisture", 50);

  // Cấu hình timer
  const timer_config_t timer_config = {
    .callback = update_sensor,
    .user_data = chip,
  };

  chip->timer = timer_init(&timer_config);

  // Cập nhật tín hiệu mỗi 100ms
  timer_start(chip->timer, 100000, true);

  printf("Soil Sensor initialized\n");
}