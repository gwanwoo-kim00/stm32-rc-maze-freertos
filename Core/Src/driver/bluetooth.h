#ifndef BLUETOOTH_H
#define BLUETOOTH_H
#include <stdint.h>

#define BT_SET_NAME   0
#define BT_NEW_NAME   "RC_KIM"

extern volatile char bt_name_resp[24];
uint8_t bluetooth_set_name(const char *name);
uint8_t bluetooth_init(void);
uint8_t bluetooth_read_byte(uint8_t *data);
uint8_t bluetooth_send_byte(uint8_t data);
uint32_t bluetooth_get_overflow_count(void);
uint32_t bluetooth_get_error_count(void);
void bluetooth_service(void);
#endif
