#pragma once
#include "preinit.h"
typedef struct { pin_name_t pin; bool level; } digital_out_t;
err_t digital_out_init(digital_out_t *out, pin_name_t pin);
void digital_out_high(digital_out_t *out);
void digital_out_low(digital_out_t *out);
void digital_out_toggle(digital_out_t *out);
void digital_out_write(digital_out_t *out, uint8_t value);
