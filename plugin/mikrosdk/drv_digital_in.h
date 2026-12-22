#pragma once
#include "preinit.h"
typedef struct { pin_name_t pin; } digital_in_t;
err_t digital_in_init(digital_in_t *in, pin_name_t pin);
uint8_t digital_in_read(digital_in_t *in);
