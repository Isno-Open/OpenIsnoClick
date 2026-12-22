#pragma once
#include "preinit.h"
enum { PWM_SUCCESS = 0, PWM_ERROR = -1 };
typedef struct { pin_name_t pin; uint32_t freq_hz; } pwm_config_t;
typedef struct { pwm_config_t config; float duty; bool running; } pwm_t;
void pwm_configure_default(pwm_config_t *config);
err_t pwm_open(pwm_t *obj, pwm_config_t *config);
err_t pwm_set_freq(pwm_t *obj, uint32_t freq_hz);
err_t pwm_set_duty(pwm_t *obj, float duty_ratio);
err_t pwm_start(pwm_t *obj);
err_t pwm_stop(pwm_t *obj);
void pwm_close(pwm_t *obj);
