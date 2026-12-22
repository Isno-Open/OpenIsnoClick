#pragma once
#include <stdint.h>
void mikrosdk_delay_us(uint32_t us);
#define Delay_us(n)    mikrosdk_delay_us(n)
#define Delay_ms(n)    mikrosdk_delay_us((uint32_t)(n) * 1000u)
#define Delay_1us()    Delay_us(1)
#define Delay_5us()    Delay_us(5)
#define Delay_10us()   Delay_us(10)
#define Delay_22us()   Delay_us(22)
#define Delay_50us()   Delay_us(50)
#define Delay_80us()   Delay_us(80)
#define Delay_500us()  Delay_us(500)
#define Delay_1ms()    Delay_ms(1)
#define Delay_5ms()    Delay_ms(5)
#define Delay_5500us() Delay_us(5500)
#define Delay_10ms()   Delay_ms(10)
#define Delay_100ms()  Delay_ms(100)
#define Delay_1sec()   Delay_ms(1000)
